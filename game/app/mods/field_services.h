#pragma once
#include "core/mods/pointer_drive.h"
#include "core/resources/read_reserve.h"
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace pal4::mods {
inline steering::Policy CheckPointerDrive(const nlohmann::json& config){
    using J=nlohmann::json;
    auto number=[](const J& v,float lo,float hi){
        if(v.is_number()){
            const float n=v.get<float>();
            if(n>=lo && n<=hi)return n;
        }
        throw std::invalid_argument("invalid pointer-drive scalar");
    };
    auto get=[&](const char* key,float lo,float hi){return number(config.at(key),lo,hi);};
    steering::Policy p;
    get("format",1,1);
    p.centerX=get("centerX",0,1);p.centerY=get("centerY",0,1);
    p.width=get("width",.05f,2);p.height=get("height",.05f,2);
    p.tangent=get("tangent",.05f,8);p.deadX=get("deadX",0,1);p.ahead=get("ahead",0,1);
    p.dragDegrees=get("dragDegrees",-4,4);p.dragLimit=get("dragLimit",1,160);
    p.clickRate=get("clickRate",1,3600);p.holdRate=get("holdRate",1,1440);
    p.tapThreshold=get("tapThreshold",0,45);p.holdThreshold=get("holdThreshold",0,45);
    if(!config.at("holdMs").is_number_integer() || !config.at("slop").is_number_integer())
        throw std::invalid_argument("non-integral gesture threshold");
    p.wait=unsigned(get("holdMs",1,2000));p.slop=unsigned(get("slop",1,128));
    const auto& mask=config.at("exclude");
    if(!mask.is_array() || mask.size()>p.mask.size())throw std::invalid_argument("invalid pointer-drive exclusions");
    for(const auto& rect:mask){
        if(!rect.is_array() || rect.size()!=4)throw std::invalid_argument("invalid pointer-drive rectangle");
        auto& b=p.mask[p.count++];
        for(unsigned k=0;k<4;k++)b[k]=number(rect[k],0,1);
        if(b[0]>=b[2] || b[1]>=b[3])throw std::invalid_argument("empty pointer-drive rectangle");
    }
    return p;
}
inline portable::reserve::Limits CheckReadReserve(const nlohmann::json& config){
    if(config.at("format")!=1)throw std::invalid_argument("invalid read reserve format");
    portable::reserve::Limits limits;
    unsigned i{},total{};
    for(auto key:{"packedKiB","decodedKiB","wholeKiB"}){
        const auto& n=config.at(key);
        if(!n.is_number_integer() || n<0 || n>8192)throw std::invalid_argument("invalid read reserve limit");
        total+=n.get<unsigned>();limits.bytes[i++]=n.get<unsigned>()*1024u;
    }
    if(!total || total>17u*1024u)throw std::invalid_argument("invalid combined read reserve limit");
    return limits;
}
}
