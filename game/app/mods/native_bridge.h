#pragma once
#include "core/mods/weave.h"
#include <nlohmann/json.hpp>
#include <bit>
#include <charconv>
#include <cmath>
#include <string>
#include <unordered_map>

namespace pal4::mods::native {
using Dispatch=bool(*)(const char*,std::int32_t&) noexcept;
using Channels=std::unordered_map<unsigned,std::string>;
inline thread_local std::unordered_map<std::uint64_t,Channels> hooks;
inline thread_local Dispatch dispatch=nullptr;
inline thread_local bool busy=false;
enum : unsigned {enter=64,leave,result,replace};

// i32 slots carry exact 32-bit words, f32 uses IEEE bits. Wider values that
// don't round-trip through one slot run unchanged rather than being truncated.
inline bool transform(std::uint64_t id,unsigned lane,weave::Value& v) noexcept {
    if(busy || !dispatch)return false;
    const auto match=hooks.find(id);
    if(match==hooks.end())return false;
    const auto site=match->second.find(lane);
    if(site==match->second.end())return false;
    using weave::Kind;
    std::int32_t word{};
    switch(v.kind){
        case Kind::signed_integer:
            if(v.signedValue<INT32_MIN || v.signedValue>INT32_MAX)return false;
            word=static_cast<std::int32_t>(v.signedValue);break;
        case Kind::unsigned_integer:case Kind::boolean:
            if(v.unsignedValue>UINT32_MAX)return false;
            word=std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(v.unsignedValue));break;
        case Kind::floating:
            if(!std::isfinite(v.floatingValue) || std::abs(v.floatingValue)>(std::numeric_limits<float>::max)() ||
               static_cast<double>(static_cast<float>(v.floatingValue))!=v.floatingValue)return false;
            word=std::bit_cast<std::int32_t>(static_cast<float>(v.floatingValue));break;
        case Kind::none:break;
    }
    busy=true;
    const bool ok=dispatch(site->second.c_str(),word);
    busy=false;
    if(!ok)return false; // A faulting replacement must never suppress the body.
    switch(v.kind){
        case Kind::signed_integer:v.signedValue=word;break;
        case Kind::unsigned_integer:case Kind::boolean:v.unsignedValue=std::bit_cast<std::uint32_t>(word);break;
        case Kind::floating:v.floatingValue=std::bit_cast<float>(word);break;
        case Kind::none:break;
    }
    return true;
}
inline constexpr weave::Callbacks callbacks{
    [](std::uint64_t id) noexcept {return !busy && hooks.contains(id);},
    [](std::uint64_t id) noexcept {weave::Value v;transform(id,enter,v);},
    [](std::uint64_t id,std::uint32_t i,weave::Value& v) noexcept {transform(id,i,v);},
    [](std::uint64_t id,weave::Value& v) noexcept {return transform(id,replace,v);},
    [](std::uint64_t id,weave::Value& v) noexcept {transform(id,result,v);},
    [](std::uint64_t id,bool unwind) noexcept {auto v=weave::Pack(unwind);transform(id,leave,v);}
};
inline void clear() noexcept {
    weave::callbacks=nullptr;
    dispatch=nullptr;
    hooks.clear();
}
inline void install(const nlohmann::json& lock,Dispatch fn) {
    clear();
    constexpr std::string_view prefix="@engine/native::";
    for(const auto& [key,chain]:lock.at("hooks").items()){
        if(!key.starts_with(prefix))continue;
        const auto text=std::string_view(key).substr(prefix.size());
        std::uint64_t id{};
        if(text.size()<18 || std::from_chars(text.data(),text.data()+16,id,16).ec!=std::errc{})continue;
        const auto channel=text.substr(17,text.find('(')-17);
        unsigned index{};
        if(channel=="enter")index=enter;
        else if(channel=="exit")index=leave;
        else if(channel=="result")index=result;
        else if(channel=="replace")index=replace;
        else if(!channel.starts_with("arg") ||
                std::from_chars(channel.data()+3,channel.data()+channel.size(),index).ec!=std::errc{} || index>=64)continue;
        hooks[id][index]=key;
    }
    dispatch=fn;
    if(!hooks.empty())weave::callbacks=&callbacks;
}
}
