// Steam depot codec bridge: LZMA1 (VZip), raw deflate (PKzip), CRC32 and Adler32.
// LZMA decoder: 7-Zip LzmaDec.c (public domain, Igor Pavlov).
// Inflate/checksums: zlib 1.3.1 (zlib license).
#include <napi/native_api.h>
#include <hilog/log.h>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "lzma/LzmaDec.h"
#include "zlib/zlib.h"

#undef LOG_DOMAIN
#undef LOG_TAG
#define LOG_DOMAIN 0xD004200
#define LOG_TAG "PAL4/SteamCodec"

namespace {

void *SzAlloc(ISzAllocPtr, size_t size) { return std::malloc(size); }
void SzFree(ISzAllocPtr, void *address) { std::free(address); }
static ISzAlloc g_alloc{SzAlloc, SzFree};

struct BytesView {
  const uint8_t *data = nullptr;
  size_t size = 0;
};

bool GetBytes(napi_env env, napi_value value, BytesView &out) {
  napi_valuetype type = napi_undefined;
  if (napi_typeof(env, value, &type) != napi_ok) return false;
  if (type == napi_object) {
    bool is_buffer = false;
    if (napi_is_buffer(env, value, &is_buffer) == napi_ok && is_buffer) {
      void *data = nullptr;
      size_t len = 0;
      if (napi_get_buffer_info(env, value, &data, &len) == napi_ok && data != nullptr) {
        out.data = static_cast<const uint8_t *>(data);
        out.size = len;
        return true;
      }
      return false;
    }
    bool is_typed = false;
    if (napi_is_typedarray(env, value, &is_typed) == napi_ok && is_typed) {
      napi_typedarray_type elem = napi_uint8_array;
      size_t length = 0;
      void *data = nullptr;
      napi_value arraybuffer = nullptr;
      size_t offset = 0;
      if (napi_get_typedarray_info(env, value, &elem, &length, &data, &arraybuffer, &offset) == napi_ok &&
          elem == napi_uint8_array && data != nullptr) {
        out.data = static_cast<const uint8_t *>(data);
        out.size = length;
        return true;
      }
      return false;
    }
    bool is_ab = false;
    if (napi_is_arraybuffer(env, value, &is_ab) == napi_ok && is_ab) {
      void *data = nullptr;
      size_t len = 0;
      if (napi_get_arraybuffer_info(env, value, &data, &len) == napi_ok) {
        out.data = static_cast<const uint8_t *>(data);
        out.size = len;
        return true;
      }
    }
  }
  return false;
}

napi_value Fail(napi_env env, const char *message) {
  napi_throw_error(env, nullptr, message);
  return nullptr;
}

napi_value MakeArrayBuffer(napi_env env, const uint8_t *data, size_t size) {
  napi_value out = nullptr;
  void *copy = nullptr;
  if (napi_create_arraybuffer(env, size, &copy, &out) != napi_ok || !copy) {
    napi_throw_error(env, nullptr, "steam_codec: cannot allocate result buffer");
    return nullptr;
  }
  if (size > 0) std::memcpy(copy, data, size);
  return out;
}

// lzmaDecompress(props: Uint8Array, uncompressedSize: number, data: Uint8Array): ArrayBuffer
// props is the 5-byte LZMA1 property block (propertyBits + dictionarySize LE32) from VZip.
napi_value LzmaDecompress(napi_env env, napi_callback_info info) {
  size_t argc = 3;
  napi_value argv[3] = {nullptr, nullptr, nullptr};
  if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 3) {
    return Fail(env, "lzmaDecompress expects (props, uncompressedSize, data)");
  }
  BytesView props, input;
  uint32_t expected = 0;
  if (!GetBytes(env, argv[0], props) || props.size != LZMA_PROPS_SIZE ||
      napi_get_value_uint32(env, argv[1], &expected) != napi_ok ||
      !GetBytes(env, argv[2], input) || expected == 0 || expected > (64u * 1024u * 1024u)) {
    return Fail(env, "lzmaDecompress: invalid props, size or data");
  }
  std::vector<uint8_t> output(expected);
  CLzmaDec dec;
  LzmaDec_Construct(&dec);
  if (LzmaDec_Allocate(&dec, props.data, LZMA_PROPS_SIZE, &g_alloc) != SZ_OK) {
    return Fail(env, "lzmaDecompress: invalid LZMA properties");
  }
  LzmaDec_Init(&dec);
  SizeT srcPos = 0;
  SizeT outPos = 0;
  while (outPos < expected && srcPos < input.size) {
    SizeT srcLen = input.size - srcPos;
    SizeT destLen = expected - outPos;
    ELzmaStatus status = LZMA_STATUS_NOT_SPECIFIED;
    SRes res = LzmaDec_DecodeToBuf(&dec, output.data() + outPos, &destLen,
                                   input.data + srcPos, &srcLen, LZMA_FINISH_ANY, &status);
    srcPos += srcLen;
    outPos += destLen;
    if (res != SZ_OK || (srcLen == 0 && destLen == 0)) {
      LzmaDec_Free(&dec, &g_alloc);
      return Fail(env, "lzmaDecompress: decode failed or truncated");
    }
  }
  LzmaDec_Free(&dec, &g_alloc);
  if (outPos != expected) {
    return Fail(env, "lzmaDecompress: output length mismatch");
  }
  return MakeArrayBuffer(env, output.data(), output.size());
}

