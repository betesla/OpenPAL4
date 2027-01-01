#pragma once
#include "mods.h"
#include "paths.h"
#include <set>

namespace pal4::mods {
namespace documents {
// Only the names INSIDE a user-requested ZIP can be non-ASCII. These never
// become host paths. Keep the archive portable across Windows and Android.
inline bool valid_name(std::string_view path) {
    if (path.empty() || path.size()>768 || path.back()=='/' ||
        path.find_first_of("\\:*?\"<>|")!=path.npos) return false;
    for (unsigned char ch:path) if (ch<32 || ch==127) return false;
    for (const auto prefix:{"\xe2\x80","\xe2\x81"}) {
        for (size_t i=path.find(prefix); i!=path.npos; i=path.find(prefix,i+2)) {
            const unsigned char last=path[i+2];
            if (static_cast<unsigned char>(prefix[1])==0x80 ? last>=0xaa && last<=0xae
                                                            : last>=0xa6 && last<=0xa9) return false;
        }
    }
    while (!path.empty()) {
        const auto part=path.substr(0,path.find('/'));
        if (part.empty() || part.size()>240 || part.front()==' ' || part.front()=='.' ||
            part.back()==' ' || part.back()=='.') return false;
        auto stem=fold(part.substr(0,part.find('.')));
        while (!stem.empty() && stem.back()==' ') stem.pop_back();
        if (stem=="con" || stem=="aux" || stem=="prn" || stem=="nul" ||
            stem=="conin$" || stem=="conout$" ||
            (stem.size()==4 && (stem.starts_with("com") || stem.starts_with("lpt")) &&
             stem.back()>='0' && stem.back()<='9')) return false;
        if (part.size()==path.size()) break;
        path.remove_prefix(part.size()+1);
    }
    return true;
}

// Call on read_package() output, not a catalog row. Reconstruct byte ranges
// of canonical P4MOD1 (the reader enforces strictly increasing member names).
// Each platform verifies every range as it writes a ZIP, without accepting a
// caller-supplied filesystem destination or binary payload in the JSON bridge.
inline Json plan(const Package& package) {
    const auto& mod=package.manifest;
    const auto id=mod.at("id").get<std::string>();
    const std::string prefix="docs/"+id+"/";
    const auto check=[&](bool ok) {
        if (!ok) fail("documents.invalid",id,"docs","Invalid or inconsistent document collection");
    };
    check(!package.verified_signer.empty() && mod.contains("resources"));
    const auto& resources=mod.at("resources");
    const auto member=[&](const std::string& key) {
        check(key.starts_with(prefix) && resources.contains(key) && resources.at(key).is_string());
        auto path=resources.at(key).get<std::string>();
        check(package.files.contains(path));
        return path;
    };
    const auto& raw=package.files.at(member(prefix+"index.json"));
    check(raw.size()<=(512u<<10));
    const auto index=parse_json(raw,"docs");
    check(index.is_object() && index.contains("schema") && index.at("schema")==1 &&
          index.contains("id") && index.at("id")==id && index.contains("files") &&
          index.at("files").is_array() && !index.at("files").empty() && index.at("files").size()<=1024);
    std::map<std::string,size_t> offsets;
    size_t offset=12;
    for (const auto& [name,data]:package.files) {
        offset+=8+name.size();
        offsets.emplace(name,offset);
        offset+=data.size();
    }
    Json files=Json::array();
    std::set<std::string> paths,keys,members;
    for (const auto& row:index.at("files")) {
        check(row.is_object() && row.contains("path") && row.at("path").is_string() &&
              row.contains("resource") && row.at("resource").is_string());
        const auto path=row.at("path").get<std::string>();
        const auto key=row.at("resource").get<std::string>();
        check(valid_name(path) && paths.insert(fold(path)).second && keys.insert(key).second);
        const auto file=member(key);
        const auto dot=path.rfind('.');
        check(dot!=path.npos && members.insert(file).second);
        const auto suffix=fold(path.substr(dot));
        check((suffix==".txt" || suffix==".pdf" || suffix==".doc" || suffix==".docx" || suffix==".xlsx") &&
              fold(key).ends_with(suffix) && fold(file).ends_with(suffix));
        const auto& bytes=package.files.at(file);
        check(!bytes.empty() && !bytes.starts_with("MZ") && row.contains("size") &&
              row.at("size").is_number_unsigned() && row.at("size")==bytes.size() &&
              row.contains("sha256") && row.at("sha256")==sha256(bytes));
        files.push_back({{"path",path},{"size",bytes.size()},{"sha256",row.at("sha256")},{"offset",offsets.at(file)}});
    }
    for (const auto& name:paths)
        for (auto pos=name.find('/');pos!=name.npos;pos=name.find('/',pos+1))
            check(!paths.contains(name.substr(0,pos)));
    return {{"id",id},{"digest",mod.at("digest")},{"files",std::move(files)}};
}
} // namespace documents
} // namespace pal4::mods
