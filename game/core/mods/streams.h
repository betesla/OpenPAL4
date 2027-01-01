#pragma once
#include "mods.h"
#include <span>

namespace pal4::mods {

// A generation of signed VFS resources. Store is the trusted directory itself;
// descriptors may supply only a hash, never a path. No Library lifetime dependency.
class Streams {
  public:
    explicit Streams(std::filesystem::path store);
    ~Streams();
    Streams(Streams&&) noexcept;
    Streams& operator=(Streams&&) noexcept;
    Streams(const Streams&) = delete;
    Streams& operator=(const Streams&) = delete;

    // Add a signed resource by full key, or all resolved winners as one transaction.
    // No external file is opened during mounting. Use a fresh instance on reload.
    void mount(std::string_view key, const Package& package);
    void mount(const Json& lock, const Library& library);

    // Lookup by logical path without stream/ or vfs/. Read concurrently, with
    // short reads only at EOF. An exception invalidates the result of that read.
    bool contains(std::string_view path) const;
    std::string owner(std::string_view path) const;
    std::uint64_t size(std::string_view path) const;
    std::size_t read(std::string_view path, std::uint64_t offset, std::span<char> out) const;

    std::map<std::string, std::uint64_t> expected() const;
    // Explicit preflight bypasses the read cache. Full additionally hashes all bytes.
    void verify(bool full) const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace pal4::mods
