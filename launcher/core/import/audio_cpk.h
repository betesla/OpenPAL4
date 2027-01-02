#pragma once

#include "audio_catalog.h"
#include "launcher/core/integrity/data_sha256.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <stdexcept>
#include <vector>

namespace pal4::launcher::audio_cpk {
namespace detail {
namespace fs = std::filesystem;
using Word = std::uint32_t;
constexpr Word headerSize = 128, indexSize = 1u << 20, capacity = indexSize / 32, blockSize = 4096;
using Checkpoint = std::function<bool()>;
inline void Poll(const Checkpoint &keepGoing) {
    if (keepGoing && !keepGoing())
        throw std::runtime_error("已取消音频打包");
}

// PAL4's flat archive lookup uses the first four bytes as the CRC seed.
inline Word NameKey(std::string_view name) {
    Word v = 0;
    for (unsigned i = 0; i < 4; ++i)
        v = (v << 8) | (i < name.size() ? static_cast<unsigned char>(name[i]) : 0u);
    v = ~v;
    for (std::size_t i = 4; i < name.size(); ++i) {
        for (int bit = 0; bit < 8; ++bit)
            v = (v << 1) ^ ((v >> 31) ? 0x04c11db7u : 0u);
        v ^= static_cast<unsigned char>(name[i]);
    }
    return ~v;
}

// RST v1 stores two coded blocks in the directory, including one at an
// unaligned offset. Payload bytes are never converted or recompressed.
inline void EncodeIndexBlock(char *block) {
    static_assert(std::endian::native == std::endian::little);
    std::array<Word, blockSize / 4> words;
    Word key[4];
    std::memcpy(words.data(), block, blockSize);
    std::memcpy(key, "Vampire.C.J at S", sizeof(key));
    Word sum = 0, prev = words.back();
    for (unsigned round = 0; round < 6; ++round) {
        sum += 0x9e3779b9u;
        const Word selector = (sum >> 2) & 3;
        for (std::size_t i = 0; i < words.size(); ++i) {
            const Word next = words[(i + 1) % words.size()];
            const Word mix = (((prev >> 5) ^ (next << 2)) + ((next >> 3) ^ (prev << 4))) ^
                             ((sum ^ next) + (key[(i & 3) ^ selector] ^ prev));
            words[i] += mix;
            prev = words[i];
        }
    }
    std::memcpy(block, words.data(), blockSize);
}

struct Member {
    fs::path path;
    std::string name;
    Word code, size;
};
inline std::vector<Member> Inventory(Kind kind, const std::vector<fs::path> &files, const Checkpoint &poll) {
    if (files.size() != MemberCount(kind))
        throw std::runtime_error("原版音频文件数量不符：" + std::string(ArchiveName(kind)));
    std::vector<Member> entries;
    entries.reserve(files.size());
    std::uint64_t total = headerSize + indexSize;
    for (const auto &path : files) {
        if (entries.size() % 64 == 0)
            Poll(poll);
        const auto leaf = path.filename().u8string();
        std::string name(leaf.begin(), leaf.end());
        for (char &c : name)
            if (c >= 'A' && c <= 'Z')
                c += 'a' - 'A';
        if (name.size() >= 323 || name.find("..") != std::string::npos ||
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_.-") != std::string::npos ||
            !(kind == Kind::Music ? name.ends_with(".smp") : name.ends_with(".wav") || name.ends_with(".mp3")) ||
            !fs::is_regular_file(fs::symlink_status(path)))
            throw std::runtime_error("音频文件路径或格式无效：" + name);
        const auto size = fs::file_size(path);
        if (!size || size > 64u * 1024 * 1024)
            throw std::runtime_error("音频文件大小无效：" + name);
        total += size + name.size() + 1;
        entries.push_back({path, name, NameKey(name), static_cast<Word>(size)});
    }
    std::sort(entries.begin(), entries.end(), [](const auto &a, const auto &b) { return a.code < b.code; });
    for (std::size_t i = 1; i < entries.size(); ++i)
        if (entries[i - 1].code == entries[i].code)
            throw std::runtime_error("音频文件名重复或冲突：" + entries[i].name);
    if (total != ArchiveSize(kind))
        throw std::runtime_error("原版音频资源大小不符：" + std::string(ArchiveName(kind)));
    return entries;
}
inline std::vector<char> Directory(Kind kind, const std::vector<Member> &entries) {
    std::vector<char> data(headerSize + indexSize);
    const Word count = static_cast<Word>(entries.size());
    Word offset = headerSize + indexSize;
    const Word header[]{0x1a545352, 1, headerSize, offset, capacity, count, 0,
                        headerSize, count, capacity, 0, ArchiveSize(kind)};
    std::memcpy(data.data(), header, sizeof(header));
    char *index = data.data() + headerSize;
    for (const auto &m : entries) {
        const auto label = static_cast<Word>(m.name.size() + 1);
        const Word row[]{m.code, 0x10005, 0, offset, m.size, m.size, label, 0};
        std::memcpy(index, row, sizeof(row));
        index += sizeof(row);
        offset += m.size + label;
    }
    EncodeIndexBlock(data.data() + headerSize);
    EncodeIndexBlock(data.data() + data.size() - blockSize - 1);
    return data;
}
} // namespace detail

// Write only to an exclusive, caller-owned staging file. Steam inputs may be
// split between an existing installation and a resumed download directory.
inline std::string Build(Kind kind, const std::vector<std::filesystem::path> &files,
                         const std::filesystem::path &output, const std::function<bool()> &keepGoing = {}) {
    const auto members = detail::Inventory(kind, files, keepGoing);
#ifdef _WIN32
    auto *handle = _wfopen(output.c_str(), L"wbx");
#else
    auto *handle = std::fopen(output.c_str(), "wbx");
#endif
    if (!handle)
        throw std::runtime_error("无法新建音频包，请检查暂存目录");
    std::unique_ptr<std::FILE, decltype(&std::fclose)> out(handle, std::fclose);
    try {
        DataSha256 hash;
        const auto write = [&](const char *data, std::size_t size) {
            if (std::fwrite(data, 1, size, out.get()) != size)
                throw std::runtime_error("写入音频包失败，请检查存储空间");
            hash.Update(data, size);
        };
        auto buffer = detail::Directory(kind, members);
        write(buffer.data(), buffer.size());
        for (const auto &m : members) {
            std::ifstream in(m.path, std::ios::binary);
            for (std::size_t left = m.size; left;) {
                detail::Poll(keepGoing);
                const auto bytes = (std::min)(left, buffer.size());
                if (!in.read(buffer.data(), bytes))
                    throw std::runtime_error("读取音频资源失败：" + m.name);
                write(buffer.data(), bytes);
                left -= bytes;
            }
            if (in.peek() != std::char_traits<char>::eof() || in.bad())
                throw std::runtime_error("打包时音频资源发生变化：" + m.name);
            write(m.name.c_str(), m.name.size() + 1);
        }
        if (std::fclose(out.release()) != 0)
            throw std::runtime_error("写入音频包失败，请检查存储空间");
        detail::Poll(keepGoing);
        auto digest = hash.Finish();
        if (digest != ExpectedDigest(kind))
            throw std::runtime_error("原版音频数据校验失败：" + std::string(ArchiveName(kind)));
        return digest;
    } catch (...) {
        out.reset();
        std::error_code ec;
        std::filesystem::remove(output, ec);
        throw;
    }
}
} // namespace pal4::launcher::audio_cpk
