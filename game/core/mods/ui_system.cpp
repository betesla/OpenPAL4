#include "ui_system.h"
#include "ui_arrange.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

namespace pal4::mods::ui {
thread_local std::map<std::pair<std::string,std::string>,Captions> scenePanels;
using Json=nlohmann::json;
namespace {
Meter ReadMeter(const Json& data){
    if(!data.is_object())throw std::invalid_argument("OSD must be an object");
    for(const auto& [key,_]:data.items())
        if(key!="title" && key!="unit" && key!="marker" && key!="empty" && key!="maximum" &&
           key!="segments" && key!="durationMs" && key!="fadeMs")
            throw std::invalid_argument("unknown OSD field: "+key);
    auto text=[&](const char* name,std::size_t limit){
        auto value=data.value(name,std::string{});
        if(value.size()>limit || std::any_of(value.begin(),value.end(),[](unsigned char c){return c<32;}))
            throw std::invalid_argument(std::string("invalid OSD text: ")+name);
        return value;
    };
    auto number=[&](const char* name,unsigned lo,unsigned hi){
        const auto& v=data.at(name);
        if(!v.is_number_integer() || v<lo || v>hi)
            throw std::invalid_argument(std::string("invalid OSD integer: ")+name);
        return v.get<unsigned>();
    };
    Meter m;
    m.title=text("title",48);
    m.unit=text("unit",12);
    m.marker=text("marker",4);
    m.empty=text("empty",8);
    m.maximum=number("maximum",1,INT32_MAX);
    m.durationMs=number("durationMs",100,10000);
    m.fadeMs=number("fadeMs",0,m.durationMs);
    if(data.contains("segments"))m.segments=number("segments",0,12);
    if(m.title.empty() || (m.segments && m.marker.empty()))
        throw std::invalid_argument("OSD requires title and a marker for a segmented meter");
    return m;
}
}
void System::Load(const std::map<std::string,std::pair<std::string,std::string>>& resources){
    (void)LoadWithFeedback(resources);
}
FeedbackTable System::LoadWithFeedback(const std::map<std::string,std::pair<std::string,std::string>>& resources){
    std::vector<Panel> panels;std::vector<std::pair<std::size_t,std::size_t>> controls;
    std::vector<layout::Policy> placement;
    std::set<std::string> identities;
    std::map<std::string,std::string> bindings;
    FeedbackTable feedback;
    if(resources.size()>16)throw std::invalid_argument("too many UI resources");
    for(const auto& [key,source]:resources){
        if(!key.starts_with("ui/") || source.first.empty() || source.second.size()>65536)throw std::invalid_argument("invalid UI source");
        auto data=Json::parse(source.second);if(!data.is_object() || !data.contains("format") ||
            !data.at("format").is_number_integer() || data.at("format")!=1)throw std::invalid_argument("invalid UI format");
        Panel p;p.owner=source.first;p.id=data.at("id").get<std::string>();p.title=data.value("title",std::string{});p.modal=data.value("modal",false);
        p.scene=data.value("scene",std::string{});
        if(!p.scene.empty() && (p.modal || !p.scene.starts_with("scene/") || p.scene.size()>128))
            throw std::invalid_argument("Invalid UI scene context");
        if(p.id.empty() || p.id.size()>64 || p.title.size()>256 || !identities.insert(p.owner+"/"+p.id).second)throw std::invalid_argument("invalid UI identity");
        const auto& entries=data.at("controls");if(!entries.is_array() || entries.empty() || entries.size()>32)throw std::invalid_argument("invalid UI controls");
        auto& policy=placement.emplace_back();
        policy.movable=key.starts_with("ui/panels/") && p.scene.empty() && !p.modal;
        std::set<std::string> ids;
        for(const auto& e:entries){
            if(!e.is_object() || e.value("type",std::string{})!="button")throw std::invalid_argument("unsupported UI control");
            Control c;c.id=e.at("id").get<std::string>();c.text=e.at("text").get<std::string>();c.handler=e.at("action").get<std::string>();
            if(e.contains("bindings")){
                const auto& values=e.at("bindings");if(!values.is_array() || values.size()>4)throw std::invalid_argument("invalid UI bindings");
                for(const auto& value:values){const auto binding=value.get<std::string>();
                    auto token=binding;
                    if(binding.starts_with("press:") && IsPressKey(std::string_view(binding).substr(6)))
                        token="key:"+binding.substr(6);
                    else if(binding!="key:F6" && binding!="key:F7" && binding!="pad:X" && binding!="pad:Y")
                        throw std::invalid_argument("unsupported UI binding: "+binding);
                    const auto who=p.owner+"/"+p.id+"/"+c.id;
                    const auto [pos,ok]=bindings.emplace(token,who);
                    if(!ok)throw std::invalid_argument("conflicting UI binding "+token+": "+pos->second+
                        " and "+who+"; rebind or disable one panel");
                    c.bindings.push_back(binding);}
            }
            if(e.contains("value")){
                const auto& v=e.at("value");
                if(!v.is_number_integer() || (v.is_number_unsigned() ? v.get<std::uint64_t>()>INT32_MAX :
                   (v.get<std::int64_t>()<INT32_MIN || v.get<std::int64_t>()>INT32_MAX)))
                    throw std::invalid_argument("UI action payload must be i32");
                c.value=v.get<std::int32_t>();
            }
            if(c.text.empty() || c.text.find('\0')!=std::string::npos)throw std::invalid_argument("invalid UI text");
            c.x=e.at("x").get<float>();c.y=e.at("y").get<float>();c.width=e.at("width").get<float>();c.height=e.at("height").get<float>();
            // Resolve anchors once, before collision detection. Rendering,
            // hit testing and MCP therefore consume identical rectangles.
            float margin=0;
            if(e.contains("anchor")){
                const auto side=e.at("anchor").get<std::string>();
                if(side!="tl" && side!="tr" && side!="bl" && side!="br")
                    throw std::invalid_argument("invalid panel anchor");
                margin=data.value("safeInset",0.f);
                if(!(margin>=0 && margin<=200) || c.x<0 || c.y<0)
                    throw std::invalid_argument("invalid panel safe inset");
                c.x=side[1]=='r'?800-margin-c.x-c.width:margin+c.x;
                c.y=side[0]=='b'?600-margin-c.y-c.height:margin+c.y;
                if(c.x<margin || c.y<margin || c.x+c.width>800-margin || c.y+c.height>600-margin)
                    throw std::invalid_argument("button outside safe area");
            }
            if(c.id.empty()||c.handler.empty()||c.id.size()>64||c.handler.size()>128||c.text.size()>256||!ids.insert(c.id).second ||
                !std::isfinite(c.x)||!std::isfinite(c.y)||!std::isfinite(c.width)||!std::isfinite(c.height)||
                c.x<0||c.y<0||c.width<48||c.height<40||c.x+c.width>800||c.y+c.height>600)throw std::invalid_argument("invalid UI geometry or action");
            if(c.x<798 && c.x+c.width>680 && c.y<48 && c.y+c.height>8)throw std::invalid_argument("UI overlaps reserved toggle");
            for(const auto& prior:p.controls)if(layout::Overlap(c,prior))
                throw std::invalid_argument("overlapping UI controls: "+layout::Name(p,prior)+" and "+layout::Name(p,c));
            policy.margins.push_back(margin);
            p.controls.push_back(std::move(c));
        }
        if(data.contains("osd")){
            const auto& meters=data.at("osd");
            if(!meters.is_object() || meters.empty())throw std::invalid_argument("expected OSD action map");
            for(const auto& [handler,spec]:meters.items()){
                if(std::none_of(p.controls.begin(),p.controls.end(),[&](const Control& c){return c.handler==handler;}))
                    throw std::invalid_argument("OSD has no matching control: "+handler);
                if(!feedback.emplace(std::pair{p.owner,handler},ReadMeter(spec)).second)
                    throw std::invalid_argument("conflicting OSD for "+p.owner+"/"+handler);
            }
        }
        const auto index=panels.size();for(std::size_t i=0;i<p.controls.size();++i)controls.emplace_back(index,i);
        panels.push_back(std::move(p));
    }
    layout::Resolve(panels,placement);
    panels_=std::move(panels);controls_=std::move(controls);Cancel();focus_=0;
    return feedback;
}
void System::SetVisible(bool value){if(visible_!=value)Cancel();visible_=value;}
void System::Cancel()noexcept{pressed_=shortcutPressed_=-1;}
bool System::Pointer(float x,float y,bool down,bool up,const Action& action){
    if(!visible_)return false;int hit=-1;
    for(std::size_t i=0;i<controls_.size();++i){const auto [p,c]=controls_[i];const auto& b=panels_[p].controls[c];
        if(Label(panels_[p],b) && x>=b.x && x<b.x+b.width && y>=b.y && y<b.y+b.height){hit=int(i);break;}}
    if(down && hit>=0){focus_=pressed_=hit;return true;}
    if(up && pressed_>=0){const auto pressed=pressed_;pressed_=-1;if(hit==pressed){const auto [p,c]=controls_[pressed];const auto& b=panels_[p].controls[c];action(panels_[p].owner,b.handler,b.value);}return true;}
    return pressed_>=0 || std::any_of(panels_.begin(),panels_.end(),[](const auto& p){return p.modal;});
}
bool System::Navigate(int direction){if(!visible_||controls_.empty())return false;for(std::size_t i=0;i<controls_.size();++i){
    focus_=(focus_+(direction<0?-1:1)+int(controls_.size()))%int(controls_.size());
    const auto [p,c]=controls_[focus_];if(Label(panels_[p],panels_[p].controls[c]))return true;
}return false;}
bool System::Activate(bool down,bool up,const Action& action){if(!visible_||controls_.empty())return false;if(down){const auto [p,c]=controls_[focus_];if(!Label(panels_[p],panels_[p].controls[c])&&!Navigate(1))return false;pressed_=focus_;}
    if(up && pressed_>=0){auto pressed=pressed_;pressed_=-1;if(pressed==focus_){const auto [p,c]=controls_[pressed];const auto& b=panels_[p].controls[c];if(Label(panels_[p],b))action(panels_[p].owner,b.handler,b.value);}}return true;}
bool System::Shortcut(std::string_view binding,bool down,bool up,const Action& action){
    if(!visible_)return false;
    for(std::size_t i=0;i<controls_.size();++i){const auto [p,c]=controls_[i];const auto& b=panels_[p].controls[c];
        if(!Label(panels_[p],b))continue;
        if(std::find(b.bindings.begin(),b.bindings.end(),binding)==b.bindings.end())continue;
        if(down)shortcutPressed_=int(i);
        if(up && shortcutPressed_==int(i)){shortcutPressed_=-1;action(panels_[p].owner,b.handler,b.value);}
        return true;
    }
    return false;
}
bool System::Escape(){if(!visible_)return false;SetVisible(false);return true;}
}