// rawInflate(uncompressedSize: number, data: Uint8Array): ArrayBuffer
// Decompresses a raw deflate stream (after the PKzip local file header).
napi_value RawInflate(napi_env env, napi_callback_info info) {
  size_t argc = 2;
  napi_value argv[2] = {nullptr, nullptr};
  if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 2) {
    return Fail(env, "rawInflate expects (uncompressedSize, data)");
  }
  uint32_t expected = 0;
  BytesView input;
  if (napi_get_value_uint32(env, argv[0], &expected) != napi_ok ||
      !GetBytes(env, argv[1], input) || expected == 0 || expected > (64u * 1024u * 1024u)) {
    return Fail(env, "rawInflate: invalid size or data");
  }
  std::vector<uint8_t> output(expected);
  z_stream strm{};
  strm.next_in = const_cast<Bytef *>(input.data);
  strm.avail_in = static_cast<uInt>(input.size);
  strm.next_out = output.data();
  strm.avail_out = static_cast<uInt>(output.size());
  if (inflateInit2(&strm, -MAX_WBITS) != Z_OK) {
    return Fail(env, "rawInflate: init failed");
  }
  int res = inflate(&strm, Z_FINISH);
  inflateEnd(&strm);
  if (res != Z_STREAM_END || strm.total_out != expected) {
    return Fail(env, "rawInflate: decode failed or length mismatch");
  }
  return MakeArrayBuffer(env, output.data(), output.size());
}

// crc32(data: Uint8Array): number
napi_value Crc32(napi_env env, napi_callback_info info) {
  size_t argc = 1;
  napi_value argv[1] = {nullptr};
  if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 1) {
    return Fail(env, "crc32 expects (data)");
  }
  BytesView input;
  if (!GetBytes(env, argv[0], input)) return Fail(env, "crc32: invalid data");
  uLong crc = crc32(0L, Z_NULL, 0);
  if (input.size > 0) crc = crc32(crc, input.data, static_cast<uInt>(input.size));
  napi_value out = nullptr;
  napi_create_uint32(env, static_cast<uint32_t>(crc), &out);
  return out;
}

// adler32(data: Uint8Array): number
// Steam depot chunk checksum is zero-seeded Adler-32 (a=0, b=0),
// unlike zlib's standard Adler-32 (a=1, b=0). PC manifest verification
// confirmed adler32_zero(out) == manifest chunk crc for every chunk.
napi_value Adler32(napi_env env, napi_callback_info info) {
  size_t argc = 1;
  napi_value argv[1] = {nullptr};
  if (napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr) != napi_ok || argc < 1) {
    return Fail(env, "adler32 expects (data)");
  }
  BytesView input;
  if (!GetBytes(env, argv[0], input)) return Fail(env, "adler32: invalid data");
  uint32_t a = 0;
  uint32_t b = 0;
  size_t off = 0;
  while (off < input.size) {
    size_t end = off + 5552;
    if (end > input.size) end = input.size;
    for (; off < end; ++off) {
      a += input.data[off];
      b += a;
    }
    a %= 65521;
    b %= 65521;
  }
  napi_value out = nullptr;
  napi_create_uint32(env, (b << 16) | a, &out);
  return out;
}

napi_value Init(napi_env env, napi_value exports) {
  napi_property_descriptor desc[] = {
      {"lzmaDecompress", nullptr, LzmaDecompress, nullptr, nullptr, nullptr, napi_default, nullptr},
      {"rawInflate", nullptr, RawInflate, nullptr, nullptr, nullptr, napi_default, nullptr},
      {"crc32", nullptr, Crc32, nullptr, nullptr, nullptr, napi_default, nullptr},
      {"adler32", nullptr, Adler32, nullptr, nullptr, nullptr, napi_default, nullptr},
  };
  napi_define_properties(env, exports, sizeof(desc) / sizeof(desc[0]), desc);
  return exports;
}

} // namespace

NAPI_MODULE(NODE_GYP_MODULE_NAME, Init)
