// Cryptographic primitives used by the Steam3 protocol and depot decryption.
import { cryptoFramework } from '@kit.CryptoArchitectureKit';
import steamCodec from 'libsteam_codec.so';
import { concatBytes, utf8Encode } from './SteamProto';

export function utf8(value: string): Uint8Array {
  return utf8Encode(value);
}

const BASE64_ALPHABET: string =
  'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_';

export function base64UrlDecode(input: string): Uint8Array {
  let value = 0;
  let bits = 0;
  const out: number[] = [];
  for (let i = 0; i < input.length; i++) {
    if (input[i] === '=' || input[i] === '\n' || input[i] === '\r' || input[i] === ' ') continue;
    const idx = BASE64_ALPHABET.indexOf(input[i] === '+' ? '-' : input[i] === '/' ? '_' : input[i]);
    if (idx < 0) throw new Error('base64url 字符无效');
    value = (value << 6) | idx;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out.push((value >> bits) & 0xff);
    }
  }
  return new Uint8Array(out);
}

export function randomBytes(length: number): Uint8Array {
  const rand = cryptoFramework.createRandom();
  const blob = rand.generateRandomSync(length);
  return new Uint8Array(blob.data);
}

export function sha1(data: Uint8Array): Uint8Array {
  const md = cryptoFramework.createMd('SHA1');
  md.updateSync({ data: data });
  return new Uint8Array(md.digestSync().data);
}

export function sha256(data: Uint8Array): Uint8Array {
  const md = cryptoFramework.createMd('SHA256');
  md.updateSync({ data: data });
  return new Uint8Array(md.digestSync().data);
}

// Streaming SHA-1 for multi-gigabyte installed-file verification.
export class HashStream {
  private md: cryptoFramework.Md;
  constructor(algorithm: string) {
    this.md = cryptoFramework.createMd(algorithm);
  }
  update(data: Uint8Array): void {
    this.md.updateSync({ data: data });
  }
  finish(): Uint8Array {
    return new Uint8Array(this.md.digestSync().data);
  }
}

export function hmacSha1(key: Uint8Array, data: Uint8Array): Uint8Array {
  const mac = cryptoFramework.createMac('HMAC|SHA1');
  // Import the protocol key with the SDK instead of emulating a native SymKey.
  const symKey = cryptoFramework.createSymKeyGenerator('HMAC').convertKeySync({ data: key });
  try {
    mac.initSync(symKey);
    mac.updateSync({ data: data });
    return new Uint8Array(mac.doFinalSync().data);
  } finally {
    symKey.clearMem();
  }
}

export function crc32(data: Uint8Array): number {
  return steamCodec.crc32(data) >>> 0;
}

export function adler32(data: Uint8Array): number {
  return steamCodec.adler32(data) >>> 0;
}

function aesKey(key: Uint8Array): cryptoFramework.SymKey {
  const generator = cryptoFramework.createSymKeyGenerator('AES256');
  return generator.convertKeySync({ data: key });
}

export function aesEcbTransformNoPad(key: Uint8Array, data: Uint8Array,
  mode: cryptoFramework.CryptoMode): Uint8Array {
  const cipher = cryptoFramework.createCipher('AES256|ECB|NoPadding');
  cipher.initSync(mode, aesKey(key), null);
  return new Uint8Array(cipher.doFinalSync({ data: data }).data);
}

export function aesEcbDecryptNoPad(key: Uint8Array, data: Uint8Array): Uint8Array {
  return aesEcbTransformNoPad(key, data, cryptoFramework.CryptoMode.DECRYPT_MODE);
}

export function aesCbcEncryptPkcs7(key: Uint8Array, iv: Uint8Array, data: Uint8Array): Uint8Array {
  const cipher = cryptoFramework.createCipher('AES256|CBC|PKCS7');
  const params: cryptoFramework.IvParamsSpec = { algName: 'IvParamsSpec', iv: { data: iv } };
  cipher.initSync(cryptoFramework.CryptoMode.ENCRYPT_MODE, aesKey(key), params);
  return new Uint8Array(cipher.doFinalSync({ data: data }).data);
}

export function aesCbcDecryptPkcs7(key: Uint8Array, iv: Uint8Array, data: Uint8Array): Uint8Array {
  const cipher = cryptoFramework.createCipher('AES256|CBC|PKCS7');
  const params: cryptoFramework.IvParamsSpec = { algName: 'IvParamsSpec', iv: { data: iv } };
  cipher.initSync(cryptoFramework.CryptoMode.DECRYPT_MODE, aesKey(key), params);
  return new Uint8Array(cipher.doFinalSync({ data: data }).data);
}

