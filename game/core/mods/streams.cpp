#include "streams.h"
#include "paths.h"
#include <algorithm>
#include <cstring>
#include <list>
#include <mutex>
#include <shared_mutex>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace pal4::mods {
namespace {
namespace fs = std::filesystem;
using Lengths = std::map<std::string, std::uint64_t>;
constexpr std::size_t cache_limit = 16u << 20;
constexpr std::size_t max_chunks = 65536;

bool is_stream_key(std::string_view key) {
    return key.starts_with("stream/") || key.starts_with("vfs/");
}

struct Entry {
    std::string owner;
    std::string bytes;
    std::uint64_t size{};
    std::uint64_t chunk_size{};
    std::vector<std::string> hashes;
};

using Files = std::map<std::string, std::shared_ptr<const Entry>>;
struct Mounts {
    Files files;
    Lengths lengths;
    std::size_t total_bytes{};
    std::size_t total_chunks{};

    void add(const std::string& key, const Package& package) {
        const auto& manifest = package.manifest;
        const auto id = manifest.value("id", "");
        if (id.empty() || package.verified_signer.empty())
            fail("trust.missing", id, key, "Stream requires a verified package");
        if (!is_stream_key(key) || !portable_path(key) || fold(key) != key ||
            !manifest.contains("resources") || !manifest.at("resources").contains(key))
            fail("stream.key", id, key, "Expected a declared, lower-case stream/ or vfs/ key");
        const auto path = key.substr(key.find('/') + 1);
        const auto member = manifest.at("resources").at(key).get<std::string>();
        if (!portable_path(member) || !package.files.contains(member) ||
            (!member.starts_with("content/") && !member.starts_with("shaders/")))
            fail("stream.source", id, key, "Missing or invalid member");
        const auto child = files.lower_bound(path + "/");
        if (files.contains(path) || (child != files.end() && child->first.starts_with(path + "/")))
            fail("stream.conflict", id, key, "Logical path already mounted or shadows a directory");
        for (auto slash = path.find('/'); slash != path.npos; slash = path.find('/', slash + 1))
            if (files.contains(path.substr(0, slash)))
                fail("stream.conflict", id, key, "Logical path descends through a file");

        const auto& source = package.files.at(member);
        if (files.size() >= 65536 || source.size() > (256u << 20) - total_bytes)
            fail("stream.limit", id, key, "Mounted resource limit exceeded");
        auto entry = std::make_shared<Entry>();
        Lengths additions;
        entry->owner = id;
        if (key.starts_with("vfs/")) {
            entry->bytes = source;
            entry->size = source.size();
        } else {
            if (source.size() > (8u << 20))
                fail("stream.limit", id, key, "Descriptor exceeds 8 MiB");
            const auto spec = parse_json(source, key);
            auto number = [&](const char* name) {
                if (!spec.contains(name) || !spec.at(name).is_number_unsigned())
                    fail("stream.descriptor", id, key, "Expected unsigned integer", {{"field", name}});
                return spec.at(name).get<std::uint64_t>();
            };
            if (!spec.is_object() || spec.size() != 4 || number("schema") != 1 ||
                !spec.contains("chunks") || !spec.at("chunks").is_array())
                fail("stream.descriptor", id, key, "Expected schema 1 stream descriptor");
            entry->size = number("size");
            const auto width = entry->chunk_size = number("chunkSize");
            const auto& hashes = spec.at("chunks");
            if (width < (64u << 10) || width > (8u << 20) || (width & (width - 1)) ||
                hashes.size() > max_chunks || hashes.size() > (1u << 20) - total_chunks ||
                hashes.size() != entry->size / width + (entry->size % width != 0))
                fail("stream.descriptor", id, key, "Invalid chunk size, count or logical size");
            entry->hashes.reserve(hashes.size());
            auto left = entry->size;
            for (const auto& item : hashes) {
                if (!item.is_string())
                    fail("stream.hash", id, key, "Expected SHA-256 string");
                const auto& hash = item.get_ref<const std::string&>();
                if (hash.size() != 64 || hash.find_first_not_of("0123456789abcdef") != hash.npos)
                    fail("stream.hash", id, key, "Expected lower-case SHA-256 hex");
                const auto length = std::min(left, width);
                const auto known = lengths.find(hash);
                if ((known != lengths.end() && known->second != length) ||
                    (known == lengths.end() && additions.emplace(hash, length).first->second != length))
                    fail("stream.length", id, key, "One digest declares inconsistent block lengths");
                entry->hashes.push_back(hash);
                left -= length;
            }
        }
        // Commit only after validating this entire descriptor. A long single-key
        // import sequence must not copy the whole previous table on every call.
        files.emplace(path, entry);
        lengths.merge(additions);
        total_chunks += entry->hashes.size();
        total_bytes += source.size();
    }
};

#ifdef _WIN32
struct File {
    HANDLE value;
    ~File() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};
#else
struct File {
    int value;
    ~File() { if (value >= 0) ::close(value); }
};
#endif

// Validate the opened handles, not just a filename checked before opening it.
// The final directory and the digest file must not be links or reparse points.
std::string block(const fs::path& store, const std::string& hash, std::uint64_t length, bool full) {
    if (store.empty()) fail("stream.store", "", hash, "Missing block store");
#ifdef _WIN32
    File dir{CreateFileW(store.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
                         nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
                         nullptr)};
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(dir.value, &info) ||
        !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
        fail("stream.store", "", hash, "Invalid block store directory");
    File file{CreateFileW((store / hash).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                          FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr)};
    if (!GetFileInformationByHandle(file.value, &info) || GetFileType(file.value) != FILE_TYPE_DISK ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
        info.nNumberOfLinks != 1)
        fail("stream.file", "", hash, "Missing, linked or invalid block");
    if (info.nFileSizeHigh || info.nFileSizeLow != length)
        fail("stream.length", "", hash, "Unexpected block length");
#else
    File dir{::open(store.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_DIRECTORY)};
    if (dir.value < 0) fail("stream.store", "", hash, "Invalid block store directory");
    File file{::openat(dir.value, hash.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)};
    struct stat info{};
    if (file.value < 0 || ::fstat(file.value, &info) || !S_ISREG(info.st_mode) || info.st_nlink != 1)
        fail("stream.file", "", hash, "Missing, linked or invalid block");
    if (info.st_size < 0 || static_cast<std::uint64_t>(info.st_size) != length)
        fail("stream.length", "", hash, "Unexpected block length");
#endif
    if (!full) return {};
    std::string bytes(static_cast<std::size_t>(length), '\0');
    std::size_t done = 0;
    while (done < bytes.size()) {
#ifdef _WIN32
        DWORD n{};
        if (!ReadFile(file.value, bytes.data() + done, static_cast<DWORD>(bytes.size() - done), &n, nullptr) || !n)
            fail("stream.io", "", hash, "Incomplete block");
#else
        const auto n = ::read(file.value, bytes.data() + done, bytes.size() - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) fail("stream.io", "", hash, "Incomplete block");
#endif
        done += static_cast<std::size_t>(n);
    }
#ifndef _WIN32
    if (::fstat(file.value, &info) || info.st_nlink != 1 || info.st_size < 0 ||
        static_cast<std::uint64_t>(info.st_size) != length)
        fail("stream.io", "", hash, "Block changed during read");
#endif
    if (sha256(bytes) != hash) fail("stream.digest", "", hash, "Block SHA-256 mismatch");
    return bytes;
}
} // namespace

