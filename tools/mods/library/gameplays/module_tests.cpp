// Link with the same objects as game/tests/scripting/script_tests.cpp, except its main.
// No original or supplied script is ever started. The only code executed is the fixture below.
#include "core/scripting/script.h"
#include "core/resources/mounted_resource.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
using namespace pal4::portable;
using namespace std::string_literals;
struct Sources final:ResourceMount {
    std::map<std::string,std::string> data;
    bool lookup(const char* key,std::uint64_t& n)const override{
        const auto it=data.find(key);if(it==data.end())return false;
        n=it->second.size();return true;
    }
    void read(const char* key,std::uint64_t start,std::span<std::uint8_t> out)const override{
        const auto& s=data.at(key);
        if(start>s.size() || s.size()-start<out.size())throw std::logic_error("invalid read");
        std::copy_n(s.data()+start,out.size(),out.begin());
    }
};
void expect(bool ok){if(!ok)throw std::runtime_error("module check failed");}
struct Svc:IScriptServices{
    int count{};
    ScriptResponse Invoke(const ScriptCall& c)override{++count;return {{},true};}
};
void test(){
    Svc svc;ScriptGlobals globals{};
    auto a=std::make_shared<Sources>();
    a->data["script-source/q01.as"]="void Entry(){global_mvar=1;giOpenMovieFlag(-3);global_mvar=2;}";
    a->data["script-source/q02.as"]="int init=3;void Entry(){}";
    a->data["script-source/q03.as"]="void Entry(){ invalid syntax }";
    gameResources.publish(a);
    ScriptSession old(globals,svc);
    auto b=std::make_shared<Sources>();
    b->data["script-source/q01.as"]="void Entry(){global_mvar=3;}";
    gameResources.publish(b);
    old.LoadCsbInstance("timer","Q01",{});
    expect(old.UsesSource("timer") && old.HasFunction("timer","void Entry()"));
    old.Start("timer","void Entry()");
    expect(old.Execute(1000,ScriptRunMode::original_steps)==ScriptState::suspended);
    expect(globals[0]==1 && svc.count==1 && old.PauseReason()==ScriptPause::service);
    expect(old.Execute(1000,ScriptRunMode::original_steps)==ScriptState::finished && globals[0]==2);
    old.UnloadModule("timer");
    expect(!old.UsesSource("timer"));
    for(auto m:{"Q02","Q03"}){
        bool rejected=false;
        try{old.LoadCsb(m,{});}catch(const std::exception&){rejected=true;}
        expect(rejected && !old.UsesSource(m) && svc.count==1);
    }
    ScriptSession now(globals,svc);
    now.LoadCsb("PAL4-script:[Q01_1][func1]",{});
    expect(now.UsesSource("PAL4-script:[Q01_1][func1]"));
    now.Start("PAL4-script:[Q01_1][func1]","void Entry()");
    expect(now.Execute(1000,ScriptRunMode::original_steps)==ScriptState::finished && globals[0]==3);
    gameResources.withdraw(b.get());
}
int main(int argc,char** argv){
    try{
        test();
        if(argc==2){
            auto files=std::make_shared<Sources>();
            for(const auto& file:std::filesystem::directory_iterator(argv[1])){
                if(file.path().extension()!=".as")continue;
                std::ifstream input(file.path(),std::ios::binary);
                if(!input)throw std::runtime_error("cannot open source file");
                files->data["script-source/"+file.path().filename().string()]={std::istreambuf_iterator<char>(input),{}};
            }
            expect(files->data.size()==36 ||
                (files->data.size()==37 && files->data.contains("script-source/music.as")));
            gameResources.publish(files);
            Svc svc;ScriptGlobals globals{};
            ScriptSession cold(globals,svc);
            for(auto& [path,body]:files->data){
                auto module=std::filesystem::path(path).stem().string();
                cold.LoadCsbInstance("cold-"+module,module,{});
                expect(cold.UsesSource("cold-"+module) && svc.count==0);
                std::cout<<"compiled, never started: "<<module<<'\n';
            }
            gameResources.withdraw(files.get());
        }
        std::cout<<"source module checks passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
