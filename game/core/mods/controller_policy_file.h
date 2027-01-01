#pragma once
#include "core/mods/controller_policy.h"
#include "core/mods/frame_control_file.h"
namespace pal4::mods::input {
template<class Reader> ControllerPolicy ReadController(const controls::Document& lock,Reader read){
    using namespace controls;
    const std::string key="input/controller";
    const auto& resources=lock.at("resources");
    if(!resources.contains(key))return {};
    const auto owner=resources.at(key).get<std::string>();
    const std::string text=read(key,owner);
    Check(text.size()<=4096,"controller document too large");
    const Document d=Document::parse(text);
    Fields(d,{"format","modern","yawReverse","pitchReverse","sensitivity","runPercent","sprintPercent",
              "keepMode","fieldShortcuts","combatWheel","combatSwap","cursorGraceMs"});
    Check(d.at("format").is_number_integer() && d.at("format")==1,"unknown controller contract");
    const auto& settings=lock.at("settings").at(owner);
    auto field=[&](const char* key)->const Document&{return settings.at(Token(d.at(key)));};
    auto integer=[](const Document& v,int lo,int hi){
        Check(v.is_number_integer() && v>=lo && v<=hi,"controller number out of bounds");
        return v.get<int>();
    };
    ControllerPolicy p;
    p.attached=true;
    p.modern=field("modern").template get<bool>();
    p.invertX=field("yawReverse").template get<bool>();p.invertY=field("pitchReverse").template get<bool>();
    p.preserveMode=field("keepMode").template get<bool>();
    p.sensitivity=float(integer(field("sensitivity"),20,360));
    p.run=integer(field("runPercent"),5,95)*.01f;
    p.fast=std::max(p.run+.01f,integer(field("sprintPercent"),6,100)*.01f);
    p.shortcuts=d.at("fieldShortcuts").get<bool>();
    p.wheel=d.at("combatWheel").get<bool>();
    p.swap=d.at("combatSwap").get<bool>();
    p.cursorDelay=integer(d.at("cursorGraceMs"),0,1000);
    return p;
}
}