// Steam's CM handshake uses RSA/OAEP/SHA1/MGF1 with the DER SubjectPublicKeyInfo key.
export function rsaOaepSha1EncryptDer(der: Uint8Array, data: Uint8Array): Uint8Array {
  const generator = cryptoFramework.createAsyKeyGenerator('RSA1024');
  const pubKey = generator.convertKeySync({ data: der }, null).pubKey;
  const cipher = cryptoFramework.createCipher('RSA|ECB|OAEP|SHA1');
  cipher.setCipherSpec(cryptoFramework.CipherSpecItem.OAEP_MD_NAME_STR, utf8('SHA1'));
  cipher.setCipherSpec(cryptoFramework.CipherSpecItem.OAEP_MGF_NAME_STR, utf8('MGF1'));
  cipher.setCipherSpec(cryptoFramework.CipherSpecItem.OAEP_MGF1_MD_STR, utf8('SHA1'));
  cipher.initSync(cryptoFramework.CryptoMode.ENCRYPT_MODE, pubKey, null);
  return new Uint8Array(cipher.doFinalSync({ data: data }).data);
}

const BASE64_STD_ALPHABET: string =
  'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';

function base64StdEncode(data: Uint8Array): string {
  let out = '';
  for (let i = 0; i < data.length; i += 3) {
    const b0 = data[i];
    const b1 = i + 1 < data.length ? data[i + 1] : 0;
    const b2 = i + 2 < data.length ? data[i + 2] : 0;
    out += BASE64_STD_ALPHABET[b0 >> 2];
    out += BASE64_STD_ALPHABET[((b0 & 0x03) << 4) | (b1 >> 4)];
    out += i + 1 < data.length ? BASE64_STD_ALPHABET[((b1 & 0x0f) << 2) | (b2 >> 6)] : '=';
    out += i + 2 < data.length ? BASE64_STD_ALPHABET[b2 & 0x3f] : '=';
  }
  return out;
}

// [PAL4_OHOS 修复] Steam BeginAuthSessionViaCredentials 的 encrypted_password 字段要求
// RSA PKCS#1 v1.5 密文的标准 Base64 字符串（对齐 SteamKit2 Convert.ToBase64String），
// 之前返回十六进制导致 Steam 返回 EResult=5 (InvalidParams)。
export function rsaPkcs1EncryptBase64(modHex: string, expHex: string, data: Uint8Array): string {
  const common: cryptoFramework.RSACommonParamsSpec = {
    algName: 'RSA',
    specType: cryptoFramework.AsyKeySpecType.COMMON_PARAMS_SPEC,
    n: BigInt('0x' + modHex)
  };
  const spec: cryptoFramework.RSAPubKeySpec = {
    algName: 'RSA',
    specType: cryptoFramework.AsyKeySpecType.PUBLIC_KEY_SPEC,
    params: common,
    pk: BigInt('0x' + expHex)
  };
  const generator = cryptoFramework.createAsyKeyGeneratorBySpec(spec);
  const pubKey = generator.generatePubKeySync();
  const cipher = cryptoFramework.createCipher('RSA|ECB|PKCS1');
  cipher.initSync(cryptoFramework.CryptoMode.ENCRYPT_MODE, pubKey, null);
  const encrypted = new Uint8Array(cipher.doFinalSync({ data: data }).data);
  return base64StdEncode(encrypted);
}

// Steam encrypted channel: AES-256-CBC/PKCS7 payload with an ECB-encrypted IV,
// optionally HMAC-SHA1 authenticated (server sends a 16-byte challenge).
export class ChannelCipher {
  private key: Uint8Array;
  private hmacSecret: Uint8Array;
  private useHmac: boolean;

  constructor(key: Uint8Array, challenge: Uint8Array | null) {
    this.key = key;
    this.useHmac = challenge !== null;
    this.hmacSecret = key.slice(0, 16);
  }

  encrypt(plain: Uint8Array): Uint8Array {
    let iv: Uint8Array;
    if (this.useHmac) {
      // IV = HMAC-SHA1(key[0..16], random(3) + plaintext)[0..13] + random(3)
      const rand = randomBytes(3);
      const hash = hmacSha1(this.hmacSecret, concatBytes([rand, plain]));
      iv = new Uint8Array(16);
      for (let i = 0; i < 13; i++) iv[i] = hash[i];
      iv.set(rand, 13);
    } else {
      iv = randomBytes(16);
    }
    const encIv = aesEcbTransformNoPad(this.key, iv, cryptoFramework.CryptoMode.ENCRYPT_MODE);
    const body = aesCbcEncryptPkcs7(this.key, iv, plain);
    const out = new Uint8Array(encIv.length + body.length);
    out.set(encIv, 0);
    out.set(body, encIv.length);
    return out;
  }

  decrypt(cipherText: Uint8Array): Uint8Array {
    if (cipherText.length < 32) throw new Error('Steam packet too short');
    const iv = aesEcbDecryptNoPad(this.key, cipherText.slice(0, 16));
    const body = aesCbcDecryptPkcs7(this.key, iv, cipherText.slice(16));
    if (this.useHmac) {
      const hash = hmacSha1(this.hmacSecret, new Uint8Array([...iv.slice(13, 16), ...body]));
      for (let i = 0; i < 13; i++) {
        if (hash[i] !== iv[i]) throw new Error('Steam packet HMAC mismatch');
      }
    }
    return body;
  }
}
