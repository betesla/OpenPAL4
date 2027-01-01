#include "mods.h"
#include "core/mods/capabilities.h"
#include "paths.h"
#include "resolver_hooks.h"
#include <algorithm>

namespace pal4::mods {
namespace {
using ordering::Graph;
using ordering::Names;
using resolution::choose;
constexpr auto host_api = "1.0.0";

const Json& section(const Json& obj, const std::string& name) {
    static const auto empty = Json::object();
    const auto it = obj.find(name);
    return it == obj.end() ? empty : *it;
}

Names strings(const Json& profile, const std::string& field) {
    if (!profile.contains(field) || !profile.at(field).is_array())
        fail("profile.invalid", "", field, "Expected a list");
    Names names;
    for (const auto& item : profile.at(field)) {
        if (!item.is_string() || item == "" || !names.insert(item.get<std::string>()).second)
            fail("profile.invalid", "", field, "Expected distinct nonempty strings");
    }
    return names;
}

void settings(const std::string& id, const Json& schema, const Json& values, Json& target) {
    if (!values.is_object()) fail("settings.invalid", id, "settings", "Expected an object");
    for (const auto& [key, _] : values.items())
        if (!schema.contains(key)) fail("settings.invalid", id, "settings." + key, "Unknown setting");
    for (const auto& [key, spec] : schema.items()) {
        const auto& value = values.contains(key) ? values.at(key) : spec.at("default");
        const auto& type = spec.at("type");
        const bool i32 = value.is_number_unsigned()
            ? value.get<std::uint64_t>() <= INT32_MAX
            : value.is_number_integer() && value.get<std::int64_t>() >= INT32_MIN &&
              value.get<std::int64_t>() <= INT32_MAX;
        const bool valid = (type == "int" && i32 &&
                            (!spec.contains("min") || value >= spec.at("min")) &&
                            (!spec.contains("max") || value <= spec.at("max"))) ||
                           (type == "bool" && value.is_boolean()) ||
                           (type == "string" && value.is_string());
        if (!valid) fail("settings.invalid", id, "settings." + key, "Wrong setting type or range");
        if (spec.contains("choices")) {
            const auto& choices = spec.at("choices");
            if (std::find(choices.begin(), choices.end(), value) == choices.end())
                fail("settings.invalid", id, "settings." + key, "Choose one of " + choices.dump());
        }
        target[id][key] = value;
    }
}

// Expand a missing dependency through its consumers. Start at a root if
// possible; cycles are diagnosed by the subsequent ordering pass.
std::vector<std::string> missing_chain(const Graph& consumers, const std::string& id,
                                       const std::string& missing) {
    std::vector<std::string> chain{missing, id};
    Names seen{id};
    while (consumers.contains(chain.back())) {
        const auto& parents = consumers.at(chain.back());
        const auto next = std::find_if(parents.begin(), parents.end(),
                                       [&](const auto& name) { return !seen.contains(name); });
        if (next == parents.end()) break;
        seen.insert(*next);
        chain.push_back(*next);
    }
    std::reverse(chain.begin(), chain.end());
    return chain;
}

struct Candidate {
    const Catalog& packages;
    const Json& profile;
    const Json& previous;
    Names active, capabilities;
    std::string base;
    Graph graph, consumers, resources;
    std::map<std::string, std::map<std::string, std::string>> implementations, demands;
    std::map<std::string, bool> multi;
    Json lock = {{"format", 1}, {"hostApi", host_api}};
    std::set<Json> edges, degraded;

