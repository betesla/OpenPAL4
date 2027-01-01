#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pal4::portable {

struct SaveLayer {
    std::string package, author, baseline;
    std::uint32_t schema{1};
    std::vector<std::string> dependencies;
    std::vector<std::byte> payload;
    bool operator==(const SaveLayer&) const = default;
};

struct SaveLayers {
    std::string world{"pal4.base"}, lineage, snapshot, parent, lock;
    std::vector<SaveLayer> layers;
    bool operator==(const SaveLayers&) const = default;
};

// Views borrow the input bytes. Layer metadata and opaque payloads are owned
// by state and survive closing the input stream.
struct LayerArchive {
    bool layered{};
    SaveLayers state;
    std::span<const std::byte> base, preview, runtime;
};

inline constexpr std::size_t kMaxLayerArchive = 64u << 20;
inline constexpr std::string_view kLayerMagic = "P4LAY001";

inline bool IsLayerArchive(std::span<const std::byte> bytes) noexcept {
    return bytes.size() >= kLayerMagic.size() &&
           std::memcmp(bytes.data(), kLayerMagic.data(), kLayerMagic.size()) == 0;
}

namespace layer_detail {
using Bytes = std::span<const std::byte>;
constexpr std::size_t maxPreview = 1u << 20, maxRuntime = 64u << 10, maxPayload = 8u << 20;
constexpr std::size_t maxText = 256, maxLayers = 256, maxDependencies = 64;

inline void Check(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

// IEEE CRC-32 detects damaged storage. It does not authenticate a publisher.
inline std::uint32_t Crc(Bytes bytes) noexcept {
    static constexpr auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < t.size(); ++i) {
            auto n = i;
            for (int bit = 0; bit < 8; ++bit)
                n = (n >> 1) ^ ((n & 1u) ? 0xedb88320u : 0u);
            t[i] = n;
        }
        return t;
    }();
    std::uint32_t value = 0xffffffffu;
    for (auto b : bytes) value = table[(value ^ std::to_integer<unsigned>(b)) & 255u] ^ (value >> 8);
    return ~value;
}

struct Reader {
    Bytes remaining;
    Bytes take(std::size_t n) {
        Check(n <= remaining.size(), "truncated layer archive");
        auto result = remaining.first(n);
        remaining = remaining.subspan(n);
        return result;
    }
    std::uint32_t number() {
        const auto bytes = take(4);
        std::uint32_t value{};
        for (unsigned i = 0; i < 4; ++i)
            value |= std::to_integer<std::uint32_t>(bytes[i]) << (8 * i);
        return value;
    }
    Bytes blob(std::size_t limit) {
        auto size = number();
        Check(size <= limit, "oversized layer field");
        return take(size);
    }
    std::string text() {
        auto b = blob(maxText);
        return std::string(reinterpret_cast<const char*>(b.data()), b.size());
    }
};

struct Writer {
    std::vector<std::byte> data;
    void append(Bytes bytes) {
        Check(bytes.size() <= kMaxLayerArchive - data.size(), "oversized layer archive");
        if (!bytes.empty()) data.insert(data.end(), bytes.begin(), bytes.end());
    }
    void number(std::uint32_t value) {
        Check(data.size() <= kMaxLayerArchive - 4, "oversized layer archive");
        for (unsigned i = 0; i < 4; ++i) data.push_back(static_cast<std::byte>((value >> (8 * i)) & 255u));
    }
    void blob(Bytes bytes, std::size_t limit) {
        Check(bytes.size() <= limit, "oversized layer field");
        number(static_cast<std::uint32_t>(bytes.size()));
        append(bytes);
    }
    void text(std::string_view s) { blob(std::as_bytes(std::span(s)), maxText); }
};

