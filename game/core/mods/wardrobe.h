#pragma once
#include "mods.h"
#include "paths.h"
#include <set>
#include <vector>

namespace pal4::mods::wardrobe {
// Grant is created only by the host after explicit player approval, never by a MOD.
// It is bound to immutable authenticated package identity and exact resource keys.
struct Grant {
    std::string owner, digest, signer;
    std::set<std::string> keys;
};
inline const Package& checked(const Library& library, const Grant& g) {
    auto it=library.find(g.owner);
    if(it==library.end() || g.signer.empty() || it->second.verified_signer!=g.signer ||
       it->second.manifest.value("id",std::string{})!=g.owner ||
       it->second.manifest.value("digest",std::string{})!=g.digest || g.digest.size()!=64 ||
       g.digest.find_first_not_of("0123456789abcdef")!=std::string::npos)
        fail("wardrobe.identity",g.owner,"grant","Granted package is unavailable or changed");
    return it->second;
}
// An exact declared VFS actor resource only: no guest entry, arbitrary content,
// script, shader, or stream descriptor can be fetched through this interface.
inline std::string read(const Library& library,const Grant& grant,const std::string& key) {
    const auto& package=checked(library,grant);
    if(!grant.keys.contains(key) || !portable_path(key) || fold(key)!=key ||
       !key.starts_with("actors/palactor/") ||
       !(key.ends_with(".dff") || key.ends_with(".png") || key.ends_with(".dds") || key.ends_with(".anm")))
        fail("wardrobe.denied",grant.owner,key,"Resource is outside the explicit actor grant");
    const auto& resources=package.manifest.at("resources");
    if(!resources.is_object() || !resources.contains(key) || !resources.at(key).is_string())
        fail("wardrobe.missing",grant.owner,key,"Granted resource is not declared");
    auto member=resources.at(key).get<std::string>();
    if(!portable_path(member) || !member.starts_with("content/"))
        fail("wardrobe.member",grant.owner,key,"Invalid package member");
    auto it=package.files.find(member);
    if(it==package.files.end())fail("wardrobe.missing",grant.owner,key,"Missing signed bytes");
    return it->second;
}
// Stable persisted identity; the host must revalidate the grant and resources
// after every startup and fall back without modifying the main save on failure.
inline Json selection(const Grant& g,const std::string& actor,const std::string& part,
                      const std::string& key) {
    if(!portable_path(actor) || actor.find('/')!=actor.npos || !portable_path(part) ||
       part.find('/')!=part.npos || !g.keys.contains(key))
        fail("wardrobe.selection",g.owner,key,"Invalid actor, part or ungranted resource");
    return {{"schema",1},{"actor",actor},{"part",part},{"package",g.owner},
            {"digest",g.digest},{"signer",g.signer},{"resource",key}};
}
// Restore never trusts a saved grant. The host supplies the current independently
// approved grants after signature verification; changed packages remain inactive.
inline std::string restore(const Library& library,const std::vector<Grant>& grants,const Json& saved) {
    if(!saved.is_object() || saved.value("schema",0)!=1)
        fail("wardrobe.selection","","schema","Invalid saved selection");
    for(const auto& g:grants) {
        if(saved.value("package",std::string{})!=g.owner ||
           saved.value("digest",std::string{})!=g.digest ||
           saved.value("signer",std::string{})!=g.signer)continue;
        auto key=saved.value("resource",std::string{});
        (void)selection(g,saved.value("actor",std::string{}),saved.value("part",std::string{}),key);
        return read(library,g,key);
    }
    fail("wardrobe.authorization",saved.value("package",std::string{}),"selection",
         "Saved selection is not currently authorized");
}

}
