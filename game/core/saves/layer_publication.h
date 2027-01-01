#pragma once

#include "core/saves/layer_archive.h"
#include <filesystem>
#include <fstream>

namespace pal4::portable {
inline std::filesystem::path PreviousSavePath(const std::filesystem::path& dat) {
    return dat.parent_path()/("."+dat.filename().string()+".previous");
}

// A layered DAT is a complete commit record (preview or recovery data included).
// Keep one previous record outside numbered enumeration. A corrupt active file
// must never replace a known-good backup or be overwritten by an empty save.
inline void RetainLayeredSave(const std::filesystem::path& dat) {
    namespace fs=std::filesystem;
    const auto status=fs::symlink_status(dat);
    if(!fs::exists(status))return;
    if(!fs::is_regular_file(status))throw std::runtime_error("unsafe save target");
    std::ifstream input(dat,std::ios::binary);
    if(!input)throw std::runtime_error("cannot verify previous save");
    std::array<char,8> magic{};
    input.read(magic.data(),magic.size());
    const auto count=static_cast<std::size_t>(input.gcount());
    const auto previous=PreviousSavePath(dat);
    if(count<5 || std::memcmp(magic.data(),"P4LAY",5)!=0) {
        // Detect a damaged signature rather than mistaking it for a legacy
        // length-prefixed marker. Unrelated legacy publishers remain untouched.
        unsigned matching{};
        for(std::size_t i=0;i<count;++i)if(magic[i]==kLayerMagic[i])++matching;
        if(matching>=7 || (count<5 && fs::exists(previous)))
            throw std::runtime_error("damaged layered save signature; retain original");
        return;
    }
    const auto size=fs::file_size(dat);
    if(size>kMaxLayerArchive)throw std::runtime_error("oversized previous save");
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    input.clear();
    input.seekg(0);
    if(!input.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(size)))
        throw std::runtime_error("truncated previous save");
    (void)DecodeLayerArchive(bytes);
    auto temp=previous;
    temp+=".tmp";
    for(const auto& path:{previous,temp}) {
        const auto entry=fs::symlink_status(path);
        if(fs::exists(entry) && !fs::is_regular_file(entry))
            throw std::runtime_error("unsafe previous save path");
    }
    try {
        fs::remove(temp);
        fs::copy_file(dat,temp);
        std::ifstream verify(temp,std::ios::binary);
        std::array<std::byte,16384> block;
        for(auto rest=std::span<const std::byte>(bytes); !rest.empty();) {
            const auto n=rest.size()<block.size()?rest.size():block.size();
            if(!verify.read(reinterpret_cast<char*>(block.data()),static_cast<std::streamsize>(n)) ||
               std::memcmp(block.data(),rest.data(),n)!=0)
                throw std::runtime_error("previous save backup verification failed");
            rest=rest.subspan(n);
        }
        if(verify.peek()!=std::char_traits<char>::eof())throw std::runtime_error("previous save backup length mismatch");
        verify.close();
#ifdef __SWITCH__
        fs::remove(previous);
#endif
        fs::rename(temp,previous);
    } catch(...) {
        std::error_code ignored;
        fs::remove(temp,ignored);
        throw;
    }
}
} // namespace pal4::portable
