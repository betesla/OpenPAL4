#pragma once
#include "core/session/text_sampling.h"
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <set>
#include <string_view>

namespace pal4::mods::presentation_files {
using Data=nlohmann::json;
constexpr const char* fonts="presentation/typefaces";
constexpr const char* skip="presentation/skip";
struct SkipPolicy {
    std::string key,button,message,yes,no,stop,set,image;
    unsigned steps{};
};
inline void require(bool condition,const char* message){if(!condition)throw std::invalid_argument(message);}
inline SkipPolicy ParseSkip(const Data& doc){
    require(doc.is_object()&&doc.size()==8u+doc.contains("panel")&&doc.at("format")==1,"invalid presentation skip format");
    SkipPolicy p;
    auto label=[&](const char* key,std::size_t n){
        auto s=doc.at(key).get<std::string>();
        require(!s.empty()&&s.size()<=n&&s.find_first_of("\r\n\t<>")==s.npos&&s.find('\0')==s.npos,"invalid skip label");
        return s;
    };
    p.key=label("key",16);
    require(p.key=="Escape"||p.key=="Tab"||(p.key.size()==1&&p.key[0]>='A'&&p.key[0]<='Z'),"invalid skip key");
    p.button=label("button",18);
    p.message=label("message",84);
    p.yes=label("yes",24);
    p.no=label("no",24);
    p.stop=label("stop",18);
    if(doc.contains("panel")){
        const auto& pair=doc.at("panel");
        require(pair.is_array()&&pair.size()==2,"invalid panel");
        for(auto& v:pair){
            const auto value=v.get<std::string>();
            require(!value.empty()&&value.size()<=64&&value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==value.npos,"unsafe panel key");
        }
        p.set=pair.at(0).get<std::string>();p.image=pair.at(1).get<std::string>();
    }
    const auto& steps=doc.at("steps");
    require(steps.is_number_integer()&&steps>=2&&steps<=48,"invalid simulation batch");
    p.steps=steps.get<unsigned>();
    return p;
}
inline float Scale(std::string_view text){
    require(!text.empty()&&text.size()<=8&&text.front()>='1'&&text.front()<='4'&&
            (text.size()==1||(text.size()>=3&&text[1]=='.')),"expected font scale 1..4");
    unsigned n=text.front()-'0',d=1;
    for(std::size_t k=2;k<text.size();++k){
        require(text[k]>='0'&&text[k]<='9',"invalid font scale");
        n=n*10+text[k]-'0';d*=10;
    }
    require(n<=4*d,"font scale too large");
    return float(n)/float(d);
}
inline portable::text::Faces ParseFonts(const Data& doc,const Data& settings){
    require(doc.size()==2&&doc.at("format")==1,"invalid font policy");
    const auto& names=doc.at("faces");
    require(names.is_object()&&!names.empty()&&names.size()<=16,"invalid face count");
    portable::text::Faces result;
    for(auto& [family,row]:names.items()){
        require(!family.empty()&&family.size()<=64&&family.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")==family.npos&&
                row.is_object()&&row.size()==2,"invalid logical font family");
        auto& face=result[family];
        face.scale=Scale(settings.at(row.at("scale").get<std::string>()).get<std::string>());
        auto file=settings.at(row.at("file").get<std::string>()).get<std::string>();
        if(file.empty())continue;
        require(file.size()<=100&&file.front()!='.'&&file.find("..")==file.npos&&
                file.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_.")==file.npos&&
                (file.ends_with(".ttf")||file.ends_with(".ttc")||file.ends_with(".otf")),"invalid font member, use a mounted ui-fonts alias");
        face.file="ui-fonts/"+file;
    }
    return result;
}
}
