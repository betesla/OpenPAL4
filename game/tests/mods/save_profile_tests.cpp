#include "core/saves/isolated_profile.h"
#include "core/mods/mods.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace pal4::mods;
namespace fs=std::filesystem;
using pal4::portable::SelectSaveProfile;
void check(bool ok){if(!ok)throw std::runtime_error("save isolation regression");}
std::string get(const fs::path& path){std::ifstream in(path);std::string s;in>>s;return s;}
struct Temp {
    fs::path path=fs::temp_directory_path()/("pal4-profiles-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temp(){check(fs::create_directory(path));fs::create_directory(path/"save");}
    ~Temp(){std::error_code ec;fs::remove_all(path,ec);}
};
void test(){
    Temp temp;
    auto& main=temp.path;
    using pal4::portable::SaveProfileRoot;
    const std::string previewKey9(64,'b');
    check(SaveProfileRoot(main,"")==main);
    check(SaveProfileRoot(main,previewKey9)==main/".pal4-profiles"/previewKey9);
    check(SaveProfileRoot(main,previewKey9)==SaveProfileRoot(main,"empty:"+previewKey9));
    check(!fs::exists(main/".pal4-profiles"));
    bool previewRejected9=false;
    try{(void)SaveProfileRoot(main,"empty:../"+previewKey9);}catch(const std::invalid_argument&){previewRejected9=true;}
    check(previewRejected9);
    std::ofstream(main/"save/0.dat")<<"first";
    std::ofstream(main/"save/0.png")<<"preview";
    check(SelectSaveProfile(main,"")==main && !fs::exists(main/".pal4-profiles"));
    const auto key=std::string(64,'a');
    auto a=SelectSaveProfile(main,key,0);
    check(a!=main && get(a/"save/0.dat")=="first" && get(a/"save/0.png")=="preview");
    std::ofstream(a/"save/0.dat")<<"branch";
    std::ofstream(main/"save/1.dat")<<"later";
    check(SelectSaveProfile(main,key,1)==a && get(a/"save/1.dat")=="later");
    check(get(SelectSaveProfile(main,key,0)/"save/0.dat")=="branch");
    check(get(SelectSaveProfile(main,std::string(64,'b'))/"save/0.dat")=="first");
    check(get(main/"save/0.dat")=="first");
    bool bad=false;
    try{(void)SelectSaveProfile(main,"../save");}catch(const std::invalid_argument&){bad=true;}
    check(bad);
    Catalog mods;
    for(const auto& name:{"game","a","b","cosmetic"}){
        std::string id=name;
        mods[id]={{"id",id},{"role",id=="game"?"base":"extension"},{"version","1.0.0"},
                  {"hostApi","^1.0.0"},{"digest",std::string(64,'c')}};
        if(id=="a"||id=="b"){
            mods[id]["requires"]["capabilities"]=Json::array({"vk.save.branch@1"});
            mods[id]["branchSigner"]=key;
        }
    }
    auto lock=[&](const Json& enabled){return resolve(mods,Json{{"base","game"},{"enabled",enabled}});};
    check(!lock({"cosmetic"}).contains("saveBranch"));
    const auto first=lock({"a"}).at("saveBranch");
    check(first==lock({"cosmetic","a"}).at("saveBranch"));
    check(first!=lock({"a","b"}).at("saveBranch"));
    check(lock({"a","b"}).at("saveBranch")==lock({"b","a"}).at("saveBranch"));
    mods["a"]["version"]="1.1.0";
    check(first==lock({"a"}).at("saveBranch"));
    mods["a"]["branchSigner"]=std::string(64,'d');
    check(first!=lock({"a"}).at("saveBranch"));
    mods["a"]["branchSigner"]=key;
    auto& route=mods["route"]=mods["cosmetic"];
    route["id"]="route";route["branchSigner"]=key;
    route["requires"]["capabilities"]=Json::array({"vk.save.routing@1"});
    route["saveRouting"]={{"schema",1},{"seed","empty"}};
    Library library;
    auto& source=library["route"];
    source.manifest=route;source.manifest["saveRouting"]={{"seed","forged"}};
    source.manifest["resources"]={{"save/routing","content/route.json"}};
    source.files["content/route.json"]=R"({"schema":1,"seed":"empty"})";
    source.verified_signer=key;
    auto actual=catalog(library).at("route");
    check(actual.at("saveRouting")==route.at("saveRouting") && actual.at("branchSigner")==key);
    check(!lock({"route","cosmetic"}).contains("saveBranch"));
    auto routed=lock({"route","a"});
    check(routed.at("saveRouter")=="route" && routed.at("saveBranch")==first);
    const auto slotA="empty:"+first.get<std::string>();
    const auto slotB="empty:"+lock({"b","route"}).at("saveBranch").get<std::string>();
    auto dirA=SelectSaveProfile(main,slotA,0);
    check(fs::is_empty(dirA/"save"));
    std::ofstream(dirA/"save/0.dat")<<"progressA";
    std::ofstream(dirA/"save/0.png")<<"previewA";
    auto dirB=SelectSaveProfile(main,slotB,0);
    check(dirA!=dirB && fs::is_empty(dirB/"save"));
    std::ofstream(dirB/"save/0.dat")<<"progressB";
    check(SelectSaveProfile(main,slotA,1)==dirA && !fs::exists(dirA/"save/1.dat"));
    check(get(dirA/"save/0.dat")=="progressA" && get(dirA/"save/0.png")=="previewA");
    check(get(SelectSaveProfile(main,slotB,0)/"save/0.dat")=="progressB");
    check(get(SelectSaveProfile(main,"")/"save/0.dat")=="first");
    check(SelectSaveProfile(main,"empty:"+key,0)==a && get(a/"save/0.dat")=="branch");
    bad=false;try{(void)SelectSaveProfile(main,"empty:../save");}catch(const std::invalid_argument&){bad=true;}
    check(bad);
    auto rejected=[&](const Json& enabled,const char* code){
        try{(void)lock(enabled);}catch(const ModError& e){return e.diagnostic.at("code")==code;}
        return false;
    };
    mods["other"]=route;mods["other"]["id"]="other";
    check(rejected({"route","other"},"branch.conflict"));
    route["saveRouting"]["path"]="../save";
    check(rejected({"route"},"branch.policy"));
    route["saveRouting"].erase("path");route["branchSigner"]="";
    check(rejected({"route"},"branch.trust"));
}
}
int main(){
    try{test();std::cout<<"save branches: key, signer, independent snapshots, settings and import OK\n";return 0;}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
