#pragma once
#include "core/saves/layer_namespaces.h"
#include <algorithm>
#include <filesystem>
#include <fstream>

namespace pal4::portable {
namespace branch_detail {
// Repeated background saves are children of the same live manual snapshot.
// Only the current session may rotate such siblings. The staged fingerprint
// must match the next on-disk DAT; an aborted rename cannot grant continuity.
struct RecoveryCursor {
    std::filesystem::path path;
    std::size_t size{};
    std::uint32_t checksum{};
    std::string head;
    bool matches(const std::filesystem::path& dat,std::span<const std::byte> prior,
                 const SaveLayers& state) const {
        return path==dat && head==state.snapshot && size==prior.size() && prior.size()>=4 &&
               checksum==layer_detail::Crc(prior.first(prior.size()-4));
    }
};
// Keep one per-thread cursor across translation units, including MinGW TLS.
inline RecoveryCursor& SessionCursor() {
    static thread_local RecoveryCursor cursor;
    return cursor;
}
inline bool Layered(const std::filesystem::path& path) {
    if(!std::filesystem::is_regular_file(std::filesystem::symlink_status(path)))
        throw std::runtime_error("unsafe branch input");
    std::ifstream in(path,std::ios::binary);
    if(!in)throw std::runtime_error("cannot inspect branch input");
    std::array<char,8> head{};
    in.read(head.data(),head.size());
    return in.gcount()>=5 && !std::memcmp(head.data(),"P4LAY",5);
}
inline std::vector<std::byte> Read(const std::filesystem::path& file) {
    const auto size=std::filesystem::file_size(file);
    if(size>kMaxLayerArchive)throw std::runtime_error("branch too large");
    std::vector<std::byte> data(static_cast<std::size_t>(size));
    std::ifstream input(file,std::ios::binary);
    if(!input.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(size)) ||
       input.peek()!=std::char_traits<char>::eof())
        throw std::runtime_error("branch input changed");
    return data;
}
inline bool Continues(const SaveLayers& prior,const SaveLayers& next,bool sameSession) {
    if(prior.world!=next.world || prior.lineage!=next.lineage || prior.lock!=next.lock ||
       (next.parent!=prior.snapshot && !(sameSession && prior.parent==next.parent)))return false;
    // Dropping a layer, changing signer/schema or switching to a new
    // continuation baseline is a compatibility boundary, not an ordinary save.
    for(const auto& layer:prior.layers){
        if(std::none_of(next.layers.begin(),next.layers.end(),[&](const SaveLayer& n){
            if(n.package!=layer.package || n.author!=layer.author || n.schema!=layer.schema ||
               n.baseline!=layer.baseline || n.dependencies!=layer.dependencies)return false;
            if(n.baseline!=records::marker || n.payload==layer.payload)return true;
            try{
                const auto entries=records::Open(n);
                for(const auto& [key,old]:records::Open(layer)){
                    auto it=entries.find(key);
                    if(it==entries.end() || it->second.schema!=old.schema ||
                       it->second.baseline!=old.baseline || it->second.dependencies!=old.dependencies)return false;
                }
                return true;
            }catch(const std::runtime_error&){return false;}
        }))return false;
    }
    return true;
}
}

inline void ResetLayerRecoverySession() noexcept {branch_detail::SessionCursor()={};}

// The menu still owns its numbered destination. Retain the old complete DAT
// outside that namespace across subsequent rotations of .previous. Never use
// an archive-supplied lineage, world or snapshot string as a filesystem name.
inline std::filesystem::path RetainCompatibilityBranch(const std::filesystem::path& dat,
        const std::filesystem::path& candidate,bool recovery=false) {
    namespace fs=std::filesystem;
    const bool present=fs::exists(fs::symlink_status(dat));
    if(!present && !recovery)return {};
    const bool before=present && branch_detail::Layered(dat),after=branch_detail::Layered(candidate);
    if(recovery && !after)ResetLayerRecoverySession();
    if(!before && !after)return {};
    auto old=present?branch_detail::Read(dat):std::vector<std::byte>{};
    auto previous=DecodeLayerArchive(old);
    if(after){
        auto bytes=branch_detail::Read(candidate);
        auto next=DecodeLayerArchive(bytes);
        auto& cursor=branch_detail::SessionCursor();
        const bool sameSession=recovery && before && cursor.matches(dat,old,previous.state);
        if(recovery)cursor={dat,bytes.size(),layer_detail::Crc(std::span(bytes).first(bytes.size()-4)),
                            next.state.snapshot};
        if(!present || old==bytes || (before && branch_detail::Continues(previous.state,next.state,sameSession)))
            return {};
    }
    auto dir=dat.parent_path()/".pal4-branches";
    if(!fs::exists(fs::symlink_status(dir)))fs::create_directory(dir);
    if(!fs::is_directory(fs::symlink_status(dir)))throw std::runtime_error("unsafe branch directory");
    // A CRC including its own LE trailer has a constant residue. Exclude
    // that trailer and always compare the bytes, even for equal-length files.
    auto data=std::span<const std::byte>(old);
    if(before)data=data.first(data.size()-4);
    const auto stem=dat.stem().string()+"-"+std::to_string(layer_detail::Crc(data))+"-"+std::to_string(old.size());
    auto output=dir/(stem+".dat");
    for(unsigned i=1;fs::exists(fs::symlink_status(output));++i){
        if(!fs::is_regular_file(fs::symlink_status(output)) || i>64)
            throw std::runtime_error("unsafe or crowded branch destination");
        if(branch_detail::Read(output)==old)return output;
        output=dir/(stem+"-"+std::to_string(i)+".dat");
    }
    const auto temp=dir/(stem+".tmp");
    if(fs::exists(fs::symlink_status(temp))){
        if(!fs::is_regular_file(fs::symlink_status(temp)))throw std::runtime_error("unsafe branch stage");
        fs::remove(temp);
    }
    try{
        fs::copy_file(dat,temp);
        if(branch_detail::Read(temp)!=old)throw std::runtime_error("branch verification failed");
        fs::rename(temp,output);
    }catch(...){
        std::error_code ignored;
        fs::remove(temp,ignored);
        throw;
    }
    return output;
}
}
