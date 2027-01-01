#include "mods.h"
#include "works.h"

namespace {
using namespace pal4::mods;

void check(bool condition, const char* label) {
    if (!condition) throw std::runtime_error(std::string("resolver: ") + label);
}

Json rejects(const Catalog& packages, const Json& profile, const std::string& code,
             const Json& previous = Json::object()) {
    try {
        (void)resolve(packages, profile, previous);
    } catch (const ModError& e) {
        if (e.diagnostic.at("code") == code) return e.diagnostic;
        throw std::runtime_error("expected " + code + ", got " + e.diagnostic.dump());
    }
    throw std::runtime_error("accepted invalid candidate: " + code);
}

constexpr auto target = "demo.a/physical::damage(i32)->i32";
const std::string signature(64, '1');

Catalog example() {
    Catalog packages;
    for (const auto* name : {"world", "demo.a", "demo.b", "demo.c", "demo.d", "demo.e"}) {
        packages[name] = {{"id", name}, {"version", "1.0.0"}, {"hostApi", "^1.0.0"},
                          {"digest", std::string(64, 'a')}, {"role", "extension"}};
    }
    packages.at("world")["role"] = "base";
    for (const auto* id : {"demo.a", "demo.b"})
        packages.at(id)["provides"]["combat.rules"] = {{"version", "1.1.0"}, {"multi", false}};
    packages.at("demo.a")["functions"] = Json::array({{{"key", target}, {"fingerprint", signature}}});
    packages.at("demo.c")["requires"]["interfaces"]["combat.rules"] = "^1.0.0";
    packages.at("demo.d")["requires"]["packages"]["demo.a"] = "1.0.0";
    packages.at("demo.d")["hooks"] = Json::array({{{"phase", "after"}, {"handler", "bonus"},
        {"target", target}, {"fingerprint", signature}, {"before", {"demo.uninstalled/hook"}}}});
    return packages;
}

Json profile(std::initializer_list<std::string> ids) {
    return {{"base", "world"}, {"enabled", Json::array_t(ids.begin(), ids.end())}};
}

void outfit_groups() {
    auto catalog=example();
    auto plan=profile({"demo.a","demo.e"});
    auto& body=catalog["demo.a"]["resources"];
    const std::string prefix="actors/palactor/106/";
    body[prefix+"106.dff"]="content/body.p4z";
    rejects(catalog,plan,"actor.incomplete");
    catalog["demo.a"]["originalActorShadow"]["106"]={{"body",std::string(64,'b')},{"shadow",std::string(64,'a')}};
    auto inherited=resolve(catalog,plan);
    check(inherited.at("actorOriginalShadow").at("106").at("owner")=="demo.a","original shadow owner");
    check(inherited.at("actorOriginalShadow").at("106").at("shadow")==std::string(64,'a'),"original shadow identity");
    catalog["demo.e"]["resources"][prefix+"106_shadow.dff"]="content/rival";
    rejects(catalog,plan,"actor.mixed");
    catalog["demo.e"].erase("resources");
    catalog["demo.a"]["originalActorShadow"]["106"]="invalid";
    rejects(catalog,plan,"actor.original");
    catalog["demo.a"].erase("originalActorShadow");
    body[prefix+"106_shadow.dff"]="content/shadow.p4z";
    body[prefix+"c01.anm"]="content/idle.p4z";
    check(resolve(catalog,plan).at("resources").at(prefix+"c01.anm")=="demo.a","complete actor");
    auto& other=catalog["demo.e"]["resources"];
    other[prefix+"z01.anm"]="content/fight.p4z";
    rejects(catalog,plan,"actor.mixed");
    other.clear();
    body[prefix+"folder/clip.anm"]="content/nested.p4z";
    rejects(catalog,plan,"actor.path");
}

void work_and_family() {
    auto catalog=example();
    const std::string prefix="actors/palactor/106/";
    for (const auto* id : {"demo.a", "demo.b"}) {
        auto& r=catalog[id]["resources"];
        r[prefix+"106.dff"]="content/a";
        r[prefix+"106_shadow.dff"]="content/b";
        r[prefix+"c01.anm"]="content/c";
    }
    auto p=profile({"demo.a","demo.b"});
    // Avoid the unrelated interface ambiguity in example().
    catalog["demo.a"].erase("provides");catalog["demo.b"].erase("provides");
    rejects(catalog,p,"resource.choice");
    p["resourceFamilies"][prefix]="demo.a";
    check(resolve(catalog,p)["resources"][prefix+"c01.anm"]=="demo.a","family choice");
    p["resources"][prefix+"c01.anm"]="demo.b";
    rejects(catalog,p,"resource.family");p.erase("resources");
    catalog["demo.a"]["resources"].erase(prefix+"c01.anm");
    rejects(catalog,p,"resource.family");
    catalog["demo.a"]["resources"][prefix+"c01.anm"]="content/c";
    p["resourceFamilies"]["actors/palactor/"]="demo.a";
    rejects(catalog,p,"resource.family");p["resourceFamilies"].erase("actors/palactor/");
    Json declaration={{"id","demo.work"},{"name","Work"},{"members",{"demo.a","demo.b"}},{"families",{prefix}}};
    for (const auto* id : {"demo.a","demo.b"}) {catalog[id]["work"]=declaration;catalog[id]["workSigner"]="key";}
    check(resolve(catalog,p)["resources"][prefix+"c01.anm"]=="demo.a","work whole group");
    auto partial=profile({"demo.a"});rejects(catalog,partial,"work.incomplete");
    catalog["demo.b"]["workSigner"]="other";rejects(catalog,p,"work.declaration");
    catalog["demo.b"]["workSigner"]="key";
    check(describe_work(declaration,catalog)["packages"].size()==2,"derived work identity");
    // A family can compose distinct files only as a complete same-signer work.
    p.erase("resourceFamilies");
    catalog["demo.b"]["resources"].erase(prefix+"106.dff");
    catalog["demo.b"]["resources"].erase(prefix+"106_shadow.dff");
    catalog["demo.a"]["resources"].erase(prefix+"c01.anm");
    auto combined=resolve(catalog,p);
    check(combined["resources"][prefix+"106.dff"]=="demo.a","work body owner");
    check(combined["resources"][prefix+"c01.anm"]=="demo.b","work animation owner");
    auto otherFamily=declaration;otherFamily["families"]=Json::array({"actors/palactor/107/"});
    catalog["demo.a"]["work"]=otherFamily;catalog["demo.b"]["work"]=otherFamily;
    rejects(catalog,p,"actor.mixed");
    catalog["demo.a"]["work"]=declaration;catalog["demo.b"]["work"]=declaration;
    catalog["demo.b"]["workSigner"]="other";rejects(catalog,p,"work.declaration");
}

void versions() {
    for (const auto* malformed : {"", " ", "1", "1.0", "01.1.1", "1.2.3.4", "1.0.0-x",
                                  "1.2.3 || 2.0.0", "==1.1.1", ">=4294967296.0.0", "1.0.0 ?"})
        check(!valid_range(malformed), "malformed range");
    check(matches("1.0.0", "*") && matches("1.0.0", "1.0.0") && !matches("1.0", "*"), "exact");
    check(matches("1.9.0", "^1.2.0") && !matches("2.0.0", "^1.2.0"), "caret");
    check(matches("0.2.9", "^0.2.3") && !matches("0.3.0", "^0.2.3") &&
          !matches("0.0.4", "^0.0.3"), "zero major caret");
    check(matches("1.1.9", "~1.1.0") && !matches("1.2.0", "~1.1.0"), "tilde");
    check(valid_range(">=1.0.0 <2.0.0") && matches("1.0.0", " >=1.0.0  <2.0.0 ") &&
          !matches("1.5.0", ">=1.0.0 <1.5.0"), "combined constraints");
}

void switching() {
    auto packages = example();
    auto a = profile({"demo.d", "demo.a", "demo.c"});
    const auto before = resolve(packages, a);
    check(before.at("order") == Json::array({"world", "demo.a", "demo.c", "demo.d"}), "topological order");
    check(before.at("hookFingerprints").at(target) == signature, "target fingerprint");
    auto b = profile({"demo.b", "demo.c", "demo.d"});
    const auto error = rejects(packages, b, "dependency.missing", before);
    check(error.at("details").at("chain") == Json::array({"demo.d", "demo.a"}), "private dependency");
    b["enabled"] = {"demo.c", "demo.b"};
    const auto after = resolve(packages, b, before);
    check(after.at("providers").at("combat.rules") == Json::array({"demo.b"}) &&
          after.at("packages").contains("demo.c") && after.at("hooks").empty(), "interface survives switch");
    auto both = profile({"demo.a", "demo.b", "demo.c"});
    const auto issue = rejects(packages, both, "provider.choice");
    both["enabled"] = {"demo.c", "demo.b", "demo.a"};
    check(rejects(packages, both, "provider.choice") == issue, "stable conflict");
    const auto pinned = resolve(packages, both, before);
    check(pinned.at("providers") == before.at("providers"), "previous provider");
    both["providers"]["combat.rules"] = "demo.b";
    check(resolve(packages, both, before).at("providers") == after.at("providers"), "player choice");
    auto private_hook = both;
    private_hook["enabled"].push_back("demo.d");
    check(!resolve(packages, private_hook).at("hooks").empty(), "ordinary hook survives unrelated choice");
    packages.at("demo.d")["requires"]["interfaces"]["combat.rules"] = "^1.0.0";
    rejects(packages, private_hook, "hook.provider", before);
    private_hook["providers"]["combat.rules"] = "demo.a";
    check(resolve(packages, private_hook, after).at("providers") == before.at("providers"), "private hook bound");
    auto bad = both;
    bad["providers"]["combat.rules"] = 1;
    rejects(packages, bad, "provider.choice", before);
    bad["providers"]["combat.rules"] = "demo.absent";
    rejects(packages, bad, "provider.choice", before);
    bad["providers"] = {{"other", "demo.a"}};
    rejects(packages, bad, "provider.choice", before);
    packages.at("demo.b")["provides"]["combat.rules"]["version"] = "2.0.0";
    rejects(packages, both, "provider.choice");
    rejects(packages, b, "provider.missing");
    both.erase("providers");
    check(resolve(packages, both, after).at("providers") == before.at("providers"), "discard stale lock");
    packages.at("demo.b")["provides"]["combat.rules"]["multi"] = true;
    rejects(packages, both, "provider.mode");
    packages.at("demo.a")["provides"]["combat.rules"]["multi"] = true;
    const auto many = resolve(packages, both);
    check(many.at("providers").at("combat.rules") == Json::array({"demo.a", "demo.b"}) &&
          many.at("edges").size() == 1, "multi registers all, consumer binds compatible versions");
}

void prerequisites() {
    auto packages = example();
    auto p = profile({"demo.d", "demo.e"});
    packages.at("demo.e")["requires"]["packages"]["demo.d"] = "*";
    auto error = rejects(packages, p, "dependency.missing");
    check(error.at("details").at("chain") == Json::array({"demo.e", "demo.d", "demo.a"}), "missing chain");
    p["enabled"].push_back("demo.a");
    auto& a = packages.at("demo.a");
    a["version"] = "1.1.0";
    rejects(packages, p, "dependency.version");
    a["version"] = "1.0.0";
    a["requires"]["packages"]["demo.e"] = "*";
    error = rejects(packages, p, "dependency.cycle");
    const auto& cycle = error.at("details").at("cycle");
    check(cycle.size() == 4 && cycle.front() == cycle.back(), "closed hard cycle");
    a.erase("requires");
    a["optional"] = {{"packages", {{"demo.e", "*"}, {"absent", "*"}}},
                     {"capabilities", {"effects.flash"}}, {"interfaces", {{"hud", "*"}}}};
    check(resolve(packages, p).at("degraded").size() == 4, "optional cycle and unavailable features");
    a["requires"]["capabilities"] = {"combat"};
    rejects(packages, p, "capability.missing");
    p["capabilities"] = {"combat", "effects.flash"};
    check(resolve(packages, p).at("degraded").size() == 3, "granted capabilities");
    a["conflicts"] = {"demo.d"};
    rejects(packages, p, "package.conflict");
    a.erase("conflicts");
    a["hostApi"] = "^2.0.0";
    rejects(packages, p, "host.version");
}

void hooks_and_assets() {
    auto packages = example();
    auto p = profile({"demo.a", "demo.e", "demo.d"});
    packages.at("demo.e") = packages.at("demo.d");
    packages.at("demo.e")["id"] = "demo.e";
    auto& e = packages.at("demo.e")["hooks"].at(0);
    auto& d = packages.at("demo.d")["hooks"].at(0);
    e["before"] = {"demo.d/bonus"};
    const auto lock = resolve(packages, p);
    check(lock.at("hooks").at(target).at("after") == Json::array({"demo.e/bonus", "demo.d/bonus"}),
          "strong ordering beats ID");
    p["enabled"] = {"demo.d", "demo.e", "demo.a"};
    check(resolve(packages, p).dump() == lock.dump(), "identical lock after permutation");
    d["before"] = {"demo.e/bonus"};
    rejects(packages, p, "hook.cycle");
    d.erase("before");
    e["target"] = "demo.a/wrong::damage(i32)->i32";
    rejects(packages, p, "hook.target");
    e["target"] = target;
    e["fingerprint"] = std::string(64, '2');
    rejects(packages, p, "hook.fingerprint");
    e["fingerprint"] = signature;
    e["phase"] = d["phase"] = "replace";
    rejects(packages, p, "replacement.choice");
    p["replacements"][target] = "demo.d/bonus";
    check(resolve(packages, p).at("hooks").at(target).at("replace") == Json::array({"demo.d/bonus"}),
          "single replacement");
    for (const auto* id : {"world", "demo.d"}) packages.at(id)["resources"]["hud/icon"] = "content/icon";
    check(resolve(packages, p).at("resources").at("hud/icon") == "demo.d", "single overlay");
    packages.at("demo.e")["resources"]["hud/icon"] = "content/icon";
    rejects(packages, p, "resource.choice");
    p["resources"]["hud/icon"] = "demo.e";
    const auto selected = resolve(packages, p);
    check(selected.at("resources").at("hud/icon") == "demo.e", "resource selection");
    p.erase("resources");
    p.erase("replacements");
    check(resolve(packages, p, selected) == selected, "reuse prior local choices");
}

void configuration() {
    auto packages = example();
    auto p = profile({});
    packages.at("world")["settings"] = {
        {"bonus", {{"type", "int"}, {"min", 0}, {"max", 10}, {"default", 2}}},
        {"label", {{"type", "string"}, {"default", "default"}}},
        {"show", {{"type", "bool"}, {"default", true}}}};
    p["settings"]["world"]["bonus"] = 10;
    const auto lock = resolve(packages, p);
    check(lock.at("settings").at("world") == Json{{"bonus", 10}, {"label", "default"}, {"show", true}},
          "effective settings");
    p["settings"]["world"]["bonus"] = -1;
    rejects(packages, p, "settings.invalid");
    p["settings"]["world"]["bonus"] = false;
    rejects(packages, p, "settings.invalid");
    p["settings"]["world"]["bonus"] = UINT64_MAX;
    rejects(packages, p, "settings.invalid");
    p["enabled"] = {"world"};
    rejects(packages, p, "base.invalid");
    p["enabled"] = 3;
    rejects(packages, p, "profile.invalid");
}
} // namespace

void test_resolver() {
    outfit_groups();
    work_and_family();
    versions();
    switching();
    prerequisites();
    hooks_and_assets();
    configuration();
}
