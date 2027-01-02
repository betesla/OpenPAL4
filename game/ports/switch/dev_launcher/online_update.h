#pragma once

#include "transfer_protocol.h"
#include <filesystem>
#include <functional>

namespace pal4::dev {
struct OnlineRelease {
    std::uint64_t version{};
    UploadHeader artifact;
};

inline OnlineRelease ParseOnlineRelease(std::string_view contents) {
    if (!contents.empty() && contents.back() == '\n') contents.remove_suffix(1);
    if (!contents.empty() && contents.back() == '\r') contents.remove_suffix(1);
    if (contents.size() > 256 || contents.find_first_of("\r\n\t") != std::string_view::npos)
        throw std::runtime_error("invalid update manifest");
    std::istringstream input{std::string(contents)};
    std::string protocol, version, bytes, sha, extra;
    if (!(input >> protocol >> version >> bytes >> sha) || protocol != "PAL4VK1" || (input >> extra))
        throw std::runtime_error("invalid update manifest");
    const auto release = UploadNumber(version);
    if (!release) throw std::runtime_error("invalid update version");
    return {release, ParseUpload("PAL4PUT1 " + bytes + " " + sha)};
}

using UpdateProgress = std::function<bool(std::string_view, std::uint64_t, std::uint64_t)>;
bool OnlineUpdateConfigured() noexcept;
std::string UpdateVulkan(const std::filesystem::path& target, const UpdateProgress&);
}  // namespace pal4::dev
