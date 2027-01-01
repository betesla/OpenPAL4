#pragma once
#include <charconv>
#include <cstdint>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace pal4::presentation {
// Resource domains are independent so adding a story gesture never takes
// ownership of dialogue timing, audio, combat or the global frame policy.
struct StoryClock {
    unsigned percent{100},steps{1},holdMs{350},advanceMs{0};
    std::string key;
    bool panel{};
    std::string enabledSetting, enabledAction;
};

// Only the winning clock's own UI receipt may change this session. Keep no
// pointers to the VM and never write a setting, lock, or save in response.
struct DialogueGate {
    std::string owner, action;
    std::uint64_t revision{};
    bool enabled{true};
    bool receipt(std::string_view source, std::string_view method, int result,
                 std::uint64_t current) noexcept {
        if (action.empty() || current!=revision || source!=owner || method!=action ||
            (result!=0 && result!=1)) return false;
        enabled=result!=0;
        return true;
    }
    unsigned effective(unsigned percent) const noexcept { return enabled ? percent : 0u; }
};
inline thread_local DialogueGate dialogueGate;

inline StoryClock ReadStoryClock(std::string_view name,std::string_view text){
    const bool dialogue=name=="presentation/dialogue-clock";
    const auto need=[](bool ok,const char* why){
        if(!ok)throw std::invalid_argument(std::string("presentation clock: ")+why);
    };
    need(dialogue || name=="presentation/story-clock","unknown domain");
    need(!text.empty() && text.size()<=4096 && text.find('\0')==text.npos,"invalid resource size or NUL");
    if(text.starts_with("\xef\xbb\xbf"))text.remove_prefix(3);
    StoryClock clock;
    std::set<std::string_view> seen;
    while(!text.empty()){
        const auto lineEnd=text.find('\n');
        auto line=text.substr(0,lineEnd);
        text.remove_prefix(lineEnd==text.npos?text.size():lineEnd+1);
        if(line.ends_with('\r'))line.remove_suffix(1);
        if(line.empty() || line.starts_with('#'))continue;
        const auto split=line.find('=');
        need(split!=0 && split!=line.npos,"expected field=value");
        const auto field=line.substr(0,split),value=line.substr(split+1);
        need(!value.empty() && seen.insert(field).second,"empty or duplicate field");
        auto number=[&](unsigned lo,unsigned hi){
            unsigned n{};
            const auto [end,error]=std::from_chars(value.data(),value.data()+value.size(),n);
            need(error==std::errc{} && end==value.data()+value.size() && n>=lo && n<=hi,"integer outside supported range");
            return n;
        };
        if(field=="format")need(value=="1","unsupported format");
        else if(dialogue && field=="textPercent")clock.percent=number(25,800);
        else if(dialogue && (field=="enabledSetting" || field=="enabledAction")){
            need(value.size()<=64 && value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")==value.npos,
                 "invalid setting or action");
            (field=="enabledSetting"?clock.enabledSetting:clock.enabledAction)=value;
        }
        else if(!dialogue && field=="steps")clock.steps=number(1,10);
        else if(!dialogue && field=="holdMs")clock.holdMs=number(100,5000);
        else if(!dialogue && field=="advanceMs"){
            clock.advanceMs=number(0,5000);
            need(!clock.advanceMs || clock.advanceMs>=50,"advanceMs must be zero or at least 50");
        }else if(!dialogue && field=="panel"){
            need(value=="on" || value=="off","expected panel=on or off");
            clock.panel=value=="on";
        }else if(!dialogue && field=="key"){
            const auto fn=value.front()=='F' && ((value.size()==2 && value[1]>='1' && value[1]<='9') ||
                (value.size()==3 && value[1]=='1' && value[2]>='0' && value[2]<='2'));
            need(value=="Escape" || value=="Space" || value=="Tab" || value=="Return" || fn ||
                (value.size()==1 && value.front()>='A' && value.front()<='Z'),"unknown keyboard control");
            clock.key=value;
        }else need(false,"unsupported domain field");
    }
    need(seen.contains("format"),"missing format");
    if(dialogue){
        need(seen.contains("textPercent"),"missing textPercent");
        need(clock.enabledAction.empty() || !clock.enabledSetting.empty(),"action requires enabledSetting");
    }
    else need(seen.contains("steps") && (clock.panel || !clock.key.empty()),"missing steps or input");
    return clock;
}

class StoryGesture {
public:
    enum class Route { pass, consume, tap };
    void configure(StoryClock setting){
        config_=std::move(setting);
        cancel();
    }
    const StoryClock& settings()const noexcept{return config_;}
    void cancel()noexcept{pressed_=fast_=false;started_=confirmed_=0;sent_=false;}
    void focus(bool enabled)noexcept{focused_=enabled;if(!enabled)cancel();}
    Route key(std::string_view control,bool down,bool repeat,std::uint64_t now,bool allowed){
        if(config_.key.empty() || control!=config_.key)return Route::pass;
        if(!allowed || !focused_){
            bool owned=pressed_;
            cancel();
            return owned?Route::consume:Route::pass;
        }
        if(down){
            if(!pressed_ && !repeat){pressed_=true;started_=now;}
            return pressed_?Route::consume:Route::pass;
        }
        if(!pressed_)return Route::pass;
        const auto tap=!fast_ && now>=started_ && now-started_<config_.holdMs;
        cancel();
        return tap?Route::tap:Route::consume;
    }
    // Return a single normal confirm request; never replay all the skipped
    // confirmations after a stall. A modal or script boundary ends the hold.
    bool tick(std::uint64_t now,bool allowed,bool hasDialog){
        if(!allowed || !focused_ || now<started_){cancel();return false;}
        if(!pressed_ || now-started_<config_.holdMs)return false;
        fast_=true;
        if(!hasDialog || !config_.advanceMs || (sent_ && now-confirmed_<config_.advanceMs))return false;
        sent_=true;confirmed_=now;return true;
    }
    bool fast()const noexcept{return fast_;}
    unsigned multiplier(bool available,bool nativeFast,bool panelHeld)const noexcept{
        if(!focused_ || !available)return 1;
        if(nativeFast)return config_.panel && panelHeld?config_.steps:1;
        return fast_?config_.steps:1;
    }
private:
    StoryClock config_;
    std::uint64_t started_{},confirmed_{};
    bool pressed_{},fast_{},sent_{},focused_{true};
};
} // namespace pal4::presentation
