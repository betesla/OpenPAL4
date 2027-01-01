#pragma once
#include "mods.h"
#include <cmath>

namespace pal4::mods::wire {

inline constexpr std::size_t max_bytes=65536;
inline bool valid_schema(const Json& spec,unsigned depth=0) {
    if(depth>12) return false;
    if(spec.is_string())
        return spec=="i32" || spec=="u32" || spec=="number" || spec=="string" ||
               spec=="bool" || spec=="json" || spec=="null";
    if(spec.is_array()) return spec.size()==1 && valid_schema(spec.front(),depth+1);
    if(!spec.is_object() || spec.size()>128) return false;
    for(const auto& [name,field]:spec.items()) {
        if(name.empty() || name.size()>128 || name.find('\0')!=name.npos ||
           !valid_schema(field,depth+1)) return false;
        auto optional=name.find('?');
        if(optional!=name.npos && (!optional || optional!=name.size()-1 ||
            spec.contains(name.substr(0,optional)))) return false;
    }
    return true;
}

// Values shared with JS must be finite; integers beyond its safe range travel
// as decimal strings. Apply this recursively even to explicitly open "json".
inline bool portable(const Json& v,unsigned depth=0) {
    if(depth>32) return false;
    if(v.is_number()) {
        const auto n=v.get<double>();
        return std::isfinite(n) && std::abs(n)<=9007199254740991.;
    }
    if(v.is_structured()) for(const auto& item:v)
        if(!portable(item,depth+1)) return false;
    return !v.is_binary() && !v.is_discarded();
}
inline bool fits(const Json& spec,const Json& value) {
    if(spec.is_object()) {
        if(!value.is_object()) return false;
        std::size_t found=0;
        for(const auto& [key,child]:spec.items()) {
            const bool optional=key.ends_with('?');
            auto it=value.find(optional?key.substr(0,key.size()-1):key);
            if(it==value.end()) {if(optional)continue;return false;}
            if(!fits(child,*it))return false;
            ++found;
        }
        return found==value.size();
    }
    if(spec.is_array()) {
        if(!value.is_array()) return false;
        for(const auto& item:value) if(!fits(spec.front(),item)) return false;
        return true;
    }
    if(spec=="json") return true;
    if(spec=="bool") return value.is_boolean();
    if(spec=="string") return value.is_string();
    if(spec=="number") return value.is_number();
    if(spec=="null") return value.is_null();
    if(!value.is_number_integer())return false;
    // portable() already excluded integers outside the exact double range.
    const auto n=value.get<double>();
    return spec=="i32" ? n>=INT32_MIN && n<=INT32_MAX :
           spec=="u32" && n>=0 && n<=UINT32_MAX;
}
inline bool accepts(const Json& spec,const Json& value) {
    return portable(value) && value.dump().size()<=max_bytes && fits(spec,value);
}
inline std::string fingerprint(const std::string& target,const Json& contract) {
    return sha256("pal4.service.json.v1:"+target+":"+
        Json::array({contract.at("input"),contract.at("output")}).dump());
}
} // namespace pal4::mods::wire
