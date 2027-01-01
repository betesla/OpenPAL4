#include "core/mods/presentation_files.h"
#include "core/extensions/presentation/confirmed_batch.h"
#include "core/extensions/presentation/story_clock.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
namespace fs=std::filesystem;
using namespace pal4::mods::presentation_files;
static Data load(const fs::path& p){std::ifstream in(p);return Data::parse(in);}
static void rejects(const auto& fn){
    try{fn();}catch(const std::exception&){return;}
    throw std::logic_error("accepted malformed policy");
}
int main(int argc,char** argv)try{
    require(argc==2,"expected tools/mods/library");
    const fs::path lib=argv[1],dir=lib/"aither.dialogue_font";
    auto config=load(dir/"content/policy.json"),manifest=load(dir/"mod.json");
    Data options=Data::object();
    for(auto& [k,v]:manifest.at("settings").items())options[k]=v.at("default");
    const auto defaults=ParseFonts(config,options);
    require(defaults.size()==3&&defaults.at("pal4-dialog_simsun").scale==2.f&&
        defaults.at("pal4-system").scale==1.f&&defaults.at("pal4-systembold").file.empty(),"original settings");
    options["font_file"]="song.ttc";options["dialogue_hd_scale"]="3.6";
    const auto faces=ParseFonts(config,options);
    {
        pal4::portable::text::Binding binding(faces);
        auto* dialogue=pal4::portable::text::Lookup("pal4-dialog_simsun");
        require(dialogue&&dialogue->scale==3.6f&&dialogue->file=="ui-fonts/song.ttc","bad user face");
    }
    require(!pal4::portable::text::active,"leaked font binding");
    for(auto bad:{"../file.ttf","file.ttc/../test","C:\\windows\\x.ttf",".hidden.otf","evil.dll"}){
        options["font_file"]=bad;rejects([&]{ParseFonts(config,options);});
    }
    for(auto s:{"0","4.01","NaN","-1.1","1e2","2.","1,5","1.2.3"})rejects([&]{Scale(s);});
    auto policy=load(lib/"aither.story_skip/content/policy.json");
    const auto rules=ParseSkip(policy);
    require(rules.key=="Escape"&&!rules.message.empty(),"prompt contract");
    policy["steps"]=128;rejects([&]{ParseSkip(policy);});
    using namespace pal4::presentation;
    const auto hold=lib/"aither.story_fast_forward/content/clock.txt";
    std::ifstream in(hold);
    StoryGesture gesture;
    gesture.configure(ReadStoryClock("presentation/story-clock",std::string(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>{})));
    require(gesture.key("Escape",true,false,10,true)==StoryGesture::Route::consume,"pending tap not owned");
    require(gesture.key("Escape",false,false,20,true)==StoryGesture::Route::tap,"tap not delivered");
    gesture.key("Escape",true,false,30,true);gesture.tick(6000,true,true);
    require(gesture.fast()&&gesture.key("Escape",false,false,6010,true)==StoryGesture::Route::consume,"hold opened skip");
    ConfirmedBatch batch;
    int script=0,level=0;
    batch.request();require(!batch.prompt(),"prompt outside script");
    batch.sync(true,&script,&level);batch.request();
    unsigned n=1;float dt=.01f;
    batch.schedule(n,dt,rules.steps,0);require(!n&&dt==0,"confirmation not paused");
    batch.cancel();batch.accept();require(!batch.running(),"unconfirmed skip");
    batch.request();batch.accept();n=1;
    batch.schedule(n,dt,rules.steps,100);
    require(n==rules.steps&&dt==1.f/30.f&&batch.step(0,100,true,&script,&level),"bad task cadence");
    require(!batch.step(1,113,true,&script,&level)&&batch.running(),"runaway simulation");
    require(!batch.step(2,114,false,&script,&level)&&!batch.running(),"choice lost");
    batch.sync(true,&script,&level);batch.request();batch.accept();
    require(!batch.step(0,115,true,&script,&script)&&!batch.running(),"crossed into next level");
    std::cout<<"PASS font policy, short tap/hold, cancel, budget, scene and modal boundaries\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
