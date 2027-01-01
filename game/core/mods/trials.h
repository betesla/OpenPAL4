#pragma once
#include "mods.h"
#include <cstdio>
#include <cstring>

namespace pal4::mods {
inline Json list_trials(const Library& library,const Json& lock){
    Json out=Json::array();
    for(const auto& [owner,record]:lock.at("packages").items()){
        const auto& package=library.at(owner);
        const auto& m=package.manifest;
        if(package.verified_signer.empty() || m.at("digest")!=record.at("digest") ||
           m.at("version")!=record.at("version") || m.at("id")!=owner)
            fail("trial.lock",owner,"trials","Package not verified against activation lock");
        if(!m.contains("trials"))continue;
        for(auto t:m.at("trials")){
            t["package"]=owner;t["digest"]=m.at("digest");t["version"]=m.at("version");
            for(const char* k:{"instructions","description","preview"})if(!t.contains(k))t[k]="";
            out.push_back(std::move(t));
        }
    }
    return out;
}

inline void extract_trial(const Library& library,const Json& lock,const std::string& owner,
                          const std::string& id,const std::filesystem::path& dest,bool preview=false){
    for(const auto& item:list_trials(library,lock)){
        if(item.at("package")!=owner || item.at("id")!=id)continue;
        const auto key=item.at(preview?"preview":"save").get<std::string>();
        if(key.empty())break;
        const auto& bytes=library.at(owner).files.at(key);
#ifdef _WIN32
        auto* fp=_wfopen(dest.c_str(),L"wbx");
#else
        auto* fp=std::fopen(dest.c_str(),"wbx");
#endif
        if(!fp)fail("trial.create",owner,id,"Trial destination must be new");
        const auto written=std::fwrite(bytes.data(),1,bytes.size(),fp);
        if(std::fclose(fp)!=0 || written!=bytes.size()){
            std::error_code ec;
            std::filesystem::remove(dest,ec);
            fail("trial.write",owner,id,"Cannot write trial");
        }
        return;
    }
    fail("trial.missing",owner,id,"No selected trial asset");
}
} // namespace pal4::mods
