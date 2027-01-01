#include "party_load.h"
#include <algorithm>

namespace pal4::mods {
Party LoadParty(const Json& lock, const Library& library) {
    std::vector<PartyContent> documents;
    Party party;
    try {
        std::size_t bytes = 0;
        for (const auto& [key,selected] : lock.at("resources").items()) {
            if (!key.starts_with("party/")) continue;
            const auto owner = selected.get<std::string>();
            const auto& package = library.at(owner);
            const auto& m = package.manifest;
            const auto& identity = lock.at("packages").at(owner);
            if (package.verified_signer.empty() || m.at("id") != owner ||
                m.at("digest") != identity.at("digest") || m.at("version") != identity.at("version"))
                fail("party.trust",owner,key,"Expected the signed locked package");
            const auto& text = package.files.at(m.at("resources").at(key).get<std::string>());
            if(text.size()>(1u<<20))fail("party.limit",owner,key,"Party document too large");
            const auto config=Json::parse(text);
            if(config.contains("companions")){
                for(const auto& c:config.at("companions"))if(c.contains("field")){
                    const auto atlas=c.at("field").at("atlas").get<std::string>();
                    const auto& resources=lock.at("resources");
                    const auto selected=[&](const std::string& path){
                        return resources.contains(path) && resources.at(path)==owner;
                    };
                    if(!selected("stream/"+atlas) && !selected("vfs/"+atlas))
                        fail("party.recruit",owner,key,"expected own signed leader atlas");
                }
                const auto caps=m.at("requires").at("capabilities");
                for(const auto* cap:{"vk.party.recruit@1","vk.save.branch@1","vk.party.persist@1"})
                    if(!lock.contains("saveBranch") || std::find(caps.begin(),caps.end(),cap)==caps.end())
                        fail("party.recruit",owner,key,"companion needs signed private campaign");
            }
            if (documents.size() >= 128 || text.size() > (1u << 20) || text.size() > (4u << 20) - bytes)
                fail("party.limit",owner,key,"Party resource budget exceeded");
            bytes += text.size();
            documents.push_back({key,owner,text,package.verified_signer});
        }
        party.load(std::move(documents));
        for (const auto& action : party.actions()) {
            const std::string api = action.event == "ui" ? "ui.actions" : "party.actions";
            const auto& providers = lock.at("providers");
            if (!providers.contains(api) || std::find(providers.at(api).begin(),providers.at(api).end(),
                action.owner) == providers.at(api).end())
                fail("party.provider",action.owner,api,"Action owner is not a selected provider");
            const auto& m = library.at(action.owner).manifest;
            const auto& offer = m.at("provides").at(api);
            if ((!m.contains("entry") && !m.contains("wasm")) ||
                !matches(offer.at("version").get<std::string>(),"^1.0.0") || !offer.contains("methods") ||
                std::find(offer.at("methods").begin(),offer.at("methods").end(),action.handler) == offer.at("methods").end())
                fail("party.handler",action.owner,action.handler,"Expected a published owner action");
            if (m.contains("functions")) {
                for (const auto& fn : m.at("functions")) {
                    if (fn.at("name") == action.handler &&
                        !fn.at("key").get_ref<const std::string&>().ends_with("(i32)->i32"))
                        fail("party.handler",action.owner,action.handler,"Expected an i32 action");
                }
            }
        }
    } catch (const ModError&) {
        throw;
    } catch (const std::exception& e) {
        fail("party.invalid","","party",e.what());
    }
    return party;
}
} // namespace pal4::mods
