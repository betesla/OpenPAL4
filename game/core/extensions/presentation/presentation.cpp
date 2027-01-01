#include "core/extensions/presentation/presentation.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <stdexcept>

namespace pal4::presentation {
namespace {
void Check(bool valid,std::string_view message){
    if(!valid)throw std::invalid_argument("presentation: "+std::string(message));
}
bool Id(std::string_view token){
    return !token.empty() && token.size()<=128 &&
        token.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")==token.npos;
}
std::string_view Take(std::string_view& line,char delimiter){
    const auto end=line.find(delimiter);
    const auto value=line.substr(0,end);
    line=end==line.npos?std::string_view{}:line.substr(end+1);
    return value;
}
Context Scope(std::string_view name){
    static const std::map<std::string_view,Context> scopes{
        {"scene",Context::scene},{"combat",Context::combat},{"dialogue",Context::dialogue},
        {"story",Context::story},{"movie",Context::movie},{"flight",Context::flight},
        {"menu",Context::menu},{"chat",Context::chat},{"editor",Context::editor}};
    auto it=scopes.find(name);
    Check(it!=scopes.end(),"unknown input context");
    return it->second;
}
unsigned Number(std::string_view value){
    Check(!value.empty(),"empty number");
    unsigned number{};
    const auto result=std::from_chars(value.data(),value.data()+value.size(),number);
    Check(result.ec==std::errc{} && result.ptr==value.data()+value.size(),"invalid integer");
    return number;
}
bool Toggle(std::string_view value){
    Check(value=="on" || value=="off","expected on or off");
    return value=="on";
}
void Validate(const Binding& b){
    Check(Id(b.owner) && Id(b.action) && Id(b.control),"invalid action, control or owner");
}
bool Has(const std::vector<Binding>& commands,Gesture gesture){
    return std::any_of(commands.begin(),commands.end(),[&](auto& item){return item.gesture==gesture;});
}
}

Profile ReadProfile(std::string_view source,std::string_view owner){
    Check(Id(owner) && source.size()<=65536 && source.find('\0')==source.npos,"invalid owner or source");
    if(source.starts_with("\xef\xbb\xbf"))source.remove_prefix(3);
    Profile p;
    p.owner=owner;
    std::set<std::string_view> unique;
    while(!source.empty()){
        auto line=Take(source,'\n');
        if(line.ends_with('\r'))line.remove_suffix(1);
        if(line.empty() || line.starts_with('#'))continue;
        auto key=Take(line,'=');
        Check(!line.empty(),"missing value");
        if(key=="bind"){
            Binding b;
            b.context=Scope(Take(line,' '));
            b.control=Take(line,' ');
            auto gesture=Take(line,' ');
            Check(gesture=="tap" || gesture=="hold","unknown gesture");
            b.gesture=gesture=="hold"?Gesture::hold:Gesture::tap;
            b.action=line;b.owner=owner;
            Validate(b);
            p.bindings.push_back(std::move(b));
        }else if(key=="font"){
            Check(Id(line) && p.fonts.size()<16,"invalid font id");
            p.fonts.emplace_back(line);
        }else{
            Check(unique.emplace(key).second,"duplicate setting");
            if(key=="format")Check(line=="1","unknown format");
            else if(key=="holdMs")p.holdMs=Number(line);
            else if(key=="textPercent")p.textRate=Number(line)/100.f;
            else if(key=="dialoguePercent")p.dialogueGain=Number(line)/100.f;
            else if(key=="combatPercent")p.combatRate=Number(line)/100.f;
            else if(key=="stepMs")p.clock.stepMs=Number(line);
            else if(key=="maxFrameMs")p.clock.maxFrameMs=Number(line);
            else if(key=="sliceMs")p.clock.sliceMs=Number(line);
            else if(key=="fastSteps")p.clock.fastSteps=Number(line);
            else if(key=="yawPercent")p.yawRate=Number(line)/100.f;
            else if(key=="pitchPercent")p.pitchRate=Number(line)/100.f;
            else if(key=="invertPitch")p.invertPitch=Toggle(line);
            else if(key=="invertWheel")p.invertWheel=Toggle(line);
            else if(key=="pauseOnBlur")p.pauseOnBlur=Toggle(line);
            else if(key=="capture"){
                Check(line=="scene" || line=="final","capture expects scene or final");
                p.includeHud=line=="final";
            }else Check(false,"unknown setting");
        }
    }
    Check(unique.contains("format"),"missing version");
    return p;
}

Services::Services(Profile p):profile_(std::move(p)){
    profile_.clock.Validate();
    Check(profile_.yawRate>=0 && profile_.yawRate<=4 && profile_.pitchRate>=0 &&
          profile_.pitchRate<=4,"invalid camera scale");
    Check(profile_.holdMs>=100 && profile_.holdMs<=5000 && profile_.textRate>=.25f &&
          profile_.textRate<=8.f && profile_.combatRate>=.25f && profile_.combatRate<=10.f,"invalid rate or hold duration");
    SetDialogueGain(profile_.dialogueGain);
    auto bindings=std::move(profile_.bindings);
    profile_.bindings.clear();
    for(auto& b:bindings)Bind(std::move(b));
}
void Services::Bind(Binding b){
    Validate(b);
    Check(profile_.bindings.size()<256,"too many bindings");
    for(const auto& other:profile_.bindings)
        Check(other.owner!=b.owner || other.context!=b.context || other.action!=b.action,
              "owner action already bound in this context");
    profile_.bindings.push_back(std::move(b));
}
std::vector<Binding> Services::Occupants(Context context,std::string_view control) const {
    std::vector<Binding> result;
    for(const auto& b:profile_.bindings)if(b.context==context && b.control==control)result.push_back(b);
    return result;
}
bool Services::Rebind(Context context,std::string_view owner,std::string_view action,std::string control){
    if(!Id(control) || !pressed_.empty())return false;
    for(auto& b:profile_.bindings){
        if(b.context!=context || b.owner!=owner || b.action!=action || !b.rebindable)continue;
        for(auto& other:profile_.bindings)
            if(&other!=&b && other.context==context && other.control==control && other.gesture==b.gesture)return false;
        b.control=std::move(control);return true;
    }
    return false;
}
void Services::Emit(const Binding& b,Phase phase,Dispatch& out){
    if(b.action=="fast" && b.gesture==Gesture::hold)fast_=phase==Phase::begin;
    out.actions.push_back({b.owner,b.action,phase});
}
void Services::Hold(Press& press,std::uint64_t now,Dispatch& out){
    if(press.blocked || press.held || now<press.start || now-press.start<profile_.holdMs)return;
    for(const auto& b:press.commands)if(b.gesture==Gesture::hold){
        press.held=true;
        Emit(b,Phase::begin,out);
    }
}
void Services::Stop(const std::string& control,const Press& press,Dispatch& out){
    if(press.held)for(const auto& b:press.commands)if(b.gesture==Gesture::hold)Emit(b,Phase::cancel,out);
    suppressed_.insert(control);
}
Dispatch Services::Cancel(){
    Dispatch out;
    for(const auto& [control,press]:pressed_)Stop(control,press,out);
    pressed_.clear();
    return out;
}
Dispatch Services::Focus(bool focused){
    if(focused==focused_)return {};
    focused_=focused;
    step_=false;
    return Cancel();
}
void Services::Switch(Context next,Dispatch& out){
    if(next!=context_){out=Cancel();context_=next;}
}
Dispatch Services::Tick(Context context,std::uint64_t now){
    Dispatch out;Switch(context,out);
    for(auto& [_,press]:pressed_)Hold(press,now,out);
    return out;
}
Dispatch Services::Input(Context context,std::string_view key,bool down,std::uint64_t now,bool repeat){
    Dispatch out;Switch(context,out);
    const auto suppressed=suppressed_.find(key);
    if(suppressed!=suppressed_.end()){
        if(!repeat)suppressed_.erase(suppressed);
        if(!down || repeat){out.consumed=true;return out;}
    }
    if(!focused_)return out;
    auto current=pressed_.find(key);
    if(!down){
        if(current==pressed_.end())return out;
        out.consumed=true;
        auto& press=current->second;
        Hold(press,now,out);
        if(!press.blocked && Has(press.commands,Gesture::hold)){
            for(const auto& b:press.commands){
                if(press.held && b.gesture==Gesture::hold)Emit(b,Phase::end,out);
                if(!press.held && b.gesture==Gesture::tap)Emit(b,Phase::trigger,out);
            }
        }
        pressed_.erase(current);
        return out;
    }
    if(current!=pressed_.end()){out.consumed=true;return out;}
    auto commands=Occupants(context,key);
    if(commands.empty())return out; // native owner has first refusal in an unbound context
    out.consumed=true;
    if(repeat)return out;
    if(key=="Mouse.Right"){
        const auto left=pressed_.find("Mouse.Left");
        if(left!=pressed_.end()){Stop(left->first,left->second,out);pressed_.erase(left);}
    }
    auto& press=pressed_[std::string(key)];
    press.start=now;
    press.commands=std::move(commands);
    for(auto gesture:{Gesture::tap,Gesture::hold}){
        if(std::count_if(press.commands.begin(),press.commands.end(),[&](const auto& b){return b.gesture==gesture;})>1){
            press.blocked=true;
            out.conflicts=press.commands;
            return out;
        }
    }
    if(!Has(press.commands,Gesture::hold))Emit(press.commands.front(),Phase::trigger,out);
    return out;
}
void Services::Pause(bool paused) noexcept {paused_=paused;step_=false;}
bool Services::Step() noexcept {
    if(!paused_ || !focused_ || step_)return false;
    return step_=true;
}
Deltas Services::Advance(double elapsed){
    Check(std::isfinite(elapsed) && elapsed>=0,"invalid frame delta");
    const auto& clock=profile_.clock;
    const auto dt=std::min(clock.maxFrameMs/1000.,elapsed);
    const auto simulation=Blurred()?0.:paused_?(step_?clock.stepMs/1000.:0.):dt;
    const auto story=simulation*(fast_ && !paused_?clock.fastSteps:1u);
    step_=false;
    return {simulation,simulation*(paused_?1.:profile_.combatRate),story,simulation*profile_.textRate,
            !Blurred() && !paused_?dt:0.,dt,elapsed};
}
void Services::Camera(Context context,float& yaw,float& pitch,int& wheel) const noexcept {
    if(context!=Context::scene)return; // story cameras, menus and movies keep ownership
    if(paused_ || Blurred()){yaw=pitch=0;wheel=0;return;}
    yaw*=profile_.yawRate;
    pitch*=profile_.invertPitch?-profile_.pitchRate:profile_.pitchRate;
    if(profile_.invertWheel)wheel=-std::clamp(wheel,-4,4);
}
void Services::SetDialogueGain(float gain){
    Check(gain>=0.f && gain<=3.f,"invalid dialogue gain");
    profile_.dialogueGain=gain;
}
} // namespace pal4::presentation
