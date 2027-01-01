#pragma once
#include "core/mods/navigation.h"
#include <cstdint>
#include <optional>
#include <string>

namespace pal4::mods::navigation {
// A modal decision authorises one row, not whichever option becomes current
// after a frame, scene transition, inventory mutation or overlay reload.
struct Decision {
    std::size_t index{};
    std::uint64_t scene{},revision{};
    std::string world,room;
    std::array<std::int32_t,48> globals{};
    int leader{};
    unsigned items{};
    std::optional<std::uint32_t> remaining;
    bool presented{};
    static Decision capture(const Route& route,std::size_t row,const Scene& s,
                            std::uint64_t generation,std::uint64_t rev,
                            std::optional<std::uint32_t> timer){
        return {row,generation,rev,s.world,s.room,s.globals,s.leader,
                route.command.item?s.count(route.command.item):0u,
                route.command.clearTimer?timer:std::nullopt,false};
    }
    bool allows(const Route& route,std::size_t row,const Scene& s,
                std::uint64_t generation,std::uint64_t rev,
                std::optional<std::uint32_t> timer)const{
        if(!presented || index!=row || generation!=scene || rev!=revision ||
           world!=s.world || room!=s.room || globals!=s.globals || leader!=s.leader)return false;
        const auto& c=route.command;
        if(c.function.empty())return true;
        return s.local(route) && (!c.item || s.count(c.item)==items) &&
               (!c.clearTimer || (timer && timer==remaining));
    }
    std::string effects(const Command& c)const{
        std::string line;
        if(c.ensure && unsigned(c.ensure)>items)
            line="物品 #"+std::to_string(c.item)+" 补至 "+std::to_string(c.ensure)+
                 "（+"+std::to_string(unsigned(c.ensure)-items)+"） ";
        if(c.clearTimer)line+="清除倒计时 ";
        if(!c.hide.empty())line+="关闭事件触发 ";
        if(!c.function.empty())line+="进入剧情";
        return line;
    }
};
inline bool needsDecision(const Scene& s,const Route& r){
    return !r.command.function.empty() || !r.notice.empty() || (!s.here(r) && s.entryStory(r));
}
}
