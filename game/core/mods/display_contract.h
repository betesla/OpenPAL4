#pragma once
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
namespace pal4::mods {
struct DisplayPolicy {
    unsigned samples{};
    bool required{},crop{};
    static DisplayPolicy Parse(const nlohmann::json& doc) {
        if(!doc.is_object() || !doc.at("format").is_number_integer() || doc.at("format")!=1)
            throw std::invalid_argument("display contract version");
        for(const auto& [k,_]:doc.items())
            if(k!="format" && k!="samples" && k!="required" && k!="video")
                throw std::invalid_argument("unknown display field: "+k);
        DisplayPolicy policy;
        if(doc.contains("samples")){
            const auto& x=doc.at("samples");
            if(!x.is_number_integer() || (x!=1 && x!=2 && x!=4 && x!=8))
                throw std::invalid_argument("expected 1/2/4/8 samples");
            policy.samples=x.get<unsigned>();
        }
        policy.required=doc.value("required",false);
        if(policy.required && !policy.samples)throw std::invalid_argument("missing required sample count");
        const auto video=doc.value("video","original");
        if(video!="original" && video!="fill_width_crop")throw std::invalid_argument("invalid video policy");
        policy.crop=video=="fill_width_crop";
        return policy;
    }
};
}
