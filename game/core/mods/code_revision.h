#pragma once
#include "mods.h"
#include <set>

namespace pal4::mods {
// Source location and implementation fingerprints are generated metadata.
// The resolver still rejects changes to an active consumer's pinned ABI.
inline void CheckCodeRevision(const Package& before,const Package& next) {
    const auto& m=before.manifest;
    const std::string id=m.at("id");
    const auto canonical=[](Json doc){
        doc.erase("digest");
        if(doc.contains("functions"))for(auto& fn:doc.at("functions")){
            fn.erase("line");
            fn.erase("fingerprint");
        }
        return doc;
    };
    if(m.at("role")!="extension" || before.verified_signer.empty() ||
       next.verified_signer!=before.verified_signer || canonical(m)!=canonical(next.manifest) ||
       before.files.size()!=next.files.size())
        fail("code.restart",id,"mod.json","Author, manifest or exported interface changed");
    std::set<std::string> executable,sources;
    if(m.contains("entry")){
        executable.insert("dist/main.js");
        sources.insert("dist/main.js.map");
        sources.insert(m.at("entry").get<std::string>());
    }
    if(m.contains("wasm")){
        executable.insert(m.at("wasm").get<std::string>());
        if(m.contains("wasmSource"))sources.insert(m.at("wasmSource").get<std::string>());
    }
    if(m.contains("resources"))for(const auto& [key,path]:m.at("resources").items()){
        const auto& file=path.get_ref<const std::string&>();
        executable.erase(file);
        sources.erase(file);
    }
    bool changed=false;
    for(const auto& [name,bytes]:next.files){
        const auto old=before.files.find(name);
        if(old==before.files.end())fail("code.restart",id,name,"Member list changed");
        if(old->second==bytes || name=="mod.json")continue;
        if(executable.contains(name))changed=true;
        else if(!sources.contains(name))fail("code.restart",id,name,"Only guest code may change");
    }
    if(!changed)fail("code.unchanged",id,"entry","No executable change");
}
}
