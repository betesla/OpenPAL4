#include "core/mods/focus_file.h"
#include "core/extensions/presentation/still_capture.h"
#include <iostream>
#include <sstream>

namespace {
namespace focus=pal4::mods::focus;
namespace ctl=pal4::mods::controls;
namespace still=pal4::presentation::still;
using Doc=ctl::Document;
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
void reject(auto fn){
    try{fn();}catch(const std::exception&){return;}
    throw std::runtime_error("invalid document accepted");
}
void decisions(){
    Doc lock=Doc::parse(R"({"resources":{"presentation/focus":"video","presentation/audio-focus":"audio"},
      "settings":{"video":{"play":true,"sound":true,"window":true}}})");
    const auto read=[](const auto&,const std::string& owner){
        return owner=="audio"?std::string(R"({"format":1,"muteOnBlur":true})"):
          std::string(R"({"format":1,"run":"play","keepAudio":"sound","noMinimize":"window","action":"mode"})");
    };
    auto p=focus::Read(lock,read);
    check(p.evaluate({false})==focus::Decision{true,true,false,false,true},"background playback");
    check(p.evaluate({true,true})==focus::Decision{false,false,true,true,true},"manual minimize");
    check(p.evaluate({true,false,true})==focus::Decision{false,false,true,true,true},"system suspend");
    check(!p.receipt("other","mode",0) && !p.receipt("video","other",0) &&
          !p.receipt("video","mode",8),"bad receipt");
    for(int bits=0;bits<8;++bits){
        check(p.receipt("video","mode",bits),"UI receipt");
        const bool run=bits&1,audio=bits&2,window=bits&4;
        check(p.evaluate({false})==focus::Decision{run,run||audio,!audio,!run,window},"independent switches");
        check(p.evaluate({true})==focus::Decision{true,true,false,false,window},"foreground");
    }
    p.windowedOnly=true;
    check(p.evaluate({false,false,false,true})==focus::Decision{false,false,true,false,false},"exclusive opt out");
    lock["settings"]["video"]["play"]=5;
    reject([&]{focus::Read(lock,read);});
    lock["resources"].erase("presentation/focus");
    p=focus::Read(lock,read);
    check(p.evaluate({false})==focus::Decision{false,false,true,false,false},"mute without simulation change");
    lock["resources"].clear();
    check(!focus::Read(lock,read).active(),"removed");
}
void settings(){
    Doc a=Doc::parse(R"({"id":"picture","effect":"capture","key":"F8","codecSetting":"format",
                           "setting":"binding","quality":95})");
    Doc lock=Doc::parse(R"({"resources":{"presentation/controls/still":"still","combat/rate/x":"rate"},
                        "settings":{"still":{"format":"jpg","binding":"F8"}}})");
    auto read=[&](const std::string&,const std::string& owner){
        if(owner=="rate")return std::string(R"({"next":["F8"]})");
        return Doc{{"format",1},{"actions",Doc::array({a})}}.dump();
    };
    reject([&]{ctl::Read(lock,read);});
    lock["settings"]["still"]["binding"]="Shift+F8";
    auto gates=ctl::Read(lock,read);
    check(gates.lookup({"F8",ctl::Shift})==0 && gates.rule(0).shot.codec==ctl::Codec::Jpeg,"override");
    gates.trigger(0);
    check(!gates.active(0) && !gates.paused() && !gates.hidden(),"capture is momentary");
    a["quality"]=101;
    reject([&]{ctl::Read(lock,read);});
    a["quality"]=95;
    lock["settings"]["still"]["format"]="../evil";
    reject([&]{ctl::Read(lock,read);});
    a["path"]="../escape";
    lock["settings"]["still"]["format"]="png";
    reject([&]{ctl::Read(lock,read);});
}
void pictures(const std::filesystem::path& root){
    if(std::filesystem::exists(root))throw std::invalid_argument("new private directory needed");
    constexpr int width=19,height=13;
    std::vector<std::uint8_t> data;
    for(int y=0;y<height;y++)for(int x=0;x<width;x++)
        for(int v:{x*13,y*19,(x+y)*7,255})data.push_back(static_cast<std::uint8_t>(v));
    const still::Image frame{width,height,data};
    std::ostringstream log;
    for(auto codec:{ctl::Codec::Png,ctl::Codec::Jpeg,ctl::Codec::Bmp}){
        auto first=still::Save(root,frame,{codec,95},1700000000,log);
        auto second=still::Save(root,frame,{codec,95},1700000000,log);
        check(first!=second && second.stem().string().ends_with("-001"),"same-second naming");
        check(std::filesystem::file_size(first)>54 &&
              std::filesystem::file_size(first)==std::filesystem::file_size(second),"incomplete export");
    }
    check(log.str().empty(),"unexpected fallback");
    auto fallback=still::Save(root,frame,{ctl::Codec::Jpeg,0},1700000000,log);
    check(fallback.extension()==".bmp" && log.str().find("fallback BMP")!=std::string::npos,"BMP fallback");
    reject([&]{still::Save(root,{1,1,data},{},1700000000,log);});
}
}
int main(int argc,char** argv){
    try{
        if(argc!=2)throw std::invalid_argument("focus_capture_tests NEW_DIRECTORY");
        decisions();settings();pictures(argv[1]);
        std::cout<<"PASS focus decisions, frame settings and codec fixtures\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