struct Streams::Impl {
    explicit Impl(fs::path root) : store(std::move(root)) {
        // A trailing slash must not cause O_NOFOLLOW to follow a directory symlink.
        while (store.has_relative_path() && store.filename().empty()) store = store.parent_path();
        if (!store.empty() && (store.filename() == "." || store.filename() == ".."))
            fail("stream.store", "", "store", "Expected a directory name");
    }

    fs::path store;
    std::shared_mutex mounts_mutex;
    Mounts mounts;
    std::mutex cache_mutex;
    std::list<std::pair<std::string, std::string>> cache;
    std::size_t cached{};

    const Entry& get(std::string_view path) const {
        if (!portable_path(path)) fail("stream.missing", "", "path", "Invalid logical path");
        const auto it = mounts.files.find(fold(path));
        if (it == mounts.files.end())
            fail("stream.missing", "", std::string(path), "Logical path is not mounted");
        return *it->second;
    }

    // Called under cache_mutex. Each cache miss is single-flight, including
    // concurrent readers of the same block. No reference escapes the lock.
    const std::string& load(const std::string& hash) {
        auto it = std::find_if(cache.begin(), cache.end(), [&](const auto& item) {
            return item.first == hash;
        });
        if (it != cache.end()) {
            cache.splice(cache.begin(), cache, it);
        } else {
            const auto length = mounts.lengths.at(hash);
            while (cached + length > cache_limit || cache.size() >= 256) {
                cached -= cache.back().second.size();
                cache.pop_back();
            }
            cache.emplace_front(hash, block(store, hash, length, true));
            cached += cache.front().second.size();
        }
        return cache.front().second;
    }
};

