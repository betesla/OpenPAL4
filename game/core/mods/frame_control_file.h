#pragma once
#include "core/mods/frame_controls.h"
#include <nlohmann/json.hpp>
#include <sstream>

namespace pal4::mods::controls {
inline constexpr std::string_view prefix="presentation/controls/";
using Document=nlohmann::json;
inline void Check(bool ok,const std::string& why){if(!ok)throw std::invalid_argument(why);}
inline void Fields(const Document& obj,std::initializer_list<std::string_view> allowed){
    Check(obj.is_object(),"expected frame control object");
    for(const auto& [key,_]:obj.items())
        Check(std::find(allowed.begin(),allowed.end(),key)!=allowed.end(),"unknown control field "+key);
}
inline std::string Token(const Document& v){
    const auto s=v.get<std::string>();
    Check(!s.empty() && s.size()<=64 &&
        s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")==s.npos,
        "expected frame control id");
    return s;
}
inline Rule ParseRule(const Document& a,const std::string& owner,const Document& settings){
    Fields(a,{"id","key","setting","flipShift","effect","keep","target","touch","codec","codecSetting","quality","source","condition"});
    Rule r;
    r.owner=owner;
    if(a.contains("condition")){Check(Token(a.at("condition"))=="camera-active","unknown control condition");r.cameraActive=true;}
    r.id=Token(a.at("id"));
    auto chord=ParseChord(a.at("key").get<std::string>());
    Check(chord.has_value(),"invalid default key: "+r.name());
    if(a.contains("setting")){
        const auto name=Token(a.at("setting"));
        Check(settings.contains(owner) && settings.at(owner).contains(name),"missing string setting "+owner+"."+name);
        const auto user=ParseChord(settings.at(owner).at(name).get<std::string>());
        if(user)chord=user;
    }
    if(a.value("flipShift",false))chord->modifiers^=Shift;
    r.binding=*chord;
    const auto effect=Token(a.at("effect"));
    if(effect=="visibility"){
        r.effect=Effect::Visibility;
        r.hide=all;
        if(a.contains("keep")){
            const auto& keep=a.at("keep");
            Check(keep.is_array() && keep.size()<=5,"expected keep list");
            for(const auto& item:keep){
                const auto name=Token(item);
                if(name=="commands")r.hide&=~bit(Layer::CombatCommands);
                else if(name=="selection")r.hide&=~bit(Layer::CombatSelection);
                else if(name=="menuPointer")r.hide&=~bit(Layer::MenuPointer);
                else if(name=="values")r.hide&=~bit(Layer::CombatValues);
                else if(name=="results")r.hide&=~bit(Layer::Results);
                else throw std::invalid_argument("unknown retained layer: "+name);
            }
        }
    }else if(effect=="capture"){
        r.effect=Effect::Capture;
        std::string codec=a.value("codec","png");
        if(a.contains("codecSetting")){
            const auto name=Token(a.at("codecSetting"));
            const auto& value=settings.at(owner).at(name);
            Check(value.is_string(),"expected string codec: "+r.name());
            codec=value.get<std::string>();
        }
        for(auto& c:codec)if(c>='A' && c<='Z')c=char(c-'A'+'a');
        if(codec=="png")r.shot.codec=Codec::Png;
        else if(codec=="jpg" || codec=="jpeg")r.shot.codec=Codec::Jpeg;
        else if(codec=="bmp")r.shot.codec=Codec::Bmp;
        else throw std::invalid_argument("expected png, jpg or bmp: "+r.name());
        if(a.contains("source")){
            const auto source=Token(a.at("source"));
            Check(source=="scene" || source=="presented","invalid capture source");
            r.shot.cleanScene=source=="scene";
        }
        if(a.contains("quality")){
            const auto& q=a.at("quality");
            Check(q.is_number_integer() && q>=1 && q<=100,"expected JPEG quality 1..100");
            r.shot.quality=q.get<int>();
        }
    }else if(effect=="clock")r.effect=Effect::Clock;
    else if(effect=="step"){r.effect=Effect::Step;r.target=Token(a.at("target"));}
    else throw std::invalid_argument("unknown frame control effect: "+effect);
    Check(!a.contains("keep") || r.effect==Effect::Visibility,"keep requires visibility");
    Check(!a.contains("target") || r.effect==Effect::Step,"target requires step");
    Check(r.effect==Effect::Capture || (!a.contains("source") && !a.contains("codec") && !a.contains("codecSetting") &&
          !a.contains("quality")),"codec options require capture");
    if(a.contains("touch")){
        const auto& p=a.at("touch");Fields(p,{"x","y","width","height","label"});
        auto coordinate=[&](const char* k,int lo,int hi){
            const auto& v=p.at(k);
            Check(v.is_number_integer() && v>=lo && v<=hi,"invalid touch geometry: "+r.name());
            return v.get<int>();
        };
        Pad b{coordinate("x",0,800),coordinate("y",0,600),coordinate("width",40,800),
              coordinate("height",40,600),p.at("label").get<std::string>()};
        Check(b.x+b.w<=800 && b.y+b.h<=600 && !b.label.empty() && b.label.size()<=48 &&
              std::none_of(b.label.begin(),b.label.end(),[](unsigned char c){return c<32;}),
              "invalid touch control: "+r.name());
        r.touch=std::move(b);
    }
    return r;
}

// Shared by installation and the live player. All reads are through the
// authenticated lock; validate conflicts against the selected providers only.
template<class Reader> Gates Read(const Document& lock,Reader read){
    const auto& resources=lock.at("resources");
    std::vector<Rule> rules;
    for(const auto& [key,id]:resources.items()){
        if(!key.starts_with(prefix))continue;
        const auto owner=id.get<std::string>();
        const std::string text=read(key,owner);
        Check(key.size()>prefix.size() && text.size()<=16384,"frame control document too large or missing key");
        const Document doc=Document::parse(text);
        Fields(doc,{"format","actions"});
        const auto& actions=doc.at("actions");
        Check(doc.at("format").is_number_integer() && doc.at("format")==1 && actions.is_array() && !actions.empty()
              && actions.size()+rules.size()<=64,"invalid frame control version or count");
        for(const auto& a:actions)rules.push_back(ParseRule(a,owner,lock.at("settings")));
    }
    if(rules.empty())return {};
    Gates result(std::move(rules));
    auto reserved=[&](std::string_view name,const std::string& by,bool allModifiers=false){
        auto key=ParseChord(name);
        if(!key)return;
        for(std::size_t i=0;i<result.size();++i){
            const auto& r=result.rule(i);
            if(r.binding==*key || (allModifiers && r.binding.key==key->key))
                throw std::invalid_argument("conflicting chord "+r.binding.text()+": "+by+" and "+r.name()+
                    "; rebind the control in profile settings");
        }
    };
    reserved("Ctrl+F10","player");
    reserved("Ctrl+U","panel focus");
    reserved("Escape","cancel",true);
    for(const auto& [key,id]:resources.items()){
        if(key!="interaction/combat" && key!="combat/formation-control" && !key.starts_with("combat/rate/") &&
           !key.starts_with("ui/panels/") && key!="presentation/story-clock" && key!="presentation/services")continue;
        const auto owner=id.get<std::string>();
        const std::string bytes=read(key,owner);
        const auto by=owner+" ("+key+")";
        if(key.starts_with("presentation/")){
            std::istringstream lines(bytes);std::string line;
            while(std::getline(lines,line)){
                if(line.ends_with('\r'))line.pop_back();
                if(line.starts_with("key="))reserved(line.substr(4),by);
                if(line.starts_with("bind=")){
                    std::istringstream parts(line.substr(5));std::string domain,binding;
                    if(parts>>domain>>binding && domain!="movie")reserved(binding,by);
                }
            }
            continue;
        }
        const Document doc=Document::parse(bytes);
        if(key=="interaction/combat")reserved(doc.at("binding").get<std::string>(),by,true);
        else if(key=="combat/formation-control")reserved(doc.at("keyboard").get<std::string>(),by);
        else if(key.starts_with("combat/rate/")){
            for(auto field:{"next","previous"})if(doc.contains(field))
                for(const auto& binding:doc.at(field))reserved(binding.template get<std::string>(),by);
        }else for(const auto& button:doc.at("controls"))if(button.contains("bindings"))
            for(const auto& binding:button.at("bindings")){
                const auto name=binding.template get<std::string>();
                if(name.starts_with("key:") || name.starts_with("press:"))
                    reserved(name.substr(name.find(':')+1),by,true);
            }
    }
    return result;
}
} // namespace pal4::mods::controls
