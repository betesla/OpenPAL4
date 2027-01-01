#pragma once
#include "mods.h"
#include "paths.h"
#include <set>

namespace pal4::mods {
// Derive immutable package identities from already verified catalog entries.
inline Json describe_work(const Json& declaration, const Catalog& catalog) {
    if (!declaration.is_object() || !declaration.contains("members") || !declaration.at("members").is_array() ||
        !declaration.contains("id") || !declaration.at("id").is_string())
        fail("work.invalid", "", "work", "Invalid declaration");
    Json result={{"id",declaration.at("id")}, {"packages",Json::array()}};
    std::set<std::string> members;
    std::string signer, version;
    for (const auto& item : declaration.at("members")) {
        if (!item.is_string()) fail("work.invalid", "", "work.members", "Invalid member");
        const auto id=item.get<std::string>();
        if (!members.insert(id).second || !catalog.contains(id)) fail("work.incomplete", id, "work.members", "Member unavailable or duplicated");
        const auto& manifest=catalog.at(id);
        if (!manifest.contains("work") || manifest.at("work")!=declaration)
            fail("work.declaration", id, "work", "Member declaration differs");
        const auto key=manifest.value("workSigner",std::string{}), v=manifest.at("version").get<std::string>();
        if (key.empty() || (!signer.empty() && signer!=key) || (!version.empty() && version!=v))
            fail("work.signer", id, "work", "Version or verified signer differs");
        signer=key; version=v;
        result["packages"].push_back({{"id",id},{"version",v},{"sha256",manifest.at("digest")}});
    }
    if (members.empty()) fail("work.incomplete", "", "work.members", "Empty work");
    result["version"]=version;
    return result;
}
// Work descriptions are caller-approved metadata, never a substitute for package
// signature verification. Catalog contains already verified manifests.
inline Json work_resource_families(const Json& work, const Catalog& catalog, const Json& prefixes) {
    if (!work.is_object() || !work.contains("packages") || !work.at("packages").is_array() ||
        !prefixes.is_array()) fail("work.invalid", "", "work", "Expected work packages and family prefixes");
    std::set<std::string> members;
    for (const auto& item : work.at("packages")) {
        if (!item.is_object() || !item.contains("id") || !item.at("id").is_string())
            fail("work.invalid", "", "packages", "Invalid work member");
        const auto id = item.at("id").get<std::string>();
        if (!members.insert(id).second || !catalog.contains(id))
            fail("work.invalid", id, "packages", "Duplicate or unavailable member");
        if (!item.contains("version") || !item.contains("sha256") ||
            item.at("version") != catalog.at(id).at("version") || item.at("sha256") != catalog.at(id).at("digest"))
            fail("work.identity", id, "packages", "Version or signed package digest differs");
    }
    Json families = Json::object();
    for (const auto& item : prefixes) {
        if (!item.is_string()) fail("work.invalid", "", "families", "Expected family prefix");
        const auto prefix=item.get<std::string>();
        if (prefix.empty() || prefix.back()!='/' || !portable_path(prefix.substr(0,prefix.size()-1)) || fold(prefix)!=prefix)
            fail("work.invalid", "", prefix, "Invalid family prefix");
        for (const auto& [prior, _] : families.items())
            if (prefix.starts_with(prior) || prior.starts_with(prefix))
                fail("work.invalid", "", prefix, "Overlapping family prefixes");
        std::string owner;
        for (const auto& id : members) {
            if (!catalog.at(id).contains("resources")) continue;
            const auto& resources=catalog.at(id).at("resources");
            for (const auto& [key, _] : resources.items()) if (key.starts_with(prefix)) {
                if (!owner.empty() && owner!=id) fail("work.family", id, prefix, "Work splits one family across packages");
                owner=id;
            }
        }
        if (owner.empty()) fail("work.family", "", prefix, "Work has no provider for family");
        families[prefix]=owner;
    }
    return families;
}
}
