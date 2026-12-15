#include "ports/windows_rw/bink/native_bink_package_source.h"

#include "core/resources/native_package_archive.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace pal4 {

namespace {

bool HasRoomForMovie(const char* directory, const std::size_t bytes) {
    ULARGE_INTEGER available{};
    if (!GetDiskFreeSpaceExA(directory, &available, nullptr, nullptr))
        return false;
    constexpr unsigned long long reserve = 8ull * 1024ull * 1024ull;
    return available.QuadPart >= static_cast<unsigned long long>(bytes) +
                                      reserve;
}

}  // namespace

NativeBinkPackageSource::~NativeBinkPackageSource() {
    Close();
}

bool NativeBinkPackageSource::Open(const char* archive_path,
                                   const char* member_name) {
    Close();
    if (archive_path == nullptr || member_name == nullptr) return false;
    NativePackageArchive archive;
    if (!archive.Open(archive_path)) return false;
    const auto bytes = archive.ReadMember(member_name);
    if (!bytes || bytes->size() < 4u ||
        std::string_view(reinterpret_cast<const char*>(bytes->data()), 3u) !=
            "BIK")
        return false;

    char directory[MAX_PATH]{};
    const auto directory_length = GetTempPathA(MAX_PATH, directory);
    if (directory_length == 0u || directory_length >= MAX_PATH)
        throw std::runtime_error("Cannot locate temporary movie directory");
    std::string fallback_directory;
    const char* output_directory = directory;
    if (!HasRoomForMovie(output_directory, bytes->size())) {
        fallback_directory = std::filesystem::absolute(archive_path)
                                 .parent_path().string();
        if (!HasRoomForMovie(fallback_directory.c_str(), bytes->size()))
            throw std::runtime_error("Insufficient space for temporary movie");
        output_directory = fallback_directory.c_str();
    }
    char path[MAX_PATH]{};
    if (GetTempFileNameA(output_directory, "p4b", 0u, path) == 0u)
        throw std::runtime_error("Cannot create temporary movie path");
    temporary_path_ = path;
    try {
        std::ofstream output(temporary_path_,
                             std::ios::binary | std::ios::trunc);
        if (!output ||
            !output.write(reinterpret_cast<const char*>(bytes->data()),
                          static_cast<std::streamsize>(bytes->size())))
            throw std::runtime_error("Cannot extract movie from CPK");
        output.close();
        if (!output)
            throw std::runtime_error("Cannot finish temporary movie file");
        if (!decoder_.OpenFile(temporary_path_.c_str())) {
            Close();
            return false;
        }
        return true;
    } catch (...) {
        Close();
        throw;
    }
}

void NativeBinkPackageSource::Close() {
    decoder_.Close();
    if (!temporary_path_.empty()) {
        DeleteFileA(temporary_path_.c_str());
        temporary_path_.clear();
    }
}

}  // namespace pal4
