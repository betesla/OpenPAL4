#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace pal4 {
// Explicit diagnostic input, authorized for same-input/output comparisons.
// The public CRT still draws once and owns its real state on every call.
class ComparisonCrtInput final {
public:
    static ComparisonCrtInput Parse(const char* text,bool scripted,bool tracing){
        if(!text || !*text)return {};
        if(!scripted || !tracing)
            throw std::invalid_argument("controlled CRT input requires scripted input and CRT tracing");
        std::uint32_t value{};
        for(const char* p=text;*p;++p){
            if(*p<'0' || *p>'9' || value>(32767u-static_cast<unsigned>(*p-'0'))/10u)
                throw std::invalid_argument("controlled CRT input must be decimal0..32767");
            value=value*10u+static_cast<unsigned>(*p-'0');
        }
        ComparisonCrtInput result;result.enabled_=true;result.value_=value;return result;
    }
    static ComparisonCrtInput FromEnvironment(){
        const auto flag=[](const char* name){const auto* p=std::getenv(name);return p && std::strcmp(p,"1")==0;};
        return Parse(std::getenv("PAL4_COMPARE_CRT_INPUT"),flag("PAL4_COMPARE_SCRIPTED_INPUT"),flag("PAL4_COMPARE_CRT_TRACE"));
    }
    bool Enabled()const noexcept{return enabled_;}
    std::uint32_t Value()const noexcept{return value_;}
    int Apply(int raw)const noexcept{return enabled_?static_cast<int>(value_):raw;}
private:
    bool enabled_{};
    std::uint32_t value_{};
};
inline const ComparisonCrtInput& GetComparisonCrtInput(){
    static const auto input=ComparisonCrtInput::FromEnvironment();return input;
}
}
