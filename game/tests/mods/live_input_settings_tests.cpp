#include "app/mods/live_input_settings.h"
#include <iostream>
using namespace pal4::mods;
namespace {int calls=0;bool recurse=false,nestedRejected=false;}
namespace pal4::mods {
std::string DevRequest(const std::string& request){
    ++calls;const auto j=live_input::Json::parse(request);
    if(j.at("owner")!="author.sample" || j.at("edits").at("speed")!="2x")throw std::runtime_error("incorrect request");
    if(recurse){
        SDL_Event nested{};nested.type=SDL_KEYDOWN;
        try{(void)live_input::write(nested,"author.sample","speed","2x",nullptr);}
        catch(const std::logic_error&){nestedRejected=true;}
    }
    return R"({"revision":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"})";
}
}
void check(bool ok,const char* error){if(!ok)throw std::runtime_error(error);}
int main(){try{
    SDL_Event e{};e.type=SDL_MOUSEMOTION;
    try{(void)live_input::write(e,"author.sample","speed","2x",nullptr);throw std::runtime_error("motion accepted");}
    catch(const std::invalid_argument&){}
    e={};e.type=SDL_KEYDOWN;e.key.repeat=1;
    try{(void)live_input::write(e,"author.sample","speed","2x",nullptr);throw std::runtime_error("repeat accepted");}
    catch(const std::invalid_argument&){}
    check(calls==0,"query, render or repeat wrote settings");
    e.key.repeat=0;recurse=true;
    auto result=live_input::write(e,"author.sample","speed","2x",nullptr);
    check(calls==1 && nestedRejected && result.contains("revision"),"input edge or reentrancy failed");
    e={};e.type=SDL_FINGERUP;recurse=false;
    (void)live_input::write(e,"author.sample","speed","2x",nullptr);
    check(calls==2,"touch release did not commit");
    std::cout<<"PASS live input edge and reentrancy\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
