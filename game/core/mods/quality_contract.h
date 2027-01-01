#pragma once
#include "core/session/quality_policy.h"
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <set>

namespace pal4::mods::quality {
using Json=nlohmann::json;
using Policy=portable::quality::Policy;
inline void require(bool ok){if(!ok)throw std::invalid_argument("invalid quality policy");}
inline unsigned level(const std::string& v,bool af){
    if(v=="off")return 1;
    if(v=="2x")return 2;
    if(v=="4x")return 4;
    if(v=="8x")return 8;
    if(af&&v=="16x")return 16;
    throw std::invalid_argument("unsupported sampling level");
}
inline float scale(const std::string& s,int maximum){
    require(!s.empty() && s.size()<=8 && s.front()>='1' && s.front()<='9' &&
            (s.size()==1 || (s.size()>=3 && s[1]=='.')));
    int value=s.front()-'0', divisor=1;
    for(std::size_t i=2;i<s.size();++i){
        require(s[i]>='0'&&s[i]<='9');
        value=value*10+(s[i]-'0');
        divisor*=10;
    }
    require(value<=maximum*divisor);
    return float(value)/float(divisor);
}
inline std::array<int,4> rect(const Json& a){
    require(a.is_array()&&a.size()==4);
    for(auto& n:a)require(n.is_number_integer()&&n>=0&&n<=4096);
    auto v=a.get<std::array<int,4>>();
    require(v[2]>0&&v[3]>0&&v[0]+v[2]<=4096&&v[1]+v[3]<=4096);
    return v;
}
inline void parse(Policy& p,std::string_view key,const Json& doc,const Json& settings,
                  const std::string& owner,const Json& resources){
    require(doc.is_object()&&doc.at("format").is_number_integer()&&doc.at("format")==1);
    auto setting=[&](const char* field){
        return settings.at(doc.at(field).get<std::string>()).get<std::string>();
    };
    if(key=="render/quality/output"){
        require(doc.size()==4&&!resources.contains("render/display"));
        require(doc.at("samples")!=doc.at("filter") && doc.at("filter")!=doc.at("video") && doc.at("samples")!=doc.at("video"));
        p.samples=level(setting("samples"),false);
        p.filter=level(setting("filter"),true);
        const auto video=setting("video");
        require(video=="fit"||video=="fill_width_crop");
        p.crop=video!="fit";
    }else if(key=="render/quality/distance"){
        require(doc.size()==3&&doc.at("objects")!=doc.at("far"));
        p.object=scale(setting("objects"),6);
        p.farScale=scale(setting("far"),3);
    }else if(key=="render/quality/viewport"){
        auto& view=p.viewport;
        const auto& pages=doc.at("pages");
        const auto& images=doc.at("images");
        require(doc.size()==5u+doc.contains("nearest")&&images.is_array()&&images.size()<=4096);
        view.responsive=doc.at("aspect")=="responsive";
        require(view.responsive||doc.at("aspect")=="wide"||doc.at("aspect")=="16:9");
        view.exact=doc.at("aspect")=="16:9";
        if(doc.contains("nearest"))view.nearest=settings.at(doc.at("nearest").get<std::string>()).get<bool>();
        for(std::size_t i=0;i<images.size();++i){
            const auto& row=images[i];
            require(row.is_array()&&row.size()==2);
            const auto path=row[0].get<std::string>();
            require(path.starts_with("ui-atlas/"+owner+"/")&&path.ends_with(".png")&&path.size()<=180&&
                    ((resources.contains("stream/"+path)&&resources.at("stream/"+path)==owner)||
                     (resources.contains("vfs/"+path)&&resources.at("vfs/"+path)==owner)));
            const auto crop=rect(row[1]);
            require(crop[2]*crop[3]<=8*1024*1024);
            const std::string src="imagesets/view_"+std::to_string(i)+".png";
            require(view.tiles.emplace(src,portable::quality::Tile{path,crop}).second);
        }
        require(pages.is_object()&&!pages.empty()&&pages.size()<=256&&doc.at("units")==600);
        std::size_t count=0;
        for(auto& [page,entries]:pages.items()){
            require(!page.empty()&&page.size()<=128&&page.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")==page.npos&&
                    entries.is_array()&&!entries.empty());
            auto& rules=view.pages[page];
            std::set<std::string> unique;
            for(const auto& entry:entries){
                require(++count<=4096&&entry.is_array()&&(entry.size()==4||
                        (view.responsive&&entry.size()==5)));
                auto& rule=rules.emplace_back();
                rule.name=entry[0].get<std::string>();
                rule.under=entry[1].get<std::string>();
                require(!rule.name.empty()&&rule.name.size()<=128&&rule.under.size()<=128&&rule.name!=rule.under&&unique.insert(rule.name).second);
                if(view.responsive){
                    const auto take=[&](const Json& values){
                        require(values.is_array()&&values.size()==16);
                        auto& points=rule.responsive.emplace_back().points;
                        for(unsigned i=0;i<16;++i){
                            const auto& n=values[i];
                            require(n.is_number()&&n>=(i%4<2?-16384:0)&&n<=16384);
                            points[i]=n.get<float>();
                        }
                    };
                    take(entry[2]);
                    if(entry.size()==5){
                        require(!rule.under.empty());
                        take(entry[4]);
                    }
                }else{
                    require(entry[2].is_array()&&entry[2].size()==6);
                    for(unsigned i=0;i<6;++i){
                        const auto bound=i<4?8192:8;
                        const auto& v=entry[2][i];
                        require(v.is_number()&&v>=-bound&&v<=bound);
                        rule.box[i]=v.get<float>();
                    }
                    require(rule.box[2]>=0&&rule.box[3]>=0);
                }
                require(entry[3].is_object());
                for(auto& [state,index]:entry[3].items()){
                    require((state=="normal"||state=="hover"||state=="pressed"||state=="disabled"||state=="selected")&&
                            index.is_number_integer()&&index>=0&&index<images.size());
                    rule.skins[state]="pal4-ui:imagesets/view_"+std::to_string(index.get<unsigned>())+".png?0,0,1,1,0";
                }
                if(!rule.under.empty())require(rule.skins.size()==1&&rule.skins.contains("normal"));
            }
        }
    }else{
        require(key=="render/quality/atlas"&&doc.size()==2);
        const auto& items=doc.at("items");
        require(items.is_array()&&!items.empty()&&items.size()<=4096);
        for(const auto& row:items){
            require(row.is_array()&&row.size()==4);
            auto src=row.at(0).get<std::string>(),path=row.at(2).get<std::string>();
            require(src.starts_with("imagesets/")&&src.ends_with(".png")&&src.size()<=128&&
                    src.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_./-")==src.npos&&src.find("..")==src.npos);
            require(path.starts_with("ui-atlas/"+owner+"/")&&path.ends_with(".png")&&path.size()<=180&&
                    ((resources.contains("stream/"+path)&&resources.at("stream/"+path)==owner)||
                     (resources.contains("vfs/"+path)&&resources.at("vfs/"+path)==owner)));
            const auto crop=rect(row.at(1)),replacement=rect(row.at(3));
            require(replacement[2]*replacement[3]<=8*1024*1024);
            require(p.tiles.emplace(std::make_pair(src,crop),portable::quality::Tile{path,replacement}).second);
        }
    }
}
}