inline void Validate(const SaveLayers& state, Bytes base) {
    Check(!base.empty() && !IsLayerArchive(base), "missing or nested base save");
    const auto valid = [](const std::string& s) {
        return s.size() <= maxText && s.find('\0') == std::string::npos;
    };
    Check(!state.world.empty() && !state.lineage.empty() && !state.snapshot.empty() &&
          state.snapshot != state.parent && valid(state.world) && valid(state.lineage) &&
          valid(state.snapshot) && valid(state.parent) && valid(state.lock), "invalid save lineage");
    Check(state.layers.size() <= maxLayers, "too many save layers");
    std::set<std::pair<std::string, std::string>> keys;
    for (const auto& l : state.layers) {
        Check(!l.package.empty() && !l.author.empty() && l.schema && valid(l.package) &&
              valid(l.author) && valid(l.baseline) && keys.emplace(l.package, l.author).second,
              "invalid or duplicate save layer");
        Check(l.dependencies.size() <= maxDependencies, "too many layer dependencies");
        for (const auto& dep : l.dependencies)
            Check(!dep.empty() && valid(dep), "invalid layer dependency");
    }
}
} // namespace layer_detail

// P4LAY001: all numbers and blob byte lengths are LE u32, no padding. Never
// interpret a payload here; resolving author, schema and dependencies is a
// separate operation by the layer owner. Older DATs stay raw.
inline LayerArchive DecodeLayerArchive(std::span<const std::byte> bytes) {
    using namespace layer_detail;
    LayerArchive out;
    if (!IsLayerArchive(bytes)) {
        Check(bytes.size() < 5 || std::memcmp(bytes.data(), "P4LAY", 5) != 0,
              "unsupported layer archive version");
        out.base = bytes;
        return out;
    }
    Check(bytes.size() >= kLayerMagic.size() + 4 && bytes.size() <= kMaxLayerArchive,
          "invalid layer archive size");
    const auto body = bytes.first(bytes.size() - 4);
    Check(Crc(body) == Reader{bytes.last(4)}.number(), "layer archive checksum mismatch");
    Reader r{body.subspan(kLayerMagic.size())};
    out.layered = true;
    auto& s = out.state;
    s.world = r.text(); s.lineage = r.text(); s.snapshot = r.text();
    s.parent = r.text(); s.lock = r.text();
    out.base = r.blob(kMaxLayerArchive);
    out.preview = r.blob(maxPreview);
    out.runtime = r.blob(maxRuntime);
    auto count = r.number();
    Check(count <= maxLayers, "too many save layers");
    for (std::uint32_t i = 0; i < count; ++i) {
        auto& l = s.layers.emplace_back();
        l.package = r.text(); l.author = r.text(); l.baseline = r.text();
        l.schema = r.number();
        auto deps = r.number();
        Check(deps <= maxDependencies, "too many layer dependencies");
        for (std::uint32_t j = 0; j < deps; ++j) l.dependencies.push_back(r.text());
        auto payload = r.blob(maxPayload);
        Check(Crc(payload) == r.number(), "save layer checksum mismatch");
        l.payload.assign(payload.begin(), payload.end());
    }
    Check(r.remaining.empty(), "trailing layer archive data");
    Validate(s, out.base);
    return out;
}

inline std::vector<std::byte> EncodeLayerArchive(
    const SaveLayers& s, std::span<const std::byte> base,
    std::span<const std::byte> preview = {}, std::span<const std::byte> runtime = {}) {
    using namespace layer_detail;
    Validate(s, base);
    Writer w;
    w.append(std::as_bytes(std::span(kLayerMagic)));
    w.text(s.world); w.text(s.lineage); w.text(s.snapshot); w.text(s.parent); w.text(s.lock);
    w.blob(base, kMaxLayerArchive); w.blob(preview, maxPreview); w.blob(runtime, maxRuntime);
    w.number(static_cast<std::uint32_t>(s.layers.size()));
    for (const auto& l : s.layers) {
        w.text(l.package); w.text(l.author); w.text(l.baseline); w.number(l.schema);
        w.number(static_cast<std::uint32_t>(l.dependencies.size()));
        for (const auto& dep : l.dependencies) w.text(dep);
        w.blob(l.payload, maxPayload);
        w.number(Crc(l.payload));
    }
    w.number(Crc(w.data));
    return std::move(w.data);
}
} // namespace pal4::portable
