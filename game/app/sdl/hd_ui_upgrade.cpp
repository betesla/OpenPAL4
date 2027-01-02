#include "hd_ui_upgrade.h"
#include "hd_ui_pin.h"
#include "../../core/base/data_sha256.h"
#include "../../third_party/lodepng/lodepng.h"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace pal4::sdl_game {
namespace {
namespace fs = std::filesystem;
using integrity::DataSha256;
using Bytes = std::vector<unsigned char>;

// 1.0.0: SHA256 over the sorted "path<TAB>sha256<LF>" of *all* members,
// including deployment.json. Never promote a customized or partial tree.
constexpr auto legacyTree = "1c3bd1bac14ffb2e4fe7910b8acfc46d9e85f2d19c22a000c74ba2d1d3560066";
constexpr auto legacyReceipt = "2abee513ea915afd55017db879b57e5335ea3c29a7675f3c673ec60ae4d75c34";

void Check(bool ok) {
    if (!ok) throw std::runtime_error("HD UI package verification failed");
}
std::string HashFile(const fs::path& file) {
    std::ifstream stream(file, std::ios::binary);
    Check(bool(stream));
    DataSha256 sha;
    Bytes chunk(64 * 1024);
    while (stream.read(reinterpret_cast<char*>(chunk.data()), chunk.size()) || stream.gcount())
        sha.Update(chunk.data(), static_cast<size_t>(stream.gcount()));
    Check(stream.eof() && !stream.bad());
    return sha.Finish();
}
bool Stock(const fs::path& root) {
    std::map<std::string, std::string> members;
    for (const auto& entry : fs::recursive_directory_iterator(root)) {
        if (entry.is_symlink()) return false;
        if (entry.is_directory()) continue;
        if (!entry.is_regular_file() || members.size() >= 1331) return false;
        members.emplace(entry.path().lexically_relative(root).generic_string(), HashFile(entry.path()));
    }
    DataSha256 tree;
    for (auto& [name, digest] : members) {
        auto line = name + "\t" + digest + "\n";
        tree.Update(line.data(), line.size());
    }
    return tree.Finish() == legacyTree;
}

unsigned Little(const unsigned char* p) {
    return unsigned(p[0]) | unsigned(p[1]) << 8 | unsigned(p[2]) << 16 | unsigned(p[3]) << 24;
}
// Only accept the publisher's pre-hashed ZIP, not arbitrary user archives.
// stage_android_steam.py emits sorted ASCII names, raw DEFLATE, no descriptors
// or extra fields. Recompute the pinned per-file index over the decoded bytes.
void Extract(const fs::path& zip, const fs::path& out) {
    std::ifstream input(zip, std::ios::binary);
    input.exceptions(std::ios::failbit | std::ios::badbit);
    std::string index, last;
    std::uint64_t total = 0;
    for (;;) {
        unsigned char h[30];
        input.read(reinterpret_cast<char*>(h), sizeof h);
        if (Little(h) == 0x02014b50) break;
        Check(Little(h) == 0x04034b50 && Little(h+6) == 0x00080000 && !h[28] && !h[29]);
        const auto crc = Little(h+14), compressed = Little(h+18), size = Little(h+22);
        const auto length = Little(h+26);
        total += size;
        Check(length && length <= 240 && size <= (32u<<20) && compressed <= (33u<<20) && total <= (1ull<<30));
        std::string name(length, '\0');
        input.read(name.data(), length);
        Check(name > last && name.front() != '/' && name.find("..") == name.npos &&
              name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._/") == name.npos);
        last = name;
        Bytes packed(compressed);
        input.read(reinterpret_cast<char*>(packed.data()), compressed);
        auto settings = lodepng_default_decompress_settings;
        settings.max_output_size = size ? size : 1;
        unsigned char* raw = nullptr;
        size_t count = 0;
        auto error = lodepng_inflate(&raw, &count, packed.data(), compressed, &settings);
        std::unique_ptr<unsigned char, decltype(&std::free)> data(raw, &std::free);
        Check(!error && count == size && lodepng_crc32(raw, count) == crc);
        DataSha256 member;
        member.Update(raw, count);
        const auto line = std::to_string(count) + "\t" + member.Finish() + "\t" +
                          std::to_string(crc) + "\t" + name + "\n";
        index += line;
        const auto target = out / name;
        fs::create_directories(target.parent_path());
        std::ofstream file(target, std::ios::binary);
        file.exceptions(std::ios::badbit | std::ios::failbit);
        if (count) file.write(reinterpret_cast<const char*>(raw), count);
        file.close();
    }
    DataSha256 hash;
    hash.Update(index.data(), index.size());
    Check(hash.Finish() == hd_pin::index);
    std::ofstream receipt(out / ".openpal4-index", std::ios::binary);
    receipt.exceptions(std::ios::badbit | std::ios::failbit);
    receipt.write(index.data(), index.size());
    receipt.close();
}

// On subsequent launches check the pinned receipt and member sizes, not the
// hash of half a GiB of textures. Never select an unrelated lookalike folder.
bool Complete(const fs::path& overlay) {
    const auto file = overlay / ".openpal4-index";
    if (!fs::is_regular_file(fs::symlink_status(file)) || fs::file_size(file) > (1u << 20) ||
        HashFile(file) != hd_pin::index) return false;
    std::ifstream index(file, std::ios::binary);
    std::string line;
    bool any = false;
    while (std::getline(index, line)) {
        const auto first = line.find('\t'), last = line.rfind('\t');
        if (first == line.npos || first >= last) return false;
        std::uint64_t size{};
        const auto result = std::from_chars(line.data(), line.data()+first, size);
        if (result.ec != std::errc{} || result.ptr != line.data()+first) return false;
        const auto path = overlay / line.substr(last+1);
        if (!fs::is_regular_file(fs::symlink_status(path)) || fs::file_size(path) != size) return false;
        any = true;
    }
    return any && index.eof() && !index.bad();
}
} // namespace

std::filesystem::path SelectHdUi(const fs::path& root, const fs::path& installed) {
    // Keep 1.0.0 in place so rollback to a pre-atlas player is always safe.
    // No work on normal launches without a sidecar, or on explicit UI paths.
    try {
        const auto overlay = installed.parent_path() / ("ui-hd-" + std::string(hd_pin::version));
        const auto zip = root / hd_pin::archive;
        const bool active = fs::is_directory(fs::symlink_status(overlay));
        if (!active && !fs::is_regular_file(fs::symlink_status(zip))) return installed;
        const auto receipt = installed / "deployment.json";
        if (!fs::is_regular_file(fs::symlink_status(receipt)) || fs::file_size(receipt) != 148125 ||
            HashFile(receipt) != legacyReceipt) return installed;
        if (active) return Complete(overlay) ? overlay : installed;
        if (fs::exists(fs::symlink_status(overlay)) || fs::file_size(zip) != hd_pin::size ||
            HashFile(zip) != hd_pin::digest || !Stock(installed)) return installed;
        auto temp = overlay;
        temp += ".stage-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        Check(fs::create_directory(temp));
        try {
            Extract(zip, temp);
            Check(Complete(temp));
            fs::rename(temp, overlay);
        } catch (...) {
            std::error_code ignored;
            fs::remove_all(temp, ignored);
            throw;
        }
        return overlay;
    } catch (const std::exception& e) {
        std::cerr << "Keeping installed UI: " << e.what() << '\n';
        return installed;
    }
}
} // namespace pal4::sdl_game
