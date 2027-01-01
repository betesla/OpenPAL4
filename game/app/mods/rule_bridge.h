#pragma once

#include "core/mods/rule.h"
#include "dev_provider.h"
#include <array>
#include <cmath>
#include <nlohmann/json.hpp>
#include <set>
#include <string>

namespace pal4::mods::rules {
struct Bindings {
    std::set<std::string,std::less<>> apis;
    nlohmann::json counters=nlohmann::json::object();
    bool busy{};
};
inline thread_local Bindings activeRules;

inline bool available(std::string_view api) noexcept {
    return !activeRules.busy && activeRules.apis.contains(api);
}
inline bool call(std::string_view api,std::string_view method,
                 std::span<const Input> input,std::span<const Output> output) noexcept {
    using Json=nlohmann::json;
    if(activeRules.busy || output.empty() || output.size()>64)return false;
    struct Guard { ~Guard(){activeRules.busy=false;} } guard;
    activeRules.busy=true;
    try {
        auto& count=activeRules.counters[std::string(api)][std::string(method)];
        if(count.is_null())count={{"calls",0u},{"accepted",0u},{"fallback",0u}};
        ++count.at("calls").get_ref<Json::number_unsigned_t&>();
        Json args=Json::object();
        for(const auto& f:input){
            if(!std::isfinite(f.value))return false;
            args[f.name]=f.value;
        }
        const Json request={{"op","service.json"},{"version","^1.0.0"},{"api",api},
                            {"handler",method},{"fallback",true},{"value",std::move(args)}};
        const Json reply=Json::parse(DevRequest(request.dump()));
        if(reply.contains("error")){
            count["lastError"]=reply.at("error").value("code","invalid");
            return false;
        }
        const auto& values=reply.at("result");
        if(!values.is_object() || values.size()!=output.size())return false;
        std::array<double,64> staged;
        for(std::size_t i=0;i<output.size();++i){
            const auto& f=output[i];
            const auto& v=values.at(f.name);
            if(!v.is_number())return false;
            const auto x=v.get<double>();
            if(!std::isfinite(x) || x<f.low || x>f.high || (f.integral && std::trunc(x)!=x))return false;
            // JSON.stringify(-0) returns 0. An identity rule must keep the
            // original sign bit (important for damage and vector arithmetic).
            staged[i]=(x==0 && f.value==0)?f.value:x;
        }
        if(reply.value("fallback",false))++count.at("fallback").get_ref<Json::number_unsigned_t&>();
        ++count.at("accepted").get_ref<Json::number_unsigned_t&>();
        for(std::size_t i=0;i<output.size();++i)output[i].value=staged[i];
        return true;
    } catch(...) { return false; }
}
inline void install(const nlohmann::json& lock){
    Bindings next;
    for(const auto& [api,ids]:lock.at("providers").items())
        if(ids.size()==1)next.apis.insert(api);
    activeRules=std::move(next);
    dispatch={available,call};
}
inline void clear() noexcept {
    dispatch={};
    activeRules.apis.clear();
    activeRules.counters.clear();
}
} // namespace pal4::mods::rules
