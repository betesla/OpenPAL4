#pragma once
#include "app/mods/frame_bridge.h"
#include <nlohmann/json.hpp>
#include <iostream>
#include <stdexcept>
#include <variant>

namespace p2codec {
using namespace pal4::mods::v2;
using Json=nlohmann::json;
inline int stage;
inline bool passed;

inline bool guest(const char*, Pal4FrameV2& frame) noexcept {
    try {
        auto op=[&](const Json& req) {
            auto wire=req.dump();
            std::size_t n{};
            auto data=frame.request(frame.context,wire.c_str(),wire.size(),&n);
            if(!data)throw std::domain_error("invalid command");
            return Json::parse(data,data+n);
        };
        auto ret=[&](const Json& value){op({{"op","return"},{"value",value}});};
        switch(stage) {
        case 1:
            ret({{"index",2},{"value","voice"}});
            if(op({{"op","result"}}).at("value")!="voice")return false;
            break;
        case 2:
            op({{"op","original"}});
            try{ret({{"index",7},{"value",false}});return false;}
            catch(const std::domain_error&){}
            passed=true;
            return false;
        case 3:
            ret(Json::array({Json::array({4,6}),Json::array({-2,11})}));
            break;
        case 4:ret("stable view");break;
        case 5:case 6:ret({{"fromArg",1}});break;
        case 7:
            op({{"op","original"}});
            ret({{"fromArg",1}});
            try{ret({{"fromArg",20}});return false;}
            catch(const std::domain_error&){}
            passed=true;
            return false;
        default:return false;
        }
        passed=true;
        return true;
    }catch(...){return false;}
}
inline void require(bool ok){if(!passed || !ok)throw std::runtime_error("P2 frame codec "+std::to_string(stage));passed=false;}
inline void run(){
    Json lock={{"hooks",{{"@engine/native::0000000000000003.frame(i32)->i32",Json::object()}}}};
    install(lock,guest);
    using Choice=std::variant<std::monostate,int,std::string>;
    unsigned calls{};
    auto value=[&]()->Choice{++calls;return 8;};
    stage=1;
    auto choice=invoke<Choice>(3,{},nullptr,0,value);
    require(std::get<2>(choice)=="voice" && !calls);
    stage=2;
    require(std::get<1>(invoke<Choice>(3,{},nullptr,0,value))==8 && calls==1);
    stage=3;
    using Pairs=std::vector<std::pair<int,int>>;
    auto pairs=[]()->Pairs{return {};};
    require(invoke<Pairs>(3,{},nullptr,0,pairs)==Pairs{{4,6},{-2,11}});
    stage=4;
    auto view=[]()->std::string_view{return {};};
    auto stable=invoke<std::string_view>(3,{},nullptr,0,view);
    require(stable=="stable view");
    int first{},second{};
    auto ref=[&]()->int&{++calls;return first;};
    auto ptr=[&](){++calls;return &first;};
    Slot args[]{::pal4::mods::v2::bind(first,true),::pal4::mods::v2::bind(second,true)};
    stage=5;require(&borrowed<int&>(3,{},args,2,ref,{{1,&second}})==&second && calls==1);
    stage=6;require(borrowed<int*>(3,{},args,2,ptr,{{1,&second}})==&second && calls==1);
    stage=7;require(&borrowed<int&>(3,{},args,2,ref,{{1,&second}})==&first && calls==2);
    clear();
    if(stable!="stable view")throw std::runtime_error("view outlived module");
    std::cout<<"PASS P2 variant nested pairs retained view checked pointer/reference origin invalid-source rollback\n";
}
} // namespace p2codec
