#pragma once
#include <nlohmann/json.hpp>
#include <algorithm>
#include <set>
#include <stdexcept>
#include <string>

namespace pal4::mods::actorfx {
using Document = nlohmann::json;

// Validate the resolved owners, not merely membership in the installed library.
// Model and material streams can come from several separately signed packages.
struct Bindings {
    std::set<std::string> models;

    void add(const Document& resources, const std::string& owner, const Document& caps,
             const Document& spec) {
        auto require = [](bool ok, const char* message) {
            if (!ok) throw std::invalid_argument(message);
        };
        auto declared = [&](const char* cap) {
            return caps.is_array() && std::find(caps.begin(),caps.end(),cap) != caps.end();
        };
        auto owned = [&](const std::string& path, const std::string& provider) {
            require(!provider.empty() && !path.empty() && path.find("..")==path.npos &&
                    resources.value(path,std::string{}) == provider, "missing or substituted character resource");
        };
        require(spec.at("schema")==1 && declared("vk.actorfx.cloth@1"), "cloth capability required");
        const auto sha=spec.at("bodySha256").get<std::string>();
        require(sha.size()==64 && sha.find_first_not_of("0123456789abcdef")==sha.npos,
                "invalid character digest");
        owned(spec.at("bodyResource"),spec.at("bodyOwner"));
        owned("stream/"+spec.at("character").get<std::string>(),spec.at("coreOwner"));
        for (auto key:{"outfit","cache"}) owned("stream/"+spec.at(key).get<std::string>(),owner);
        if (spec.contains("skinProfile")) {
            require(declared("vk.actorfx.skin@1"),"skin capability required");
            auto fallback=spec.value("skinOwner",std::string{});
            owned("stream/"+spec.at("skinProfile").get<std::string>(),spec.value("skinWearOwner",fallback));
            require(!spec.value("skinCoreOwner",fallback).empty(),"missing skin core");
        }
        require(models.size()<32 && models.insert(sha).second,"too many or overlapping character bindings");
    }
};
}
