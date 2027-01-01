#pragma once
#include "mods.h"
#include "core/extensions/presentation/pack.h"
#include <set>
#include <tuple>

namespace pal4::mods {
namespace presentation_docs {
namespace pp=pal4::presentation::pack;
inline bool accepts(std::string_view key){
    return key.starts_with("ui/layers/") || key.starts_with("ui/layout/") ||
           key.starts_with("media/voices/") || key.starts_with("media/movie/");
}
inline void require(bool ok,const char* why){if(!ok)throw std::invalid_argument(why);}
inline void fields(const Json& doc,std::initializer_list<std::string_view> names){
    require(doc.is_object(),"Expected object");
    for(const auto& e:doc.items())
        require(std::find(names.begin(),names.end(),e.key())!=names.end(),"Unexpected presentation field");
}
inline std::string text(const Json& s,std::size_t max){
    const auto& v=s.get_ref<const std::string&>();
    require(!v.empty() && v.size()<=max && v.find('\0')==v.npos,"Invalid or empty text");
    return v;
}
inline std::string token(const Json& s){
    auto v=text(s,120);
    require(v.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789.-")==v.npos &&
            v.front()!='.' && v.find("..")==v.npos,"Expected safe local identifier");
    return v;
}
inline int number(const Json& n,int low,int high){
    require(n.is_number_integer() && n>=low && n<=high,"Integer out of bounds");
    return n.get<int>();
}
inline std::string color(const Json& raw){
    const auto c=text(raw,9);
    require((c.size()==7 || c.size()==9) && c[0]=='#' && c.find_first_not_of("0123456789abcdefABCDEF",1)==c.npos,
            "Expected #RRGGBB or #RRGGBBAA");
    return c;
}
inline std::array<int,4> rect(const Json& r,bool layer){
    require(r.is_array() && r.size()==4,"Expected layout rectangle");
    const auto x=number(r[0],layer?0:-4096,4096),y=number(r[1],layer?0:-4096,4096);
    const auto w=number(r[2],1,4096),h=number(r[3],1,4096);
    require(!layer || (x+w<=800 && y+h<=600),"Layer outside authoring surface");
    return {x,y,w,h};
}
struct Builder {
    pp::Pack data;
    std::size_t bytes{},count{};
    std::set<std::pair<std::string,std::string>> selectors;
    std::set<std::tuple<std::string,std::string,int>> priorities;
    template<class RequireAsset,class RequireAction>
    void add(const std::string& key,const std::string& owner,const Json& doc,
             RequireAsset asset,RequireAction action){
        require(doc.at("format")==1 && doc.at("format").is_number_integer(),"Expected format 1");
        auto suffix=token(key.substr(key.rfind('/')+1));
        require(key.find('/',key.find('/')+1)==key.rfind('/'),"Invalid presentation namespace");
        require(++count<=512 && (bytes+=doc.dump().size())<=16u*1024*1024,"Presentation catalog budget exceeded");
        if(key.starts_with("media/voices/")){
            fields(doc,{"format","priority","lines","finish","dedupMs"});
            const auto priority=doc.contains("priority")?number(doc.at("priority"),-1000,1000):0;
            const auto cooldown=doc.contains("dedupMs")?number(doc.at("dedupMs"),0,10000):800;
            const auto& lines=doc.at("lines");
            require(lines.is_array() && !lines.empty() && lines.size()<=8192 && priorities.size()+lines.size()<=32768,"Voice table budget");
            for(const auto& row:lines){
                fields(row,{"text","voice","speaker","character","previous","silence"});
                auto words=pp::normalize(text(row.at("text"),4096));
                require(!words.empty(),"Empty voice text");
                const auto who=row.contains("speaker")?text(row.at("speaker"),128):std::string{};
                if(row.contains("character") || row.contains("previous")){
                    require(who.empty(),"Use either a portrait or a caption condition");
                    const auto name=row.contains("character")?pp::normalize(text(row.at("character"),128)):std::string{};
                    const auto prev=row.contains("previous")?pp::normalize(text(row.at("previous"),4096)):std::string{};
                    require((!row.contains("character") || !name.empty()) && (!row.contains("previous") || !prev.empty()),
                            "Empty dialogue condition");
                    words=pp::Caption{name,words}.key(prev);
                }
                const bool silent=row.contains("silence");
                require(silent!=row.contains("voice") && (!silent || row.at("silence")==true),
                        "Expected exactly one voice clip or explicit silence");
                const auto id=silent?std::string{}:token(row.at("voice"));
                require(id.find('.')==id.npos && pp::fold(id)==id,"Invalid voice id");
                if(!silent)asset("palsound/"+id+".mp3");
                require(priorities.emplace(words,who,priority).second,"Ambiguous voice priority");
                auto& table=data.voices[{words,who}];
                if(table.owner.empty() || table.priority<priority)table={owner,id,priority,doc.value("finish",true),unsigned(cooldown)};
            }
        }else if(key.starts_with("media/movie/")){
            fields(doc,{"format","sources"});
            const auto& sources=doc.at("sources");
            require(suffix.ends_with(".bik") && pp::fold(suffix)==suffix && sources.is_array() &&
                !sources.empty() && sources.size()<=4,"Expected stock movie id and one to four alternatives");
            for(const auto& row:sources){
                fields(row,{"codec","member"});
                const auto member=text(row.at("member"),180),codec=token(row.at("codec"));
                require(member.starts_with("movies/") && pp::fold(member)==member &&
                    ((codec=="mp4" && member.ends_with(".mp4")) || (codec=="bink" && member.ends_with(".bik"))),
                    "Unsupported movie descriptor");
                token(member.substr(7));asset(member);
                data.movies[suffix].push_back({member,codec});
            }
        }else if(key.starts_with("ui/layers/")){
            fields(doc,{"format","z","controls"});
            const auto& controls=doc.at("controls");
            require(data.layers.size()<16 && controls.is_array() && !controls.empty() && controls.size()<=32,"Layer budget");
            auto& layer=data.layers.emplace_back();layer.owner=owner;layer.key=key;
            layer.z=number(doc.at("z"),0,255);
            std::set<std::string> ids;
            for(const auto& row:controls){
                fields(row,{"id","text","action","toggle","value","rect","fontSize","color","background"});
                auto& item=layer.controls.emplace_back();item.id=token(row.at("id"));
                require(ids.insert(item.id).second,"Duplicate control id");
                item.text=text(row.at("text"),512);
                item.rect=rect(row.at("rect"),true);
                item.font=row.contains("fontSize")?number(row.at("fontSize"),8,72):16;
                item.fg=row.contains("color")?color(row.at("color")):"#ffffff";
                item.bg=row.contains("background")?color(row.at("background")):"#00000000";
                if(row.contains("toggle")){
                    item.toggle="ui/layout/"+token(row.at("toggle"));
                    require(!row.contains("action"),"Choose action or toggle");
                }
                if(row.contains("action")){
                    item.action=token(row.at("action"));action(item.action);
                    if(row.contains("value"))item.value=number(row.at("value"),INT32_MIN,INT32_MAX);
                }else require(!row.contains("value"),"Missing event handler");
            }
        }else{
            require(key.starts_with("ui/layout/"),"Unknown presentation resource");
            fields(doc,{"format","document","edits","enabled"});
            data.enabled[key]=doc.value("enabled",true);
            const auto document=pp::fold(token(doc.at("document")));
            const auto& edits=doc.at("edits");
            require(document.ends_with(".rml") && edits.is_array() && !edits.empty() && edits.size()<=256 &&
                data.layouts.size()+edits.size()<=4096,"Layout budget");
            for(const auto& edit:edits){
                fields(edit,{"control","rect","color","background","fontSize","hidden"});
                auto& style=data.layouts.emplace_back();
                style.key=key;style.document=document;style.selector=text(edit.at("control"),160);
                require(selectors.emplace(document,style.selector).second,"Ambiguous layout selector");
                auto& props=style.properties;
                if(edit.contains("rect")){
                    const auto box=rect(edit.at("rect"),false);
                    unsigned i=0;
                    for(const char* name:{"left","top","width","height"})props[name]=std::to_string(box[i++])+"dp";
                }
                if(edit.contains("color"))props["color"]=color(edit.at("color"));
                if(edit.contains("background"))props["background-color"]=color(edit.at("background"));
                if(edit.contains("fontSize"))props["font-size"]=std::to_string(number(edit.at("fontSize"),8,96))+"dp";
                if(edit.contains("hidden") && edit.at("hidden").get<bool>())props["visibility"]="hidden";
                require(!props.empty(),"Empty layout edit");
            }
        }
    }
};
}
inline void ValidatePresentationPack(const Json& lock,const Library& library){
    presentation_docs::Builder builder;
    const auto& resources=lock.at("resources");
    for(const auto& [key,who]:resources.items()){
        if(!presentation_docs::accepts(key))continue;
        const auto owner=who.get<std::string>();
        try{
            const auto& p=library.at(owner);
            if(p.verified_signer.empty() || p.manifest.at("digest")!=lock.at("packages").at(owner).at("digest"))
                throw std::invalid_argument("Unsigned or stale presentation");
            const auto& input=p.files.at(p.manifest.at("resources").at(key).get<std::string>());
            builder.add(key,owner,parse_json(input,key),[&](const std::string& member){
                const auto local="vfs/"+member,remote="stream/"+member;
                if(resources.contains(local)==resources.contains(remote) || resources.at(resources.contains(local)?local:remote)!=owner)
                    throw std::invalid_argument("Missing or foreign media resource: "+member);
            },[&](const std::string& method){
                const auto& enabled=lock.at("providers").at("ui.actions");
                const auto& declared=p.manifest.at("provides").at("ui.actions").at("methods");
                if(!matches(p.manifest.at("provides").at("ui.actions").at("version").get<std::string>(),"^1.0.0") ||
                   std::find(enabled.begin(),enabled.end(),owner)==enabled.end() ||
                   std::find(declared.begin(),declared.end(),method)==declared.end())
                    throw std::invalid_argument("Unpublished UI action");
            });
        }catch(const std::exception& e){fail("presentation.invalid",owner,key,e.what());}
    }
    for(const auto& layer:builder.data.layers)
        for(const auto& item:layer.controls)
            if(!item.toggle.empty() && (!resources.contains(item.toggle) || resources.at(item.toggle)!=layer.owner))
                fail("presentation.invalid",layer.owner,layer.key,"Layout toggle requires a selected same-owner document");
}
}
