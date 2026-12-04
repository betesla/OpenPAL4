#include "core/characters/monster_scene_scripts.h"
#include <stdexcept>
#include <iostream>
using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void Word(std::vector<std::uint8_t>& b,std::uint32_t n){for(unsigned i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(n>>(i*8)));}
void Text(std::vector<std::uint8_t>& b,std::string_view s){Word(b,static_cast<std::uint32_t>(s.size()));b.insert(b.end(),s.begin(),s.end());}
void Function(std::vector<std::uint8_t>& b,std::string_view name,int id){
    Text(b,name);b.push_back(0);Word(b,69);Text(b,"");b.insert(b.end(),4,0);
    Word(b,0);Word(b,static_cast<std::uint32_t>(id));Word(b,6);b.push_back(13);b.insert(b.end(),2,0);
    Word(b,0);Word(b,0);Text(b,"");Word(b,0);
}
std::vector<std::uint8_t> Fixture(){
    std::vector<std::uint8_t> b(4);Word(b,0);Word(b,0);Word(b,0);Word(b,0);
    Function(b,"@init",-1);Function(b,"@exit",-1);Word(b,1);Function(b,"Main",0);Word(b,0);Word(b,0);
    const auto size=static_cast<std::uint32_t>(b.size()-4);for(unsigned i=0;i<4;++i)b[i]=static_cast<std::uint8_t>(size>>(i*8));return b;
}
struct Host:IScriptContextServices {ScriptResponse Invoke(const ScriptRequest&) override {throw std::logic_error("unexpected service");}};
}
int main(){try{
    ScriptGlobals globals{};ScriptStack stack(globals);Host host;MonsterSceneScripts scripts(stack,host);const auto bytes=Fixture();
    Check(!scripts.Push("M01","1","Absent",bytes) && stack.Depth()==0,"missing entry changed stack");
    Check(scripts.Push("M01","1","Main",bytes),"CSB entry was not pushed");
    Check(!scripts.Push("m01","1","main",bytes) && stack.Depth()==1,"case-insensitive active cache missed");
    Check(stack.Tick(0)==ScriptState::finished && scripts.RetireFinished(),"finished CSB module was not retired");
    Check(scripts.Push("M01","1","Main",bytes),"retired module could not be reloaded");
    Check(stack.Tick(0)==ScriptState::finished && scripts.RetireFinished(),"reloaded module was not retired");
    std::cout<<"monster CSB cache and lifetime passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