Streams::Streams(fs::path store) : impl_(std::make_unique<Impl>(std::move(store))) {}
Streams::~Streams() = default;
Streams::Streams(Streams&&) noexcept = default;
Streams& Streams::operator=(Streams&&) noexcept = default;

void Streams::mount(std::string_view key, const Package& package) {
    std::unique_lock guard(impl_->mounts_mutex);
    impl_->mounts.add(std::string(key), package);
}

void Streams::mount(const Json& lock, const Library& library) {
    std::unique_lock guard(impl_->mounts_mutex);
    auto candidate = impl_->mounts;
    if (!lock.contains("resources") || !lock.at("resources").is_object())
        fail("stream.lock", "", "resources", "Expected resolved resources");
    for (const auto& [key, selected] : lock.at("resources").items()) {
        if (!is_stream_key(key)) continue;
        if (!selected.is_string()) fail("stream.lock", "", key, "Missing resource owner");
        const auto& id = selected.get_ref<const std::string&>();
        if (!library.contains(id) || !lock.contains("packages") || !lock.at("packages").contains(id))
            fail("stream.lock", id, key, "Selected package is not installed or locked");
        const auto& package = library.at(id);
        const auto& identity = lock.at("packages").at(id);
        const auto& manifest = package.manifest;
        if (!manifest.contains("id") || manifest.at("id") != selected)
            fail("stream.lock", id, key, "Package identity mismatch");
        for (const auto field : {"version", "digest"})
            if (!identity.contains(field) || !manifest.contains(field) ||
                identity.at(field) != manifest.at(field))
                fail("stream.lock", id, key, "Selected package does not match locked version or digest");
        candidate.add(key, package);
    }
    impl_->mounts = std::move(candidate);
}

bool Streams::contains(std::string_view path) const {
    std::shared_lock guard(impl_->mounts_mutex);
    return portable_path(path) && impl_->mounts.files.contains(fold(path));
}

std::string Streams::owner(std::string_view path) const {
    std::shared_lock guard(impl_->mounts_mutex);
    return impl_->get(path).owner;
}

std::uint64_t Streams::size(std::string_view path) const {
    std::shared_lock guard(impl_->mounts_mutex);
    return impl_->get(path).size;
}

std::size_t Streams::read(std::string_view path, std::uint64_t offset, std::span<char> out) const {
    std::shared_lock guard(impl_->mounts_mutex);
    const auto& file = impl_->get(path);
    if (offset > file.size)
        fail("stream.range", file.owner, std::string(path), "Offset exceeds end of file");
    const auto count = static_cast<std::size_t>(std::min<std::uint64_t>(out.size(), file.size - offset));
    if (!count) return 0;
    if (!file.chunk_size) {
        std::memcpy(out.data(), file.bytes.data() + static_cast<std::size_t>(offset), count);
        return count;
    }
    std::size_t done = 0;
    while (done < count) {
        const auto index = static_cast<std::size_t>(offset / file.chunk_size);
        const auto within = static_cast<std::size_t>(offset % file.chunk_size);
        std::lock_guard cache_guard(impl_->cache_mutex);
        const auto& bytes = impl_->load(file.hashes[index]);
        const auto n = std::min(count - done, bytes.size() - within);
        std::memcpy(out.data() + done, bytes.data() + within, n);
        done += n;
        offset += n;
    }
    return count;
}

Lengths Streams::expected() const {
    std::shared_lock guard(impl_->mounts_mutex);
    return impl_->mounts.lengths;
}

void Streams::verify(bool full) const {
    std::shared_lock guard(impl_->mounts_mutex);
    for (const auto& [hash, length] : impl_->mounts.lengths) {
        std::lock_guard cache_guard(impl_->cache_mutex);
        block(impl_->store, hash, length, full);
    }
}
} // namespace pal4::mods
