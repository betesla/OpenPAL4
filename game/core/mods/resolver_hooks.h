#pragma once

#include "resolver_order.h"
#include "core/mods/runtime_schema.h"

namespace pal4::mods::resolution {

using ordering::Graph;
using ordering::Names;

// Profile choices are requests, not hints. The prior lock is only a hint;
// never revive an unavailable implementation from it.
inline std::string choose(const std::string& category, const std::string& key,
                          const Names& candidates, const Json& profile, const Json& previous,
                          const std::string& code, const std::string& fallback = {}) {
    const auto read = [&](const Json& input) -> const Json* {
        const auto choices = input.find(category);
        if (choices == input.end() || !choices->contains(key)) return nullptr;
        return &choices->at(key);
    };
    const auto* request = read(profile);
    const auto* prior = read(previous);
    if (category == "providers" && prior)
        prior = prior->is_array() && prior->size() == 1 ? &prior->at(0) : nullptr;
    const auto* chosen = request ? request : prior;
    if (chosen && chosen->is_string() && candidates.contains(chosen->get_ref<const std::string&>()))
        return chosen->get<std::string>();
    if (!request && !fallback.empty()) return fallback;
    if (!request && candidates.size() == 1) return *candidates.begin();
    fail(code, "", category + "." + key,
         request ? "Choice unavailable" : "Player choice required",
         {{"candidates", candidates}, {"requested", request ? *request : Json(nullptr)}});
}

inline void hooks(const Catalog& packages, const Names& active, const Json& profile,
                  const Json& previous, Json& lock) {
    using Handlers = std::map<std::string, const Json*>;
    std::map<std::string, std::map<std::string, Handlers>> groups;
    std::map<std::string, std::string> fingerprints;
    for (const auto& [key,site] : engine_functions().items())
        fingerprints.emplace(key,site.at("fingerprint").get<std::string>());
    for (const auto& id : active) {
        const auto& mod = packages.at(id);
        if (!mod.contains("functions")) continue;
        for (const auto& fn : mod.at("functions"))
            fingerprints.emplace(fn.at("key").get<std::string>(), fn.at("fingerprint").get<std::string>());
    }
    for (const auto& id : active) {
        const auto& mod = packages.at(id);
        if (!mod.contains("hooks")) continue;
        for (const auto& hook : mod.at("hooks")) {
            const auto target = hook.at("target").get<std::string>();
            const auto phase = hook.at("phase").get<std::string>();
            const auto owner = target.substr(0, target.find('/'));
            const auto name = id + "/" + hook.at("handler").get<std::string>();
            const bool service = owner=="@service";
            if (service) {
                // Public contracts follow the resolver's selected provider,
                // not the package currently implementing it.
                const auto sep = target.find("::");
                if (!target.starts_with("@service/")) fail("service.target",id,target,"Expected @service/<api>::<method>");
                const auto api = target.substr(9,sep-9);
                const bool structured=target.ends_with("(json)->json");
                const std::string suffix = structured?"(json)->json":"(i32)->i32";
                if (sep==target.npos || sep<10 || !target.ends_with(suffix) ||
                    target.size()<=sep+2+suffix.size() || !mod.contains("requires") ||
                    !mod.at("requires").contains("interfaces") ||
                    !mod.at("requires").at("interfaces").contains(api) ||
                    !lock.at("providers").contains(api))
                    fail("service.target",id,target,"Hook must require the selected interface");
                const auto method = target.substr(sep+2,target.size()-sep-2-suffix.size());
                const auto& range=mod.at("requires").at("interfaces").at(api);
                for (const auto& selected : lock.at("providers").at(api)) {
                    const auto& offer = packages.at(selected.get<std::string>()).at("provides").at(api);
                    const bool exported=structured ?
                        offer.contains("structured") && offer.at("structured").contains(method) :
                        offer.contains("methods") &&
                        std::find(offer.at("methods").begin(),offer.at("methods").end(),method)!=offer.at("methods").end();
                    if (!matches(offer.at("version").get<std::string>(),range.get<std::string>()) || !exported)
                        fail("service.target",id,target,"Selected provider lacks this compatible method");
                    const auto hash=structured?wire::fingerprint(target,offer.at("structured").at(method)):
                                               sha256("pal4.service.v1:"+target);
                    if(!fingerprints.try_emplace(target,hash).second && fingerprints.at(target)!=hash)
                        fail("service.schema",id,target,"Selected providers disagree on public method types");
                }
            }
            bool legacy_observer=false;
            if (owner=="@engine" && !engine_functions().contains(target)) {
                const auto site=native_site(target);
                if(site.is_null())
                    fail("hook.target",id,"hooks.target","Native site unavailable in this engine",{{"target",target}});
                if(site.at("channel")=="replace" && phase!="replace")
                    fail("hook.phase",id,"hooks.phase","Native replacement requires phase replace",{{"target",target}});
                if(site.at("channel")=="frame" &&
                   ((site.at("mode")==4 && phase!="before" && phase!="after") ||
                    (site.at("mode")==5 && phase!="before" && phase!="around" && phase!="after")))
                    fail("hook.phase",id,"hooks.phase","Borrowed result has no compatible replacement source",{{"target",target}});
                if(site.at("channel")=="frame" &&
                   ((site.at("mode")==2 && phase!="before") || (site.at("mode")==3 && phase!="after")))
                    fail("hook.phase",id,"hooks.phase","Lifetime hook cannot replace the constructor or destructor",{{"target",target}});
                fingerprints[target]=site.at("fingerprint").get<std::string>();
                if(site.contains("observerFingerprints") && hook.contains("fingerprint") &&
                   (phase=="before" || phase=="after")){
                    const auto& known=site.at("observerFingerprints");
                    legacy_observer=std::find(known.begin(),known.end(),hook.at("fingerprint"))!=known.end();
                }
            }
            if (!fingerprints.contains(target))
                fail("hook.target", id, "hooks.target", "Target signature unavailable; rebuild the hook",
                     {{"target", target}, {"handler", name}});
            const bool engine = owner == "@engine";
            if (engine && !hook.contains("fingerprint"))
                fail("hook.fingerprint",id,"hooks.fingerprint","Engine ABI fingerprint required",{{"target",target}});
            if (!engine && !service && owner != id && (!mod.contains("requires") || !mod.at("requires").contains("packages") ||
                                !mod.at("requires").at("packages").contains(owner)))
                fail("hook.target", id, "requires.packages", "Private hook requires a package dependency",
                     {{"target", target}, {"owner", owner}});
            // A private hook does not migrate with a public interface. Only
            // couple them when this consumer actually requires that interface.
            if (!engine && !service && packages.at(owner).contains("provides") && mod.contains("requires") &&
                mod.at("requires").contains("interfaces")) {
                const auto& provider = packages.at(owner);
                const auto& required = mod.at("requires").at("interfaces");
                for (const auto& [api, offer] : provider.at("provides").items()) {
                    if (!required.contains(api)) continue;
                    const auto& registered = lock.at("providers").at(api);
                    if (std::find(registered.begin(), registered.end(), owner) == registered.end() ||
                        !matches(offer.at("version").get<std::string>(), required.at(api).get<std::string>()))
                        fail("hook.provider", id, "hooks.target", "Private target is not the bound provider",
                             {{"target", target}, {"interface", api}, {"owner", owner}, {"selected", registered}});
                }
            }
            const auto& actual = fingerprints.at(target);
            if ((engine || (service && !target.ends_with("(json)->json"))) && mod.contains("functions"))
                for (const auto& fn : mod.at("functions"))
                    if (fn.at("name")==hook.at("handler") && !fn.at("key").get_ref<const std::string&>().ends_with("(i32)->i32"))
                        fail("hook.type",id,"hooks.handler","Engine handler must be (i32)->i32",{{"target",target}});
            if (!hook.contains("fingerprint") && previous.contains("hookFingerprints") &&
                previous.at("hookFingerprints").contains(target) &&
                previous.at("hookFingerprints").at(target) != actual)
                fail("hook.fingerprint", id, "hooks.fingerprint", "Previously locked implementation changed; reconfirm",
                     {{"target",target},{"actual",actual}});
            if (hook.contains("fingerprint") && hook.at("fingerprint") != actual && !legacy_observer)
                fail("hook.fingerprint", id, "hooks.fingerprint", "Implementation changed; rebuild the hook",
                     {{"target", target}, {"expected", hook.at("fingerprint")}, {"actual", actual}});
            // Retain the old lock for an unmodified observer-only profile.
            // Mixing new and old handlers always selects the current contract.
            if(!legacy_observer || !lock["hookFingerprints"].contains(target))
                lock["hookFingerprints"][target] = legacy_observer ? hook.at("fingerprint") : Json(actual);
            if (!groups[target][phase].emplace(name, &hook).second)
                fail("hook.duplicate", id, "hooks.handler", "Duplicate hook in target phase",
                     {{"target", target}, {"phase", phase}, {"handler", name}});
        }
    }
    // A manual order is a complete permutation, never an implicit disable.
    // Add it to the dependency graph so authored constraints still apply.
    const Json empty_order = Json::object();
    const auto& orders = profile.contains("hookOrder") ? profile.at("hookOrder") : empty_order;
    for (const auto& [target, phases] : orders.items()) {
        if (!groups.contains(target) || !phases.is_object() || phases.empty())
            fail("hook.order","","hookOrder","Unknown target or empty order",{{"target",target}});
        for (const auto& [phase, sequence] : phases.items()) {
            if (phase == "replace" || !groups.at(target).contains(phase) || !sequence.is_array())
                fail("hook.order","",target,"Expected an enabled composable phase",{{"phase",phase}});
            const auto& handlers = groups.at(target).at(phase);
            Names seen;
            for (const auto& item : sequence)
                if (!item.is_string() || !handlers.contains(item.get<std::string>()) ||
                    !seen.insert(item.get<std::string>()).second)
                    fail("hook.order","",target,"Unknown or duplicate handler",{{"handler",item}});
            if (seen.size() != handlers.size()) fail("hook.order","",target,"Incomplete manual order");
        }
    }
    for (const auto& [target, phases] : groups) {
        for (const auto& [phase, handlers] : phases) {
            auto& ordered = lock["hooks"][target][phase];
            if (phase == "replace") {
                Names candidates;
                for (const auto& entry : handlers) candidates.insert(entry.first);
                const auto selected = choose("replacements", target, candidates, profile, previous,
                                             "replacement.choice");
                lock["replacements"][target] = selected;
                ordered = Json::array({selected});
                continue;
            }
            Graph graph;
            for (const auto& [name, hook] : handlers) {
                graph.try_emplace(name);
                for (const auto* relation : {"before", "after"}) {
                    if (!hook->contains(relation)) continue;
                    for (const auto& item : hook->at(relation)) {
                        const auto other = item.get<std::string>();
                        if (!handlers.contains(other)) continue;
                        if (std::string_view(relation) == "before") graph[other].insert(name);
                        else graph[name].insert(other);
                    }
                }
            }
            if (orders.contains(target) && orders.at(target).contains(phase)) {
                const auto& sequence = orders.at(target).at(phase);
                for (size_t i = 1; i < sequence.size(); ++i)
                    graph[sequence.at(i).get<std::string>()].insert(sequence.at(i-1).get<std::string>());
            }
            ordered = ordering::sort(graph, "hook.cycle", "hooks." + target + "." + phase);
        }
    }
}

} // namespace pal4::mods::resolution
