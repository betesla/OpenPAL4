#pragma once
#include "story_patch.h"
#include <array>
namespace pal4::story {
inline std::array<int,2> PortraitSize(std::string_view png){
    Require(png.size()>=45 && png.size()<=8*1024*1024 &&
            png.substr(0,16)==std::string_view("\211PNG\r\n\032\n\0\0\0\rIHDR",16) &&
            png.substr(png.size()-8,4)=="IEND","invalid portrait PNG");
    auto axis=[&](unsigned offset){
        unsigned value=0;
        for(unsigned i=0;i<4;i++)value=(value<<8)|static_cast<unsigned char>(png[offset+i]);
        Require(value>0 && value<=2048,"invalid portrait dimension");
        return int(value);
    };
    return {axis(16),axis(20)};
}
inline void ValidateChoice(const Json& step){
    Fields(step,{"op","question","options","cancel"});
    auto text=[](const Json& j){
        const auto& value=j.get_ref<const std::string&>();
        Require(!value.empty() && value.size()<=256 && value.find('\0')==value.npos,"invalid choice text");
    };
    text(step.at("question"));
    const auto& items=step.at("options");
    Require(items.is_array() && items.size()>=2 && items.size()<=4,"expected 2 to 4 options");
    for(auto& item:items){
        Fields(item,{"text","to"});text(item.at("text"));Name(item.at("to"));
    }
    const int cancel=Integer(step.at("cancel"));
    Require(cancel>=0 && unsigned(cancel)<items.size(),"invalid cancel index");
}
}
