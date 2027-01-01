#include "mods.h"
#include <algorithm>
#include <charconv>

namespace pal4::mods {
Json native_site(const std::string& key) {
#ifdef PAL4_NATIVE_SURFACE
    constexpr std::string_view prefix="@engine/native::", suffix="(i32)->i32";
    std::string_view input(key);
    if(!input.starts_with(prefix) || !input.ends_with(suffix) ||
       input.size()<=prefix.size()+17+suffix.size())return {};
    input.remove_prefix(prefix.size());input.remove_suffix(suffix.size());
    if(input[16]!='.' || input.substr(0,16).find_first_not_of("0123456789abcdef")!=std::string_view::npos)return {};
    std::uint64_t id{};
    if(std::from_chars(input.data(),input.data()+16,id,16).ec!=std::errc{})return {};
    struct Site {std::uint64_t id,mask;bool replace,result;const char* contract;
                 unsigned frame{};const char* typed{};const char* observers{};};
    static constexpr Site sites[]={
#include "native_sites.inc"
    };
    const auto* it=std::lower_bound(std::begin(sites),std::end(sites),id,
        [](const Site& s,std::uint64_t n){return s.id<n;});
    if(it==std::end(sites) || it->id!=id)return {};
    const auto channel=input.substr(17);
    if(channel=="frame" && it->frame){
        Json descriptor={{"key",key},{"language","engine"},{"signature","(i32)->i32"},{"unit","native-frame"},
                {"channel","frame"},{"mode",it->frame},
                {"fingerprint",sha256("pal4.native.v2:"+key+":"+it->typed)}};
        // Compatible P2 observer signatures never grant a P3 return source.
        if(it->frame==5)descriptor["returnPolicy"]="original-only";
        if(it->frame==6)descriptor["returnPolicy"]="presence-or-empty";
        if((it->frame==1 || it->frame==5) && it->observers) {
            std::string_view list=it->observers;
            while(!list.empty()) {
                auto pos=list.find(',');
                auto entry=list.substr(0,pos);
                if(entry.size()!=64 || entry.find_first_not_of("0123456789abcdef")!=entry.npos)
                    throw std::logic_error("invalid generated observer signature");
                descriptor["observerFingerprints"].push_back(std::string(entry));
                if(pos==list.npos)break;
                list.remove_prefix(pos+1);
            }
        }
        return descriptor;
    }
    if(channel.starts_with("arg")){
        unsigned n{};
        const auto range=std::from_chars(channel.data()+3,channel.data()+channel.size(),n);
        if(range.ec!=std::errc{} || n>=64 || channel.substr(3)!=std::to_string(n) ||
           !(it->mask & (std::uint64_t{1}<<n)))return {};
    }else if(channel!="enter" && channel!="exit" && !(channel=="result" && it->result) &&
             !(channel=="replace" && it->replace))return {};
    return {{"key",key},{"language","engine"},{"signature","(i32)->i32"},{"unit","native-slot"},
            {"channel",channel},{"min",INT32_MIN},{"max",INT32_MAX},
            {"fingerprint",sha256("pal4.native.v1:"+key+":"+it->contract)}};
#else
    (void)key;
    return {};
#endif
}
} // namespace pal4::mods
