#pragma once
#include "core/saves/layer_namespaces.h"
#include "core/session/interaction.h"
#include <array>
#include <cstdint>

namespace pal4::portable {
// Only a certified absolute reset can return a leased component to native
// ownership. Equal numbers, elapsed time or an observed delta do not prove it.
struct VitalProjection {
    using Word=std::uint32_t;
    struct Values {
        Word role{},healthMax{},manaMax{},health{},condition{},mana{};
        bool operator==(const Values&) const=default;
    };
    using Party=std::array<Values,4>;
    struct Claim {Word mask{};Values before;};
    static constexpr Word health=1,mana=2;
    interaction::VitalOwner owner;
    std::array<Claim,4> claims{};
    bool suspended{};
    static const records::Key& key(){static const records::Key k{"vitals","point"};return k;}
    static constexpr std::string_view format="vitals/1";

    LayerRegistry registry()const{
        return {{owner.package,{owner.signer,1,[](std::string_view s){return s==format;},{}}}};
    }
    bool active()const{
        return std::any_of(claims.begin(),claims.end(),[](const auto& c){return c.mask!=0;});
    }
    static void check(bool ok){
        if(!ok)throw std::runtime_error("invalid or incompatible private vital projection");
    }
    static void valid(const Values& v,Word mask){
        check(mask && !(mask&~(health|mana)));
        if(mask&health)check(v.healthMax<=0x7fffffffu && v.health<=v.healthMax && v.condition<=3 &&
                             ((v.health==0)==(v.condition==3)));
        if(mask&mana)check(v.manaMax<=0x7fffffffu && v.mana<=v.manaMax);
    }
    static void assign(Values& to,const Values& from,Word mask){
        if(mask&health){to.health=from.health;to.condition=from.condition;}
        if(mask&mana)to.mana=from.mana;
    }
    // Validate before the game mutates even the first player.
    void reserve(const Party& party,unsigned members){
        check(!suspended && !owner.package.empty() && !owner.signer.empty());
        auto next=claims;
        for(unsigned i=0;i<next.size();++i){
            if(!(members&(1u<<i)))continue;
            auto& c=next[i];
            const auto& v=party[i];
            valid(v,health|mana);
            if(c.mask)check(c.before.role==v.role);
            else c.before=v;
            const Word needs=((v.health!=v.healthMax || v.condition!=(v.healthMax?0u:3u))?health:0u) |
                             (v.mana!=v.manaMax?mana:0u);
            assign(c.before,v,needs&~c.mask);
            c.mask|=needs;
        }
        claims=next;
    }
    // Call exclusively at the normal map save-point completion. The vanilla
    // code would overwrite exactly these members with their current maxima.
    void settle(const Party& live,unsigned members) noexcept {
        for(unsigned i=0;i<claims.size();++i){
            auto& c=claims[i];const auto& v=live[i];
            if(!(members&(1u<<i)) || c.before.role!=v.role)continue;
            if(v.health==v.healthMax && v.condition==(v.healthMax?0u:3u))c.mask&=~health;
            if(v.mana==v.manaMax)c.mask&=~mana;
        }
    }
    // Produce an independent base view. Unclaimed components are never
    // touched. A smaller new native cap is a bound, not inferred damage.
    Party base(const Party& live)const{
        Party out=live;
        for(unsigned i=0;i<claims.size();++i){
            auto& v=out[i];const auto& c=claims[i];
            if(!c.mask)continue;
            check(c.before.role==v.role);
            valid(v,c.mask);
            assign(v,c.before,c.mask);
            if((c.mask&health) && v.health>v.healthMax){
                v.health=v.healthMax;v.condition=v.health?0:3;
            }
            if((c.mask&mana) && v.mana>v.manaMax)v.mana=v.manaMax;
            valid(v,c.mask);
        }
        return out;
    }
    // Bind each value to the exact base head, role and native components.
    // Never serialize an arbitrary offset, address, effect or callback.
    void stage(SaveLayers& head,const Party& live)const{
        check(active() && !head.snapshot.empty() && !suspended);
        const auto native=base(live);
        layer_detail::Writer w;w.text(head.snapshot);
        for(unsigned i=0;i<claims.size();++i){
            const Word m=claims[i].mask;
            w.number(m);if(!m)continue;
            const auto& n=native[i];const auto& v=live[i];
            w.number(n.role);
            if(m&health){w.number(n.healthMax);w.number(n.health);w.number(n.condition);
                         w.number(v.health);w.number(v.condition);}
            if(m&mana){w.number(n.manaMax);w.number(n.mana);w.number(v.mana);}
        }
        records::Put(head,registry(),key(),{owner.package,owner.signer,std::string(format),1,{},std::move(w.data)});
    }
    // Validate all members before applying any. Opaque, unsupported or
    // foreign rows are never opened for writing by a suspended binding.
    bool restore(const SaveLayers& save,Party& native){
        check(!active() && !suspended && !owner.signer.empty());
        const auto mounted=records::Mount(save,registry(),key());
        check(!mounted.suspended.contains(owner.package));
        const auto it=mounted.active.find(owner.package);
        if(it==mounted.active.end())return false;
        const auto& row=it->second;
        check(row.dependencies.empty() && row.payload.size()<=512);
        layer_detail::Reader r{row.payload};
        auto snapshot=r.text();check(!snapshot.empty());
        const bool attached=save.snapshot==snapshot;
        auto next=claims;
        Party out=native;
        bool any=false;
        for(unsigned i=0;i<next.size();++i){
            const auto m=r.number();if(!m)continue;
            any=true;
            Values n{};n.role=r.number();auto v=n;
            if(m&health){v.healthMax=n.healthMax=r.number();n.health=r.number();n.condition=r.number();
                         v.health=r.number();v.condition=r.number();}
            if(m&mana){v.manaMax=n.manaMax=r.number();n.mana=r.number();v.mana=r.number();}
            valid(n,m);valid(v,m);
            if(!attached)continue;
            const auto& a=native[i];
            check(a.role==n.role);
            if(m&health)check(a.healthMax==n.healthMax && a.health==n.health && a.condition==n.condition);
            if(m&mana)check(a.manaMax==n.manaMax && a.mana==n.mana);
            next[i]={m,a};assign(out[i],v,m);
        }
        check(any && r.remaining.empty());
        if(!attached)return false; // base was re-saved while the writer slept
        claims=next;native=out;return true;
    }
};
} // namespace pal4::portable
