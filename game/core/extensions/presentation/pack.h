#pragma once
// Immutable signed projections, published on the SDL thread. No package
// loader, RML or VM dependency in ordinary dialog / movie builds.
#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::presentation::pack {
inline std::string fold(std::string text){
    for(char& c:text)if(c>='A' && c<='Z')c+=32;
    return text;
}
inline std::string normalize(std::string_view text){
    std::string words;
    bool space=false;
    for(char ch:text){
        if(ch==' ' || ch=='\t' || ch=='\n' || ch=='\r'){space=!words.empty();continue;}
        if(space)words+=' ';
        words+=ch;space=false;
    }
    return words;
}
// A spoken line has a displayed name as well as a portrait asset. These
// need not agree. Context keys are disjoint from legacy text (no embedded NULs).
struct Caption {
    std::string name,words;
    static Caption split(std::string_view raw){
        const auto at=raw.find("：");
        if(at==raw.npos || at>128 || !at)return {{},normalize(raw)};
        return {normalize(raw.substr(0,at)),normalize(raw.substr(at+sizeof("：")-1))};
    }
    std::string key(std::string_view prior) const{
        std::string out(1,'\0');out+=name;out+='\0';out+=words;out+='\0';out+=prior;
        return out;
    }
};
struct Voice {
    std::string owner,id;
    int priority{};
    bool finish{};
    unsigned cooldown{};
};
struct Source {std::string member,codec;};
struct Control {
    std::string id,text,action,fg,bg,toggle;
    std::array<int,4> rect{};
    int value{},font{};
};
struct Layer {
    std::string owner,key;
    int z{};
    std::vector<Control> controls;
};
struct Style {
    std::string document,selector,key;
    std::map<std::string,std::string> properties;
};
struct Pack {
    std::uint64_t revision{};
    std::vector<Style> layouts;
    std::map<std::string,bool> enabled;
    std::vector<Layer> layers;
    std::map<std::pair<std::string,std::string>,Voice> voices;
    std::map<std::string,std::vector<Source>> movies;
    const Voice* resolveDialogue(std::string_view text,std::string_view speaker,std::string_view previous)const{
        auto caption=Caption::split(text);
        if(!caption.words.empty()){
            for(unsigned scope=0;scope<2;++scope){
                if(!previous.empty()){
                    auto hit=voices.find({caption.key(previous),{}});
                    if(hit!=voices.end())return &hit->second;
                }
                auto hit=voices.find({caption.key({}),{}});
                if(hit!=voices.end())return &hit->second;
                if(caption.name.empty())break;
                caption.name.clear();
            }
        }
        return resolve(text,speaker);
    }
    const Voice* resolve(std::string_view text,std::string_view speaker)const{
        const auto key=normalize(text);
        auto i=voices.find({key,std::string(speaker)});
        if(i==voices.end())i=voices.find({key,{}});
        return i==voices.end()?nullptr:&i->second;
    }
};
inline thread_local std::shared_ptr<const Pack> active;
struct Dedup {
    std::string line;
    std::uint64_t time{};
    bool repeated(std::string_view id,std::uint64_t now,unsigned window) const{
        return window && line==id && now>=time && now-time<window;
    }
};
inline bool movieMagic(const Source& source,std::string_view header){
    return source.codec=="mp4" ? header.size()>=12 && header.substr(4,4)=="ftyp" :
        header.size()>=4 && header.substr(0,3)=="BIK";
}
}
