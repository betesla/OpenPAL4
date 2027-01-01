#pragma once

#include "mods.h"
#include <cstdint>
#include <string>
#include <string_view>

namespace pal4::mods::guest_detail {

// This is only an ABI preflight. wasm3 still parses and compiles the module.
// Its function lookup also sees names in the optional debug section: remove
// those names so a private symbol cannot accidentally satisfy an export.
struct WasmInput {
    std::string bytes;
    bool imports_after{}, imports_invoke{}, imports_next{}, imports_frame{}, imports_objects{}, imports_services{};
};

class SectionReader {
    std::string_view remaining_;
    const std::string& package_;
public:
    SectionReader(std::string_view bytes, const std::string& id) : remaining_(bytes), package_(id) {}
    [[noreturn]] void reject(const char* message) const {
        fail("GUEST_INIT", package_, "wasm", message);
    }
    bool empty() const { return remaining_.empty(); }
    std::string_view take(size_t n) {
        if (n > remaining_.size()) reject("truncated Wasm section");
        auto result = remaining_.substr(0, n);
        remaining_.remove_prefix(n);
        return result;
    }
    uint8_t byte() { return static_cast<uint8_t>(take(1).front()); }
    uint32_t u32() {
        uint32_t value = 0;
        for (unsigned shift = 0; shift <= 28; shift += 7) {
            const auto b = byte();
            if (shift == 28 && b > 15) reject("invalid Wasm section integer");
            value |= uint32_t(b & 127) << shift;
            if (!(b & 128)) return value;
        }
        reject("unterminated Wasm section integer");
    }
    std::string_view name() {
        const auto text = take(u32());
        if (text.find('\0') != text.npos) reject("embedded NUL in Wasm name");
        return text;
    }
};

inline WasmInput prepare_wasm(std::string_view bytes, const std::string& id) {
    SectionReader module(bytes, id);
    WasmInput result;
    if (bytes.size() > UINT32_MAX || module.take(8) != std::string_view("\0asm\1\0\0\0", 8))
        module.reject("expected a Wasm v1 module");
    result.bytes.assign(bytes.substr(0, 8));
    while (!module.empty()) {
        const auto* begin = module.take(0).data();
        const uint8_t type = module.byte();
        const auto data = module.take(module.u32());
        SectionReader section(data, id);
        if (type == 0 && section.name() == "name") continue;
        if (type == 8) module.reject("use init instead of an automatic Wasm start section");
        if (type == 2) {
            auto count = section.u32();
            while (count--) {
                if (section.name() != "pal4") section.reject("unsupported import module");
                const auto name = section.name();
                if (section.byte() != 0) section.reject("only function imports are supported");
                if (name == "after") result.imports_after = true;
                else if (name == "invoke") result.imports_invoke = true;
                else if (name == "next") result.imports_next = true;
                else if (name == "frame") result.imports_frame = true;
                else if (name == "objects") result.imports_objects = true;
                else if (name == "services") result.imports_services = true;
                else section.reject("unknown pal4 function import");
                (void)section.u32(); // type index; m3_LinkRawFunction checks the actual signature
            }
            if (!section.empty()) section.reject("extra bytes in Wasm import section");
        }
        if (type == 7) {
            auto count = section.u32();
            while (count--) {
                (void)section.name();
                (void)section.byte();
                (void)section.u32();
            }
            if (!section.empty()) section.reject("extra bytes in Wasm export section");
        }
        // Preserve the exact original section, including its length encoding.
        result.bytes.append(begin, data.data() + data.size());
    }
    return result;
}

} // namespace pal4::mods::guest_detail
