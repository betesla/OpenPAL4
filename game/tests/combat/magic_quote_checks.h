#pragma once
#include "core/combat/magic_rules.h"
#include "core/combat/combat_cast_magic_effect.h"
#include <array>
#include <limits>
#include <vector>

namespace magic_quote_checks {
using namespace pal4::portable;
namespace rules=pal4::mods::rules;
struct Player {
    std::array<std::vector<std::uint32_t>,5> indexed;
    std::vector<std::int32_t> forbidden;
    std::int32_t mp{8};
    const auto& Collections()const{return *this;}
    std::uint32_t RoleId()const{return 1001u;}
    std::int32_t CurrentStat(std::uint32_t i)const{
        if(i!=9u)throw std::logic_error("unexpected Magic query");
        return mp;
    }
};

struct Probe {
    rules::Dispatcher old=rules::dispatch;
    static inline unsigned calls{};
    static inline double allow{},delta{};
    static inline bool accepted{};
    static inline double learned{},blocked{},repeat{},mp{};
    Probe(){
        calls=0;allow=1;delta=-4;accepted=true;
        rules::dispatch={
            [](std::string_view api)noexcept{return api==magic_rules::api;},
            [](std::string_view api,std::string_view name,std::span<const rules::Input> in,
                    std::span<const rules::Output> out)noexcept{
                if(api!=magic_rules::api || name!="magicQuote" || in.size()!=8 || out.size()!=2 ||
                   in[0].value!=1001 || in[1].value!=77 || in[2].value!=2 || in[7].value!=8 ||
                   std::string_view(out[0].name)!="allowed" || std::string_view(out[1].name)!="mpDelta")return false;
                ++calls;learned=in[3].value;blocked=in[4].value;repeat=in[5].value;mp=in[6].value;
                out[0].value=allow;out[1].value=delta;
                return accepted;
            }};
    }
    ~Probe(){rules::dispatch=old;}
};

inline CombatCastMagicRecord exercise(){
    auto check=[](bool ok){if(!ok)throw std::logic_error("Magic quote check failed");};
    OriginalCombatRecord row;
    row.fields["ID"]=77u;row.fields["FELEMENTS"]=2u;row.fields["CONSUMED_MP"]=8u;
    row.fields["ATTACHED_SKILL"]=900u;row.fields["TARGET"]=3u;row.fields["HIT_EXTRA"]=0.25f;
    Player p;p.indexed[2]={77u};p.forbidden={77};p.mp=4;
    auto ask=[&](bool repeat=false,bool sorted=false){return magic_rules::Offer(row,77u,p,repeat,sorted);};
    check(!ask());
    Probe scope;
    const auto offer=ask();
    check(offer && offer->allowed && offer->cost==4 && Probe::mp==4 && Probe::learned==1 &&
          Probe::blocked==1 && Probe::repeat==0 && Probe::calls==1 && p.mp==4);
    const auto image=magic_rules::Reprice(row,*offer);
    check(image && CombatCastMagicRecord::FromOriginal(row).mp_cost==8u);
    const auto committed=CombatCastMagicRecord::FromOriginal(*image);
    check(committed.mp_cost==4u && committed.id==77u && committed.attached_skill==900u);
    p.mp=3;check(!ask(false,true).value().allowed);
    p.mp=4;check(ask(true).value().allowed && Probe::repeat==1);
    Probe::allow=0;check(!ask().value().allowed);
    Probe::allow=1;Probe::delta=0;p.mp=0;check(ask().value().allowed);
    auto fallback=[&]{
        const auto original=ask().value();
        check(!original.allowed && original.cost==8);
    };
    for(auto bad:{1.,-1.25,-2147483648.,std::numeric_limits<double>::infinity(),
                  std::numeric_limits<double>::quiet_NaN()}){
        Probe::delta=bad;fallback();
    }
    Probe::delta=0;Probe::allow=2;fallback();
    Probe::allow=1;Probe::accepted=false;fallback();
    p.forbidden.clear();p.mp=8;
    check(ask().value().allowed && !magic_rules::Reprice(row,ask().value()));
    p.indexed[2].clear();check(!ask().value().allowed && ask(true).value().allowed);
    const auto count=Probe::calls;
    row.fields["CONSUMED_MP"]=UINT32_MAX;check(!ask());
    row.fields["CONSUMED_MP"]=8u;row.fields["FELEMENTS"]=5u;check(!ask());
    row.fields.erase("FELEMENTS");check(!ask() && Probe::calls==count);
    return committed;
}
} // namespace magic_quote_checks
