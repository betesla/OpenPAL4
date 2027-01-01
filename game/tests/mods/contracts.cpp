#include "mods.h"
#include "code_revision.h"
#include <iostream>
using namespace pal4::mods;
void test_resolver();
void test_engine_hooks();

namespace {
template<class Fn>
void rejects(std::string_view expected, Fn check) {
    try {
        check();
    } catch (const ModError& e) {
        if (e.diagnostic.at("code") == expected) return;
        throw std::runtime_error(e.diagnostic.dump());
    }
    throw std::runtime_error("accepted invalid input: " + std::string(expected));
}

void code_revisions(){
    const Json fn={{"name","draw"},{"line",5},{"fingerprint","old"}};
    const Package old{{{"role","extension"},{"id","pair.view"},{"version","1.0.0"},{"entry","src/main.ts"},
         {"functions",Json::array({fn})},{"resources",{{"ui/icons","content/ui.json"}}}},
         {{"src/main.ts","old"},{"dist/main.js","old"},{"dist/main.js.map","old"},{"mod.json","old"},
          {"content/ui.json","icon"}},"author"};
    Package next=old;
    next.manifest["functions"][0].update(Json{{"line",7},{"fingerprint","new"}});
    next.files.at("src/main.ts")="edited";
    next.files.at("dist/main.js.map")="edited";
    rejects("code.unchanged",[&]{CheckCodeRevision(old,next);});
    next.files.at("dist/main.js")="edited";
    CheckCodeRevision(old,next);
    const auto refuse=[&](auto update){
        auto invalid=next;
        update(invalid);
        rejects("code.restart",[&]{CheckCodeRevision(old,invalid);});
    };
    refuse([](auto& p){p.verified_signer="unrelated";});
    refuse([](auto& p){p.manifest["version"]="1.1.0";});
    refuse([](auto& p){p.manifest["functions"][0]["name"]="other";});
    refuse([](auto& p){p.files.at("content/ui.json")="replaced";});
    refuse([](auto& p){p.files.erase("src/main.ts");p.files["src/other.ts"]="new";});
    auto wasm=old;
    wasm.manifest["wasm"]="dist/module.wasm";
    wasm.files["dist/module.wasm"]="one";
    auto other=wasm;
    other.files.at("dist/module.wasm")="two";
    CheckCodeRevision(wasm,other);
    wasm.manifest["resources"]["ui/icons"]="dist/module.wasm";
    other.manifest=wasm.manifest;
    rejects("code.restart",[&]{CheckCodeRevision(wasm,other);});
}

void contracts() {
    Package p{{{"format",1},{"role","extension"},{"id","test.assets"},{"version","1.0.0"},
               {"hostApi","^1.0.0"},{"resources",{{"hud/icon","content/icon.txt"}}}},
              {{"content/icon.txt","original"}}};
    validate_manifest(p);
    p.manifest["entry"] = "";
    rejects("entry.invalid", [&]{ validate_manifest(p); });
    p.manifest.erase("entry");
    p.manifest["resources"]["hud/icon"] = "../outside";
    rejects("resource.invalid", [&]{ validate_manifest(p); });
    p.manifest["resources"]["hud/icon"] = "content/missing";
    rejects("resource.invalid", [&]{ validate_manifest(p); });
    rejects("json.duplicate", []{ parse_json(R"({"a":{"id":1,"id":2}})", "manifest"); });
    rejects("json.invalid", []{ parse_json("[", "profile"); });
    if (sha256("abc") != "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")
        throw std::runtime_error("package digest incompatible");
}
}
int main() try {
    contracts();
    code_revisions();
    test_resolver();
    test_engine_hooks();
    std::cout << "manifest, dependency, provider and lock contracts passed\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
