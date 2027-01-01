// Independent C++20 executable. No VM/game, reads the four actual authored policies.
#include "core/mods/combat_policy_file.h"
#include <fstream>
#include <iostream>
#include <filesystem>
using namespace pal4::mods::combatPolicy;
namespace {
template<class T> void mustReject(T fn) {
    try { fn(); } catch(const std::exception&) { return; }
    throw std::logic_error("unintended policy acceptance");
}
}
int main(int argc,char** argv) try {
    check(argc<=2,"usage: combat_policy_tests [tools/mods/library]");
    const std::filesystem::path root=argc==2 ? argv[1] : "tools/mods/library";
    unsigned files=0,profiles=0;
    Builder combined;
    for(const std::string id:{"daoanlan.engine_ym27o","daoanlan.engine_foam26",
                              "dbqw.murong_engine","daoanlan.rewards_shared"}){
        std::ifstream manifest(root/id/"mod.json");
        const Doc spec=Doc::parse(manifest);
        check(spec.at("id")==id && !spec.at("author").get<std::string>().empty(),"incorrect source identity");
        const auto member=spec.at("resources").at("rules/combat-policy/"+id).get<std::string>();
        check(member=="content/policy.json","unexpected policy location");
        std::ifstream src(root/id/member);
        const Doc def=Doc::parse(src);
        ++files;
        for(const auto& [parent,release]:def.at("parents").items()){
            Doc lock={{"saveBranch","private"}};
            lock["packages"][parent]["version"]=release;
            Builder b;
            b.add(lock,id,def);
            const auto& p=b.policy;
            if(parent=="dbqw.murong_mg_v27")combined.add(lock,id,def);
            check(p.fullPool==(id!="dbqw.murong_engine"),"reward pool");
            check(p.snapshotEvents.contains(6)==(id!="daoanlan.rewards_shared"),"turn snapshot");
            auto broken=lock;
            broken.erase("saveBranch");
            mustReject([&]{Builder{}.add(broken,id,def);});
            broken=lock;broken["packages"][parent]["version"]="0.0.0";
            mustReject([&]{Builder{}.add(broken,id,def);});
            broken=lock;broken["packages"].erase(parent);
            mustReject([&]{Builder{}.add(broken,id,def);});
            auto malformed=def;malformed["redirectFunction"]=0;
            mustReject([&]{Builder{}.add(lock,id,malformed);});
            mustReject([&]{auto clone=b;clone.add(lock,id,def);});
            if(def.contains("defendSkill")){
                check(p.defendSkill==10000 && p.delayedGuard && p.blockFunction==9124 &&
                    p.redirectFunction==9125 && p.gameForgeRandom && p.retainTurnProperty,"incomplete combat policy");
                check(p.groupItemFilter==p.casterMagicBonus && p.groupItemFilter==(id=="daoanlan.engine_ym27o"),"variant flags");
            }
            for(const auto& rule:p.clear){
                auto word=[&](unsigned i){return rule.prefix.at(i);};
                check(!p.clearPreview(0,word) && p.clearPreview(rule.minimum,word) && p.clearPreview(rule.maximum,word),"range endpoints");
                if(!rule.prefix.empty()){
                    auto corrupt=[&](unsigned i){return word(i)^(i+1==rule.prefix.size()?1u:0u);};
                    check(!p.clearPreview(3,corrupt) && !p.clearPreview(7,word),"record prefix false positive");
                }
            }
            ++profiles;
        }
    }
    check(files==4 && profiles==37 && combined.count==2 && combined.policy.clear.size()==20 &&
          combined.policy.fullPool && !combined.policy.defendSkill,"wrong shared + parent combination");
    {
        Doc local={{"schema",1},{"parents",{{"local.data","1.0.0"}}},{"snapshotEvents",{6}}};
        Doc lock={{"saveBranch","private"}};
        lock["packages"]["local.data"]["version"]="1.0.0";
        lock["resources"]["rules/database/tables"]="unrelated";
        mustReject([&]{Builder{}.add(lock,"local.data",local);});
        lock["resources"]["rules/database/tables"]="local.data";
        Builder b;
        b.add(lock,"local.data",local);
        b.add(lock,"other.addon",local);
        check(b.policy.snapshotEvents.size()==1 && b.policy.snapshotEvents.contains(6),"event snapshot composition");
        auto invalid=local;
        invalid["snapshotEvents"]={6,6};
        mustReject([&]{Builder{}.add(lock,"local.data",invalid);});
        invalid=local;
        invalid["parents"]["other"]="1.0.0";
        mustReject([&]{Builder{}.add(lock,"local.data",invalid);});
    }
    check(!current().fullPool&&!current().delayedGuard&&current().clear.empty(),"parser mutated live policy");
    std::cout<<"OK: "<<files<<" projects, "<<profiles<<" profiles\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