    Candidate(const Catalog& packages_, const Json& profile_, const Json& previous_)
        : packages(packages_), profile(profile_), previous(previous_) {
        if (!profile.is_object() || !profile.contains("base") || !profile.at("base").is_string())
            fail("profile.invalid", "", "base", "Expected base package ID");
        base = profile.at("base").get<std::string>();
        active = strings(profile, "enabled");
        if (profile.contains("capabilities")) capabilities = strings(profile, "capabilities");
        for(const auto& flag:capabilities)
            if(flag.starts_with("vk.") && !pal4::mods::capabilities().contains(flag))
                fail("profile.invalid","","capabilities","Unknown reserved VK contract",{{"key",flag}});
        for(const auto& id:active)if(packages.contains(id))
            for(const auto* kind:{"requires","optional"})
                for(const auto& flag:section(section(packages.at(id),kind),"capabilities"))
                    if(flag.is_string() && pal4::mods::capabilities().contains(flag.get<std::string>()))
                        capabilities.insert(flag.get<std::string>());
        if (base.empty() || !active.insert(base).second)
            fail("base.invalid", base, "base", "Select exactly one base outside enabled");
        for (const auto* field : {"providers", "replacements", "resources", "resourceFamilies", "settings", "hookOrder"}) {
            if (!section(profile, field).is_object())
                fail("profile.invalid", "", field, "Expected a map");
        }
        for (const auto& [id, _] : section(profile,"settings").items())
            if (!active.contains(id)) fail("settings.invalid",id,"settings","Package is not enabled");
        for (const auto* field : {"packages", "providers", "resources", "replacements",
                                  "hooks", "hookFingerprints", "settings"})
            lock[field] = Json::object();
        lock["base"] = base;
        lock["capabilities"] = capabilities;
    }

    void collect() {
        // Signed work declarations are indivisible. Absence remains legacy behavior.
        std::map<std::string, Json> work_declarations;
        for (const auto& id : active) {
            if (!packages.contains(id)) continue;
            const auto& mod = packages.at(id);
            if (!mod.contains("work")) continue;
            const auto& work=mod.at("work");
            const auto work_id=work.at("id").get<std::string>();
            const auto signer=mod.value("workSigner", std::string{});
            if (signer.empty()) fail("work.signer", id, "work", "Work has no verified signer");
            if (work_declarations.contains(work_id) && work_declarations.at(work_id)!=work)
                fail("work.declaration", id, "work", "Conflicting declarations use one work ID");
            work_declarations[work_id]=work;
            for (const auto& member : work.at("members")) {
                const auto target=member.get<std::string>();
                if (!active.contains(target) || !packages.contains(target))
                    fail("work.incomplete", id, "work.members", "Every work member must be enabled", {{"missing",target}});
                const auto& other=packages.at(target);
                if (!other.contains("work") || other.at("work")!=work || other.at("version")!=mod.at("version") ||
                    other.value("workSigner",std::string{})!=signer)
                    fail("work.declaration", target, "work", "Work declaration, version or verified signer differs");
            }
        }
        for (const auto& id : active) {
            if (!packages.contains(id))
                fail("package.missing", id, "enabled", "Selected package is not installed", {{"chain", {id}}});
            const auto& mod = packages.at(id);
            if ((mod.at("role") == "base") != (id == base))
                fail("base.invalid", id, "role", "Selected role does not match profile");
            if (!matches(host_api, mod.value("hostApi", "*")))
                fail("host.version", id, "hostApi", "Unsupported host API", {{"actual", host_api}});
            graph.try_emplace(id);
            lock["packages"][id] = {{"version", mod.at("version")}, {"digest", mod.at("digest")}};
            settings(id, section(mod, "settings"), section(section(profile, "settings"), id), lock["settings"]);
            const auto& required = section(mod, "requires");
            for (const auto& [dep, _] : section(required, "packages").items()) consumers[dep].insert(id);
            for (const auto& [api, range] : section(required, "interfaces").items())
                demands[api][id] = range.get<std::string>();
            for (const auto& [key, _] : section(mod, "resources").items()) resources[key].insert(id);
            for (const auto& [api, offer] : section(mod, "provides").items()) {
                const bool mode = offer.value("multi", false);
                if (multi.contains(api) && multi.at(api) != mode)
                    fail("provider.mode", id, "provides." + api, "Inconsistent multi-provider declaration");
                multi[api] = mode;
                implementations[api][id] = offer.at("version").get<std::string>();
            }
        }
    }

    void link(const std::string& id, const std::string& dep, const std::string& kind,
              const std::string& key, bool soft) {
        // Consuming one's own interface does not introduce a package prerequisite.
        if (kind == "interfaces" && dep == id) return;
        if (soft && ordering::would_cycle(graph, id, dep)) {
            degrade(id, kind, key, "cycle");
            return;
        }
        graph[id].insert(dep);
        edges.insert(Json{{"from", id}, {"to", dep}, {"kind", kind}, {"key", key}, {"optional", soft}});
    }

