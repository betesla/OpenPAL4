#include "mods.h"
#include "app/mods/physical_json.h"

#include <bit>
#include <iostream>

namespace pal4::mods {
void CheckPhysicalVectors(const std::function<CombatDamagePair(const PhysicalInput&)>& evaluate);

namespace {
const std::string ts = "pal4.base/physical::physical.magnitude(f32)->f32";
const std::string wasm = "pal4.base/f32::absolute_bits(i32)->i32";

void check(bool success, const std::string& message) {
    if (!success) throw std::runtime_error(message);
}
template<class F> Json rejected(const std::string& code, F run) {
    try { run(); }
    catch (const ModError& error) {
        check(error.diagnostic.at("code") == code,error.diagnostic.dump());
        return error.diagnostic;
    }
    throw std::runtime_error("Missing rejection: "+code);
}
Json profile(std::initializer_list<std::string> ids) {
    return {{"base","pal4.base"},{"enabled",std::vector<std::string>(ids)}};
}
Json phases(const Json& result, const std::string& target) {
    Json sequence = Json::array();
    for (const auto& row : result.at("trace"))
        if (row.at("target") == target) sequence.push_back(row.at("phase"));
    return sequence;
}
void verify(const std::filesystem::path& dir) {
    auto files = std::make_shared<Library>(discover(dir/"library",read_json(dir/"trust.json")));
    Runtime vm(make_guest,true);
    vm.activate(files,profile({}),"boot");
    CheckPhysicalVectors([&](const PhysicalInput& snapshot) {
        const auto d = vm.physical(snapshot).at("damage");
        return CombatDamagePair{d.at("main").get<float>(),d.at("secondary").get<float>()};
    });
    std::cout << "516 exact main+secondary f32 pairs, read order and draw counts passed\n";

    PhysicalInput sample;
    sample.attack_stat = 90;
    sample.scaling = 1;
    sample.roll = {1,1,0};
    sample.actor_factor = sample.target_factor = 1;
    sample.secondary_factor = 0.25;
    auto hit = [&](float expected) {
        auto result = vm.physical(sample);
        check(result.at("damage").at("main") == -expected &&
              result.at("damage").at("secondary") == -22.5f,result.dump());
        return result;
    };
    auto use = [&](const std::string& id, const Json& p) { vm.activate(files,p,id); };
    auto first = hit(90);
    check(phases(first,ts) == Json::array({"original"}) &&
          phases(first,wasm) == Json::array({"original"}),first.dump());
    for (auto missing : {false,true}) {
        auto changed = std::make_shared<Library>(*files);
        if (missing) changed->erase("pal4.base");
        else changed->at("pal4.base").manifest.erase("provides");
        rejected(missing ? "package.missing" : "physical.missing",
                 [&]{ vm.activate(changed,profile({}),"missing"); });
        check(vm.generation()==1,"bad provider advanced generation");
    }

    auto power = profile({"demo.power"});
    vm.begin_action();
    auto both = profile({"test.replace","test.alt"});
    auto error = rejected("replacement.choice",[&]{use("broken",both);});
    check(error.at("field") == "replacements."+ts && error.at("details").at("candidates").size()==2,
          error.dump());
    check(hit(90)==first,"rejection touched current attack");
    use("candidate",power);
    check(hit(90)==first,"candidate leaked across targets");
    vm.end_action(false);
    check(hit(90)==first,"aborted action committed");
    vm.begin_action();
    use("candidate",power);
    check(hit(90)==first,"candidate committed early");
    vm.end_action(true);
    check(hit(108).at("generation")==2,"wrong successful boundary");

    auto ordered = read_json(dir/"cap-last.json");
    use("cap-last",ordered);
    auto capped = hit(100);
    check(capped.at("trace").at(2).at("handler")=="demo.power/boost","boost must be first");
    ordered["hookOrder"][ts]["after"].erase(0);
    rejected("hook.order",[&]{use("partial",ordered);});
    hit(100);
    use("power-last",read_json(dir/"power-last.json"));
    auto boosted = hit(108);
    check(boosted.at("trace").at(2).at("handler")=="demo.cap/limit","cap must be first");
    std::cout << Json{{"capLast",capped},{"powerLast",boosted}}.dump() << '\n';

    const auto sequence = Json::array({"before","around","original","after"});
    use("cross-wasm",profile({"test.wasm"}));
    // Before and Around change a negative delta before the private body
    // takes its magnitude. A post-only implementation would return 105.
    auto a = hit(99); // abs(-90 + 1 + 2) + 4 + 8
    check(phases(a,ts)==sequence && phases(a,wasm)==Json::array({"original"}),a.dump());
    use("cross-ts",profile({"test.ts"}));
    auto b = hit(std::bit_cast<float>(std::bit_cast<int32_t>(90.f)+15));
    check(phases(b,wasm)==sequence,b.dump());
    std::cout << Json{{"wasmOnTs",a},{"tsOnWasm",b}}.dump() << '\n';

    for (bool alt : {false,true}) {
        both["replacements"][ts] = alt ? "test.alt/other" : "test.replace/fixed";
        use(alt?"choose-ts":"choose-wasm",both);
        auto result = hit(alt?23:42);
        check(phases(result,ts)==Json::array({"replace"}) && phases(result,wasm).empty(),result.dump());
    }
    use("inner",profile({"test.inner"}));
    check(phases(hit(42),wasm)==Json::array({"replace"}),"inner replacement fell through");
    use("skip",profile({"test.stop"}));
    auto stop = hit(42);
    check(phases(stop,wasm)==Json::array({"around"}) && stop.at("trace").at(1).at("shortCircuit"),
          stop.dump());
    use("double",profile({"test.twice"}));
    rejected("hook.next",[&]{vm.physical(sample);});
    use("clean",profile({}));
    hit(90);
    std::cout << "physical hook chains, explicit choice, rejection, abort and action pinning passed\n";
}
} // namespace
} // namespace pal4::mods

int main(int argc, char** argv) try {
    if (argc!=2) throw std::runtime_error("expected S2 profile directory");
    pal4::mods::verify(argv[1]);
} catch (const pal4::mods::ModError& e) {
    std::cerr << e.diagnostic.dump() << '\n';
    return 1;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
