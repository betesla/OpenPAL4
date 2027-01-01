#pragma once
#include "core/base/data_sha256.h"
#include "core/resources/game_path.h"
#include "core/resources/package.h"
#include "core/scene/actor_texture_mount.h"
#include "core/scene/arena_source.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>

namespace actor_fixture {
using namespace pal4::portable;
namespace fs=std::filesystem;
inline void require(bool value,const std::string& message){
    if(!value)throw std::runtime_error("actor texture fixture: "+message);
}
struct Entry {std::string hash;unsigned size{},width{},height{};};

// Test transport only: caller has verified both author signatures with verify.py.
// Do not involve the game's profile, executable add-ons, renderer or save slots.
struct Mount final : ResourceMount {
    fs::path store;
    std::map<std::string,Entry> files;
    mutable std::set<std::string> reads;
    bool lookup(const char* name,std::uint64_t& size)const override{
        auto it=files.find(name);
        if(it==files.end())return false;
        size=it->second.size;return true;
    }
    void read(const char* name,std::uint64_t pos,std::span<std::uint8_t> out)const override{
        auto& entry=files.at(name);
        require(!pos && out.size()==entry.size,"unexpected partial request");
        std::ifstream file(store/entry.hash,std::ios::binary);
        require(bool(file.read(reinterpret_cast<char*>(out.data()),static_cast<std::streamsize>(out.size()))) &&
                file.peek()==std::char_traits<char>::eof(),"block length");
        pal4::integrity::DataSha256 sha;
        sha.Update(out.data(),out.size());
        require(sha.Finish()==entry.hash,"block digest");
        reads.emplace(name);
    }
};
inline int Run(const fs::path& data,const fs::path& mapping,const fs::path& store){
    auto mount=std::make_shared<Mount>();
    mount->store=store;
    std::ifstream input(mapping);
    std::string key;
    Entry item;
    constexpr std::string_view prefix="actors/palactor/";
    while(input>>key>>item.hash>>item.size>>item.width>>item.height){
        require(key.starts_with(prefix) && item.hash.size()==64 &&
                item.hash.find_first_not_of("0123456789abcdef")==item.hash.npos &&
                mount->files.emplace(key,item).second,"invalid fixture record");
    }
    require(input.eof() && !mount->files.empty(),"missing mapping");
    std::ifstream bytes(ResolveOriginalPath(data/"palactor.cpk"),std::ios::binary);
    PackageReader physical(bytes);
    ArenaSource source(data);
    gameResources.publish(mount);
    struct Cleanup {
        const ResourceMount* mounted;
        ~Cleanup(){gameResources.withdraw(mounted);}
    } cleanup{mount.get()};
    require(!MountedActorTexture("palobject.cpk","101/101_2.png") &&
            !MountedActorTexture("palactor.cpk","101/../101_2.png") &&
            !MountedActorTexture("palactor.cpk","101/101.dff"),"dictionary escaped");
    unsigned matched{};
    for(const auto& [logical,entry]:mount->files){
        auto member=logical.substr(prefix.size());
        const auto split=member.find('/');
        require(split!=member.npos,"missing actor folder");
        auto folder=member.substr(0,split),image=member.substr(split+1);
        std::replace(member.begin(),member.end(),'/','\\');
        if(physical.Find(member))++matched;
        const auto dir="gamedata\\PALActor\\"+folder+"\\";
        const auto texture=source.ReadOriginalTexture(dir,image.substr(0,image.size()-4));
        require(texture.width==entry.width && texture.height==entry.height && mount->reads.contains(logical),
                "wrong layer or decode: "+logical);
        require(texture.original_dds==image.ends_with(".dds"),"changed texture encoding");
    }
    require(mount->reads.size()==mount->files.size(),"unread entries");
    const auto count=mount->reads.size();
    mount->reads.clear();
    ArenaSource actors(data); // cold cache: requests must come from DFF materials
    for(const char* id:{"101","103","105","106"}){
        const std::string model=id;
        auto dir="gamedata\\PALActor\\"+model+"\\";
        auto actor=actors.ReadOriginalActorResource(dir,model,{},true);
        require(!actor.mesh.textures.empty(),"empty actor: "+model);
        auto first=mount->reads.lower_bound(std::string(prefix)+model+"/");
        require(first!=mount->reads.end() && first->starts_with(std::string(prefix)+model+"/"),
                "no authored material requested for "+model);
    }
    auto hits=mount->reads.size();
    gameResources.withdraw(mount.get());
    require(!MountedActorTexture("palactor.cpk","101\\101_2.png"),"stale mount");
    (void)actors.ReadOriginalActorResource("gamedata\\PALActor\\101\\","101",{},true);
    require(mount->reads.size()==hits,"stale mounted actor");
    std::cout<<"mounted="<<count<<" physicalSamePath="<<matched<<" fourPlayerBodyHits="<<hits<<"\n";
    return 0;
}
} // namespace actor_fixture
