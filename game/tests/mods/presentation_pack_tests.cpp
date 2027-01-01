#include "presentation_pack.h"
#include <iostream>
using namespace pal4::mods;
namespace pp=pal4::presentation::pack;
namespace {
void check(bool valid){if(!valid)throw std::runtime_error("presentation check failed");}
struct Fixture{
    Library lib;
    Json lock=Json::parse(R"({"packages":{"demo.media":{"digest":"xyz"}},"providers":{"ui.actions":["demo.media"]},"resources":{}})");
    Fixture(){
        lib["demo.media"].verified_signer="pin";
        lib["demo.media"].manifest=Json::parse(R"({"digest":"xyz","provides":{"ui.actions":{"version":"1.0.0","methods":["tap"]}}})");
    }
    void add(std::string key,Json doc){
        auto& pkg=lib.at("demo.media");
        pkg.manifest["resources"][key]=key;
        pkg.files[key]=doc.dump();lock["resources"][key]="demo.media";
    }
    void reject(){
        try{ValidatePresentationPack(lock,lib);}
        catch(const ModError& e){check(e.diagnostic.at("code")=="presentation.invalid");return;}
        throw std::runtime_error("invalid projection accepted");
    }
};
}
int main(){
    Fixture f;
    ValidatePresentationPack(f.lock,f.lib);
    auto voices=Json::parse(R"({"format":1,"lines":[{"text":"a b","voice":"a"},{"text":"a b","speaker":"npc","voice":"b"}]})");
    auto layer=Json::parse(R"({"format":1,"z":3,"controls":[{"id":"key","text":"<img>","action":"tap","rect":[0,0,120,30]}]})");
    auto layout=Json::parse(R"({"format":1,"document":"ScenarioDialog.rml","edits":[{"control":"EditDialog","color":"#00ff00","rect":[0,0,160,40]}]})");
    auto movie=Json::parse(R"({"format":1,"sources":[{"member":"movies/demo.mp4","codec":"mp4"},{"member":"movies/demo.bik","codec":"bink"}]})");
    f.add("media/voices/map",voices);
    f.add("media/movie/intro.bik",movie);
    f.add("ui/layers/demo",layer);f.add("ui/layout/demo",layout);
    f.reject();
    for(auto key:{"vfs/palsound/a.mp3","stream/palsound/b.mp3","stream/movies/demo.mp4","vfs/movies/demo.bik"})
        f.lock["resources"][key]="demo.media";
    ValidatePresentationPack(f.lock,f.lib);
    auto bad=f;bad.lock["resources"]["stream/movies/demo.mp4"]="other";bad.reject();
    bad=f;bad.lock["resources"]["vfs/movies/demo.mp4"]="demo.media";bad.reject();
    bad=f;bad.lib.at("demo.media").verified_signer.clear();bad.reject();
    bad=f;bad.lock["packages"]["demo.media"]["digest"]="abc";bad.reject();
    bad=f;bad.add("ui/layout/duplicate",layout);bad.reject();
    bad=f;bad.add("media/voices/duplicate",voices);bad.reject();
    bad=f;layer["controls"][0]["action"]="bogus";bad.add("ui/layers/demo",layer);bad.reject();
    layer["controls"][0]["action"]="tap";layer["controls"][0]["rect"][0]=790;bad.add("ui/layers/demo",layer);bad.reject();
    bad=f;movie["sources"][0]["member"]="movies/../evil.mp4";bad.add("media/movie/intro.bik",movie);bad.reject();
    bad=f;layout["edits"][0]["color"]="url(x)";bad.add("ui/layout/demo",layout);bad.reject();

    presentation_docs::Builder b;
    auto ignore=[](const auto&){};
    b.add("media/voices/demo","a",voices,ignore,ignore);
    check(b.data.resolve(" a\n b\t","npc")->id=="b" && !b.data.resolve("no","npc"));
    check(b.data.resolve("a b","other")->id=="a");
    const auto context=Json::parse(R"({"format":1,"lines":[
        {"character":"A","text":"yes","previous":"first","voice":"a"},
        {"character":"A","text":"yes","previous":"next","voice":"b"},
        {"character":"B","text":"yes","silence":true}]})");
    b.add("media/voices/context","b",context,ignore,ignore);
    check(b.data.resolveDialogue("A： yes","unrelated","first")->id=="a");
    check(b.data.resolveDialogue("A：yes","","next")->id=="b");
    check(!b.data.resolveDialogue("A：yes","","other"));
    check(b.data.resolveDialogue("B：yes","","first")->id.empty());
    check(b.data.resolveDialogue("a b","npc","first")->id=="b");
    auto invalid=context;invalid["lines"][2]["voice"]="b";
    bad=f;bad.add("media/voices/context",invalid);bad.reject();
    voices["priority"]=1;
    b.add("media/voices/high","c",voices,ignore,ignore);
    check(b.data.resolve("a b","npc")->owner=="c");
    voices["lines"]=Json::array();
    for(int i=0;i<2652;i++)voices["lines"].push_back({{"text",std::to_string(i)},{"voice","a"}});
    b.add("media/voices/bulk","d",voices,ignore,ignore);
    check(b.data.resolve("2651","")->owner=="d");
    pp::Dedup prior{"a",25};
    check(prior.repeated("a",824,800) && !prior.repeated("a",825,800) && !prior.repeated("b",25,800));
    check(pp::movieMagic({"","mp4"},"1234ftypisom") && pp::movieMagic({"","bink"},"BIKi"));
    check(!pp::movieMagic({"","mp4"},"BIKi") && !pp::movieMagic({"","bink"},"1234ftypisom"));
    std::cout<<"PASS P9 presentation docs, ownership, routing, downgrade\n";
}
