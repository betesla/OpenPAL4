#pragma once

#include "transfer_protocol.h"
#include <switch.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <span>
#include <utility>

namespace pal4::dev {

inline std::string Sha256Hex(Sha256Context& context) {
    std::array<unsigned char,32> bytes{};
    sha256ContextGetHash(&context, bytes.data());
    constexpr char hex[] = "0123456789abcdef";
    std::string result;
    result.reserve(64);
    for (auto byte : bytes) {
        result += hex[byte >> 4];
        result += hex[byte & 15];
    }
    return result;
}

inline std::string InstalledHash(const std::filesystem::path& path, std::uint64_t* size = nullptr) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return {};
    Sha256Context context;
    sha256ContextCreate(&context);
    std::array<char,65536> buffer{};
    std::uint64_t bytes{};
    while (input) {
        input.read(buffer.data(), buffer.size());
        const auto n = input.gcount();
        if (n > 0) {
            sha256ContextUpdate(&context, buffer.data(), static_cast<std::size_t>(n));
            bytes += static_cast<std::uint64_t>(n);
        }
    }
    if (!input.eof() || input.bad()) return {};
    if (size) *size = bytes;
    return Sha256Hex(context);
}

class StagedArtifact final {
public:
    StagedArtifact(UploadHeader header, std::filesystem::path target,
                   std::filesystem::path temporary, std::filesystem::path backup, bool require_nro)
        : header_(std::move(header)), target_(std::move(target)),
          temporary_(std::move(temporary)), backup_(std::move(backup)), require_nro_(require_nro) {
        std::filesystem::create_directories(target_.parent_path());
        if (std::filesystem::exists(target_) && !std::filesystem::is_regular_file(target_))
            throw std::runtime_error("install destination is not a regular file");
        output_.open(temporary_, std::ios::binary | std::ios::trunc);
        if (!output_) throw std::runtime_error("cannot create staged file");
        sha256ContextCreate(&hash_);
    }
    ~StagedArtifact() {
        if (output_.is_open()) output_.close();
        std::error_code error;
        std::filesystem::remove(temporary_, error);
    }
    void Append(std::span<const char> block) {
        if (block.size() > header_.bytes - received_)
            throw std::runtime_error("artifact exceeds declared size");
        const auto prefix_bytes = std::min(prefix_.size() - prefix_size_, block.size());
        std::copy_n(block.data(), prefix_bytes, prefix_.data() + prefix_size_);
        prefix_size_ += prefix_bytes;
        output_.write(block.data(), static_cast<std::streamsize>(block.size()));
        if (!output_) throw std::runtime_error("SD write failed");
        sha256ContextUpdate(&hash_, block.data(), block.size());
        received_ += block.size();
    }
    void Commit(bool keep_backup) {
        if (received_ != header_.bytes || Sha256Hex(hash_) != header_.sha256)
            throw std::runtime_error("artifact size or SHA-256 mismatch");
        if (require_nro_ && (prefix_size_ < prefix_.size() || std::string_view(prefix_.data() + 16, 4) != "NRO0"))
            throw std::runtime_error("artifact is not NRO0");
        output_.flush();
        if (!output_) throw std::runtime_error("SD flush failed");
        output_.close();
        if (output_.fail()) throw std::runtime_error("SD close failed");
        std::uint64_t size{};
        if (InstalledHash(temporary_, &size) != header_.sha256 || size != header_.bytes)
            throw std::runtime_error("SD readback verification failed");
        const bool previous = std::filesystem::exists(target_);
        if (previous) {
            std::filesystem::remove(backup_);
            std::filesystem::rename(target_, backup_);
        }
        try {
            std::filesystem::rename(temporary_, target_);
        } catch (...) {
            if (previous) std::filesystem::rename(backup_, target_);
            throw;
        }
        if (previous && !keep_backup) std::filesystem::remove(backup_);
    }

private:
    UploadHeader header_;
    std::filesystem::path target_, temporary_, backup_;
    bool require_nro_;
    std::ofstream output_;
    Sha256Context hash_{};
    std::array<char,20> prefix_{};
    std::size_t prefix_size_{};
    std::uint64_t received_{};
};

// The caller selects a fixed destination. Remote paths are never interpreted.
template<typename Read, typename Reply>
std::string ReceiveArtifact(const UploadHeader& header,const char* destination,Read read,Reply reply,
                            const std::filesystem::path& transaction={}){
    const bool usb=!transaction.empty();
    const auto temporary=usb?transaction/"incoming":std::filesystem::path(std::string(destination)+".upload");
    const auto backup=usb?transaction/"replaced":std::filesystem::path(std::string(destination)+".previous");
    StagedArtifact artifact(header,destination,temporary,backup,!usb);
    if(!reply("{\"ready\":true}\n"))throw std::runtime_error("upload client disconnected");
    std::array<char,65536> buffer{};
    auto remaining=header.bytes;
    while(remaining){
        const auto limit=std::min<std::uint64_t>(remaining,buffer.size());
        const auto n=read(buffer.data(),limit);
        if(n<=0 || static_cast<std::uint64_t>(n)>limit)throw std::runtime_error("upload incomplete or timed out");
        artifact.Append({buffer.data(),static_cast<std::size_t>(n)});
        remaining-=static_cast<std::uint64_t>(n);
    }
    artifact.Commit(!usb);
    if(!usb){
        std::ofstream manifest(std::string(destination)+".sha256",std::ios::trunc);
        manifest<<header.sha256<<'\n';manifest.close();
        if(manifest.fail())throw std::runtime_error("artifact manifest write failed");
    }
    return header.sha256;
}

}  // namespace pal4::dev
