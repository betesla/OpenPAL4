#include "core/mods/live_settings.h"
#include "app/mods/live_settings_store.h"
#include <fstream>
#include <iostream>
using namespace pal4::mods;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F> void reject(const char* code,F f){try{f();}catch(const ModError& e){check(e.diagnostic.at("code")==code,"wrong diagnostic");return;}throw std::runtime_error("accepted invalid proposal");}
int main(int argc,char** argv){try{
    check(argc==2,"supply a new isolated scratch directory");
    const std::filesystem::path root=argv[1];check(!std::filesystem::exists(root),"scratch already exists");std::filesystem::create_directory(root);
    Library files;
    for(const auto* id:{"world","author.sample","author.other"}){
        auto& p=files[id];p.verified_signer="test public key";
        p.manifest={{"id",id},{"role",std::string(id)=="world"?"base":"extension"},
                    {"version","1.0.0"},{"digest",sha256(id)}};
    }
    auto& spec=files.at("author.sample").manifest["settings"];
    spec["gain"]={{"type","int"},{"default",85},{"min",0},{"max",100},{"live",true}};
    spec["frozen"]={{"type","bool"},{"default",false}};
    files.at("author.other").manifest["settings"]["gain"]={{"type","int"},{"default",10},{"min",0},{"max",100},{"live",true}};
    const Json profile={{"base","world"},{"enabled",{"author.sample","author.other"}}};
    const auto lock=resolve(catalog(files),profile);
    auto result=live_settings::plan(files,lock,profile,"author.sample",{{"gain",0}});
    check(result.at("lock").at("settings").at("author.sample").at("gain")==0,"not applied");
    check(result.at("lockSha256")==sha256(result.at("lock").dump()),"wrong digest");
    reject("live.permission",[&]{live_settings::plan(files,lock,profile,"author.sample",{{"frozen",true}});});
    reject("settings.invalid",[&]{live_settings::plan(files,lock,profile,"author.sample",{{"gain",101}});});
    reject("live.owner",[&]{live_settings::plan(files,lock,profile,"missing",{{"gain",1}});});
    auto changed=profile;changed["settings"]["author.sample"]["gain"]=50;
    reject("live.stale",[&]{live_settings::plan(files,lock,changed,"author.sample",{{"gain",1}});});
    {std::ofstream(root/"lock.json")<<lock.dump();std::ofstream(root/"profile.json")<<profile.dump();}
    auto initial=live_settings::snapshot(root,files,lock,profile,"author.sample");
    check(initial.at("revision").is_null(),"unexpected initial revision");
#ifndef __ANDROID__
    check(!std::filesystem::exists(root/".live-settings.lock"),"read created writer lock");
#endif
    auto stored=live_settings::change(root,files,lock,profile,"author.sample",nullptr,{{"gain",50}});
    check(stored.at("values").at("gain")==50,"not stored");
    try{(void)live_settings::change(root,files,lock,profile,"author.sample",nullptr,{{"gain",1}});throw std::runtime_error("stale accepted");}
    catch(const std::runtime_error& e){check(std::string(e.what()).find("conflict")!=std::string::npos,"unexpected stale error");}
    auto other=live_settings::change(root,files,lock,profile,"author.other",nullptr,{{"gain",20}});
    check(other.at("values").at("gain")==20,"other author not stored");
    auto reread=live_settings::snapshot(root,files,lock,profile,"author.sample");
    check(reread.at("revision")==stored.at("revision") && reread.at("values").at("gain")==50,"conflict changed data");
    auto continued=live_settings::change(root,files,lock,profile,"author.sample",stored.at("revision"),{{"gain",55}});
    check(continued.at("values").at("gain")==55,"other author changed this revision");
    check(live_settings::snapshot(root,files,lock,profile,"author.other").at("values").at("gain")==20,"other author edit lost");
    const auto before=live_settings::read(root/"live-settings.json");
    const auto all=live_settings::snapshot_all(root,files,lock,profile);
    check(all.at("author.sample").at("values").at("gain")==55 &&
          all.at("author.other").at("values").at("gain")==20,"boot restore lost author");
    check(live_settings::read(root/"live-settings.json")==before,"read-only boot restore changed proposal");
    files.at("author.sample").verified_signer.clear();
    reject("live.identity",[&]{live_settings::plan(files,lock,profile,"author.sample",{{"gain",1}});});
    std::cout<<"live settings validation PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