    void degrade(const std::string& id, const std::string& kind, const std::string& key,
                 const std::string& reason) {
        degraded.insert(Json{{"package", id}, {"kind", kind}, {"key", key}, {"reason", reason}});
    }

    void dependencies(bool soft) {
        for (const auto& id : active) {
            const auto& mod = packages.at(id);
            const auto& req = section(mod, soft ? "optional" : "requires");
            for (const auto& [dep, range] : section(req, "packages").items()) {
                if (!active.contains(dep) || !matches(packages.at(dep).at("version").get<std::string>(),
                                                      range.get<std::string>())) {
                    const bool absent = !active.contains(dep);
                    if (!soft)
                        fail(absent ? "dependency.missing" : "dependency.version", id, "requires.packages." + dep,
                             absent ? "Package is not enabled" : "Incompatible package version",
                             {{"chain", missing_chain(consumers, id, dep)}, {"range", range},
                              {"actual", absent ? Json(nullptr) : packages.at(dep).at("version")}});
                    degrade(id, "packages", dep, absent ? "missing" : "version");
                } else link(id, dep, "packages", dep, soft);
            }
            for (const auto& cap : section(req, "capabilities")) {
                const auto key = cap.get<std::string>();
                if (capabilities.contains(key)) continue;
                if (!soft) fail("capability.missing", id, "requires.capabilities", "Required capability unavailable",
                                {{"capability", key}});
                degrade(id, "capabilities", key, "missing");
            }
            if (!soft) {
                Names conflicts;
                for (const auto& item : section(mod, "conflicts")) conflicts.insert(item.get<std::string>());
                for (const auto& other : conflicts)
                    if (active.contains(other))
                        fail("package.conflict", id, "conflicts", "Conflicting packages", {{"other", other}});
            }
        }
    }

    void providers() {
        for (const auto& [api, users] : demands) {
            if (!implementations.contains(api))
                fail("provider.missing", users.begin()->first, "requires.interfaces." + api,
                     "No enabled provider", {{"chain", missing_chain(consumers, users.begin()->first, api)},
                                             {"requirements", users}});
        }
        for (const auto& [api, offers] : implementations) {
            Names selected;
            const auto& users = demands[api];
            for (const auto& [id, version] : offers) {
                if (multi.at(api) || std::all_of(users.begin(), users.end(), [&](const auto& user) {
                        return matches(version, user.second);
                    })) selected.insert(id);
            }
            if (selected.empty())
                fail("provider.missing", users.begin()->first, "requires.interfaces." + api,
                     "No common compatible provider", {{"offers", offers}, {"requirements", users}});
            if (!multi.at(api)) {
                const auto winner = choose("providers", api, selected, profile, previous, "provider.choice");
                selected = Names{winner};
            } else if (section(profile, "providers").contains(api)) {
                fail("provider.choice", "", "providers." + api, "Multi-provider interface registers all implementations");
            }
            lock["providers"][api] = selected;
            for (const auto& id : selected) lock["interfaceVersions"][api][id] = offers.at(id);
        }
    }

    void interfaces(bool soft) {
        for (const auto& id : active) {
            const auto& req = section(packages.at(id), soft ? "optional" : "requires");
            for (const auto& [api, range] : section(req, "interfaces").items()) {
                bool found = false;
                for (const auto& provider : section(lock.at("providers"), api)) {
                    const auto dep = provider.get<std::string>();
                    if (!matches(implementations.at(api).at(dep), range.get<std::string>())) continue;
                    found = true;
                    link(id, dep, "interfaces", api, soft);
                }
                if (found) continue;
                if (!soft) fail("provider.missing", id, "requires.interfaces." + api,
                                "No compatible provider", {{"range", range}, {"offers", implementations.at(api)}});
                degrade(id, "interfaces", api, implementations.contains(api) ? "version" : "missing");
            }
        }
    }

