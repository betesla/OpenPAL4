#pragma once
#include "render/directional_light.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <stdexcept>
#include <string_view>

namespace pal4::mods::lighting {
using Light=portable::DirectionalLight;
inline constexpr auto key="render/light/sun";
inline constexpr auto contract="vk.render.sun@1";

// Device capability is a runtime choice. A package requests a quality tier;
// a renderer without rayQuery must still support the raster variant.
inline Light Parse(std::string_view text){
    if(text.empty() || text.size()>4096)throw std::invalid_argument("directional document size");
    const auto doc=nlohmann::json::parse(text);
    if(!doc.is_object() || !doc.at("format").is_number_integer() || doc.at("format")!=1)
        throw std::invalid_argument("directional format");
    constexpr std::string_view fields[]={"format","mode","toLight","color","strength","shadow","bias","distance","audit","dynamicTriangles","reflection","roughness",
        "indirect","bounceDistance","sky"};
    for(const auto& [field,_]:doc.items())
        if(std::find(std::begin(fields),std::end(fields),field)==std::end(fields))
            throw std::invalid_argument("unknown directional field "+field);
    Light result;
    const auto mode=doc.at("mode").get<std::string>();
    if(mode=="query")result.mode=Light::Mode::query;
    else if(mode=="raster")result.mode=Light::Mode::raster;
    else if(mode!="off")throw std::invalid_argument("directional mode");
    auto number=[](const auto& value){
        if(!value.is_number())throw std::invalid_argument("expected directional number");
        return value.template get<float>();
    };
    auto vector=[&](const char* name,auto& dest){
        const auto& v=doc.at(name);
        if(!v.is_array() || v.size()!=dest.size())throw std::invalid_argument("directional vector shape");
        std::transform(v.begin(),v.end(),dest.begin(),number);
    };
    vector("toLight",result.toLight);
    vector("color",result.color);
    if(doc.contains("strength"))result.strength=number(doc.at("strength"));
    if(doc.contains("shadow"))result.shadow=number(doc.at("shadow"));
    if(doc.contains("bias"))result.bias=number(doc.at("bias"));
    if(doc.contains("distance"))result.distance=number(doc.at("distance"));
    if(doc.contains("sky"))vector("sky",result.sky);
    if(doc.contains("reflection"))result.reflection=number(doc.at("reflection"));
    if(doc.contains("roughness"))result.roughness=number(doc.at("roughness"));
    if(doc.contains("indirect"))result.indirect=number(doc.at("indirect"));
    if(doc.contains("bounceDistance"))result.bounceDistance=number(doc.at("bounceDistance"));
    if(doc.contains("dynamicTriangles")){
        const auto& budget=doc.at("dynamicTriangles");
        if(!budget.is_number_unsigned() || budget>65536u)
            throw std::invalid_argument("directional dynamic triangle budget");
        result.dynamicTriangles=budget.get<std::uint32_t>();
    }
    result.audit=doc.value("audit",false);
    if(!result.valid())throw std::invalid_argument("directional parameters out of range");
    return result;
}
Light Mounted();
}
