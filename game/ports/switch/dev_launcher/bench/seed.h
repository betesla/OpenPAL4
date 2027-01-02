#pragma once
#include "launcher/core/integrity/data_sha256.h"
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::switch_game::bench {
// libnx implements streams and rename, but std::filesystem::copy_file can
// report ENOSYS on SD. Verify the bytes read back before exposing the DAT.
inline void CopyInput(const std::filesystem::path &src, const std::filesystem::path &dest,
                      const std::string &expected = {}, std::uint64_t offset = 0,
                      std::uint64_t length = 0) {
    namespace fs = std::filesystem;
    const auto pending = fs::path(dest.string() + ".partial");
    if (fs::exists(dest) || fs::exists(pending))
        throw std::runtime_error("QA inputs need a fresh folder");
    fs::create_directories(dest.parent_path());
    std::vector<char> block(128 * 1024);
    std::ifstream input(src, std::ios::binary);
    if (!input) throw std::runtime_error("cannot open QA input");
    const auto size = fs::file_size(src);
    if (offset > size || length > size - offset || (offset && !length) ||
        (length && expected.empty()) || (offset && !input.seekg(static_cast<std::streamoff>(offset))))
        throw std::runtime_error("invalid QA input range");
    std::ofstream output(pending, std::ios::binary);
    if (!output) throw std::runtime_error("cannot create QA input");
    launcher::DataSha256 original, hash;
    for (std::uint64_t left = length ? length : size; left;) {
        const auto n = std::min<std::uint64_t>(left, block.size());
        if (!input.read(block.data(), n)) throw std::runtime_error("short QA input");
        original.Update(block.data(), n);
        output.write(block.data(), n);
        left -= n;
    }
    output.close();
    if (!output || (!length && (input.peek() != std::char_traits<char>::eof() || !input.eof())))
        throw std::runtime_error("cannot copy QA input");
    std::ifstream check(pending, std::ios::binary);
    while (check.read(block.data(), block.size()) || check.gcount())
        hash.Update(block.data(), check.gcount());
    const auto actual = hash.Finish();
    if (!check.eof() || original.Finish() != actual || (!expected.empty() && expected != actual))
        throw std::runtime_error("QA input readback failed");
    check.close();
    fs::rename(pending, dest);
}

// Optional RomFS: ship many small inputs in one QA hub instead of opening a
// separate FTP data connection for every file. Never seed the player binaries,
// requests, or reports. Publish the plan only after verifying all inputs.
inline void SeedPlan(const std::filesystem::path &source, const std::filesystem::path &base) {
    namespace fs = std::filesystem;
    if (fs::exists(base / "plan.txt")) return;
    std::ifstream manifest(source / "inputs.txt");
    if (!manifest) return;
    std::string sum, name;
    bool plan = false;
    while (manifest >> sum) {
        if (plan || !(manifest >> name) || name.find("..") != name.npos || name.size() > 180 ||
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_./") != name.npos ||
            !(name.starts_with("cases/") || name.starts_with("runs/") || name.starts_with("waypoints/") ||
              name == "plan.txt"))
            throw std::runtime_error("bad QA inputs manifest");
        plan = name == "plan.txt";
        if (plan) {
            manifest >> std::ws;
            if (!manifest.eof()) throw std::runtime_error("extra QA inputs after plan");
        }
        CopyInput(source / name, base / name, sum);
    }
    if (!manifest.eof() || !plan) throw std::runtime_error("incomplete QA inputs manifest");
}
} // namespace pal4::switch_game::bench