    Json finish() {
        collect();
        dependencies(false);
        providers();
        interfaces(false);
        dependencies(true);
        interfaces(true);
        lock["order"] = ordering::sort(graph, "dependency.cycle", "requires", base);
        lock["edges"] = edges;
        lock["degraded"] = degraded;
        // Explicit whole-family selections prevent mixed skeletons and large per-file profiles.
        std::map<std::string, std::string> families;
        for (const auto& [prefix, requested] : section(profile, "resourceFamilies").items()) {
            if (prefix.empty() || prefix.back() != '/' || !requested.is_string() ||
                !active.contains(requested.get<std::string>()))
                fail("resource.family", "", "resourceFamilies." + prefix, "Invalid family or inactive owner");
            const auto stem = prefix.substr(0, prefix.size() - 1);
            if (!portable_path(stem) || fold(stem) != stem)
                fail("resource.family", "", "resourceFamilies." + prefix, "Invalid portable family path");
            for (const auto& [existing, _] : families)
                if (prefix.starts_with(existing) || existing.starts_with(prefix))
                    fail("resource.family", "", "resourceFamilies." + prefix, "Overlapping families");
            families.emplace(prefix, requested.get<std::string>());
        }
        std::set<std::string> used_families;
        for (const auto& [key, owners] : resources) {
            bool selected_family = false;
            for (const auto& [prefix, owner] : families) {
                if (!key.starts_with(prefix)) continue;
                used_families.insert(prefix);
                if (!owners.contains(owner))
                    fail("resource.family", owner, key, "Family owner does not supply every family member");
                if (section(profile, "resources").contains(key) && section(profile, "resources").at(key) != owner)
                    fail("resource.family", owner, key, "Per-resource choice conflicts with family");
                lock["resources"][key] = owner;
                selected_family = true;
                break;
            }
            if (selected_family) continue;
            const bool simple = owners.size() == 2 && owners.contains(base);
            const auto automatic = simple ? (*owners.begin() == base ? *owners.rbegin() : *owners.begin()) : "";
            // A previous base-only mapping must not shadow a newly enabled single overlay.
            lock["resources"][key] = choose("resources", key, owners, profile, simple ? Json() : previous,
                                            "resource.choice", automatic);
        }
        for (const auto& [prefix, owner] : families)
            if (!used_families.contains(prefix))
                fail("resource.family", owner, "resourceFamilies." + prefix, "Family has no active resources");
        // A rig may be split only across one verified, indivisible work.
        // Unrelated authors or incomplete works cannot compose a character.
        constexpr std::string_view actors = "actors/palactor/";
        std::map<std::string,std::string> rigs;
        for (const auto& [key, selected] : lock.at("resources").items()) {
            if (!key.starts_with(actors)) continue;
            const auto slash = key.find('/',actors.size());
            const auto folder = key.substr(0,slash);
            const auto owner = selected.get<std::string>();
            if (slash == key.npos || key.find('/',slash+1)!=key.npos ||
                !(key.ends_with(".dff") || key.ends_with(".anm") ||
                  key.ends_with(".png") || key.ends_with(".dds")))
                fail("actor.path",owner,key,"Expected a PALActor model and member");
            const auto [rig, inserted] = rigs.try_emplace(folder,owner);
            if (!inserted && rig->second!=owner) {
                const auto& first=packages.at(rig->second);
                const auto& second=packages.at(owner);
                if (!first.contains("work") || !second.contains("work") ||
                    first.at("work")!=second.at("work") ||
                    first.value("workSigner",std::string{}).empty() ||
                    first.value("workSigner",std::string{})!=second.value("workSigner",std::string{}) ||
                    first.at("version")!=second.at("version") ||
                    std::find(first.at("work").at("families").begin(),
                              first.at("work").at("families").end(),folder+"/") ==
                              first.at("work").at("families").end())
                    fail("actor.mixed",owner,key,"Select one package or one declared signed work for this actor directory");
            }
        }
        for (const auto& [folder,first_owner] : rigs) {
            const auto stem=folder+"/"+folder.substr(actors.size());
            if (!lock.at("resources").contains(stem+".dff"))
                fail("actor.incomplete",first_owner,stem+".dff","Body is required");
            const auto owner=lock.at("resources").at(stem+".dff").get<std::string>();
            if (!lock.at("resources").contains(stem+"_shadow.dff")) {
                const auto actor=folder.substr(actors.size());
                const auto& declaration=section(packages.at(owner),"originalActorShadow");
                if (!declaration.contains(actor))
                    fail("actor.incomplete",owner,stem+"_shadow.dff","Missing signed original shadow identity");
                const auto& contract=declaration.at(actor);
                if(!contract.is_object() || contract.size()!=2 || !contract.contains("body") || !contract.contains("shadow") ||
                   !contract.at("body").is_string() || !contract.at("shadow").is_string())
                    fail("actor.original",owner,actor,"Expected original body and shadow digests");
                for(const auto* field:{"body","shadow"}){
                    const auto hash=contract.at(field).get<std::string>();
                    if(hash.size()!=64 || hash.find_first_not_of("0123456789abcdef")!=hash.npos)
                        fail("actor.original",owner,actor,"Invalid original actor digest");
                }
                lock["actorOriginalShadow"][actor]={{"owner",owner},{"body",contract.at("body")},{"shadow",contract.at("shadow")}};
            }
        }
        resolution::hooks(packages, active, profile, previous, lock);
        for (const auto& [field, code] : {std::pair{"providers", "provider.choice"},
                                         std::pair{"resources", "resource.choice"},
                                         std::pair{"replacements", "replacement.choice"}}) {
            for (const auto& [key, _] : section(profile, field).items())
                if (!lock.at(field).contains(key))
                    fail(code, "", std::string(field) + "." + key, "Choice has no active target");
        }
        Json writers=Json::object();
        for(const auto& id:active){
            const auto& mod=packages.at(id);
            bool writer=false,router=false;
            for(const auto& cap:section(section(mod,"requires"),"capabilities")){
                if(cap=="vk.save.branch@1")writer=true;
                if(cap=="vk.save.routing@1")router=true;
            }
            // Providers and wrappers can change durable character state.
            // The base world already owns its policy; extensions need a branch.
            if (!writer && id != base) {
                for (const char* api : {"pal4.rules.settlement", "pal4.rules.growth", "pal4.rules.stunt", "pal4.rules.magic", "pal4.rules.study", "pal4.rules.award", "pal4.rules.death"}) {
                    const auto prefix = std::string("@service/") + api + "::";
                    bool affects = section(mod,"provides").contains(api);
                    for (const auto& hook : section(mod,"hooks"))
                        if (hook.at("target").get_ref<const std::string&>().starts_with(prefix))
                            affects = true;
                    if (affects)
                        fail("branch.required",id,"requires.capabilities",
                             std::string(api) + " extensions require vk.save.branch@1");
                }
            }
            if(mod.contains("saveRouting")!=router)
                fail("branch.policy",id,"saveRouting","Routing directive and required capability must match");
            if(!writer && !router)continue;
            const auto author=mod.value("branchSigner",std::string{});
            if(author.size()!=64)fail("branch.trust",id,"requires","Missing verified branch author");
            if(router){
                const auto& policy=mod.at("saveRouting");
                if(writer || id==base || !policy.is_object() || policy.size()!=2 ||
                   !policy.contains("schema") || !policy.at("schema").is_number_integer() ||
                   policy.at("schema")!=1 || !policy.contains("seed") || policy.at("seed")!="empty")
                    fail("branch.policy",id,"saveRouting","Expected a separate routing extension with schema 1, empty seed");
                if(lock.contains("saveRouter"))
                    fail("branch.conflict",id,"saveRouting","Select one startup routing policy");
                // A router never owns a slot. Cosmetic mods and installing a
                // policy do not change the identity of an existing campaign.
                lock["saveRouter"]=id;
            }
            if(writer)writers[id]=author;
        }
        if(!writers.empty())lock["saveBranch"]=sha256(Json::array({base,writers}).dump());
        return std::move(lock);
    }
};

} // namespace

Json resolve(const Catalog& packages, const Json& profile, const Json& previous) {
    return Candidate(packages, profile, previous).finish();
}

} // namespace pal4::mods
