#include "core/combat/combat_live_stats.h"
#include "core/combat/combat_health_state.h"
#include "core/characters/actor_damage_event_setters.h"
#include <bit>
#include <array>
#include <stdexcept>

namespace pal4::portable {
CombatLiveStats::CombatLiveStats(PlayerPropertyState initial, ICombatLiveStatEvents& events)
    : properties_(initial), events_(events) {}
CombatLiveStats::CombatLiveStats(PlayerPropertyState initial,ICombatLiveStatEvents& events,std::int32_t state)
    :properties_(initial),events_(events),health_state_(state) {
    if(state<0 || state>3)throw std::invalid_argument("invalid Combat health state");
}

std::int32_t CombatLiveStats::Stat(std::uint32_t index) const noexcept {
    return index < 8 ? std::bit_cast<std::int32_t>(properties_.words[1 + index])
                     : static_cast<std::int32_t>(index);
}
std::int32_t CombatLiveStats::CurrentStat(std::uint32_t index) const noexcept {
    return index < 10 ? std::bit_cast<std::int32_t>(properties_.words[51 + index])
                      : static_cast<std::int32_t>(index);
}
std::int32_t CombatLiveStats::SetHealthState(std::uint32_t value,bool player) {
    struct Runtime final : IActorDamageEventRuntime {
        std::int32_t& state; ICombatLiveStatEvents& events;std::array<std::uint32_t,3> record{};
        Runtime(std::int32_t& s,ICombatLiveStatEvents& e):state(s),events(e){}
        std::uint32_t ReadWord(std::uint32_t a) override {if(a==0x8b5fc8u || a==0x8b631cu)return 1u;throw std::out_of_range("health event read");}
        void WriteWord(std::uint32_t a,std::uint32_t v) override {
            if(a==0x1000u+648u){state=std::bit_cast<std::int32_t>(v);return;}
            if(a>=0x2000u && a<0x200cu && (a-0x2000u)%4u==0){record[(a-0x2000u)/4u]=v;return;}
            throw std::out_of_range("health event write");
        }
        void ResetTemporaryHandle(std::uint32_t&,std::uint32_t&) override {throw std::logic_error("unexpected health handle");}
        std::int32_t ActorIntVirtual(std::uint32_t,std::uint32_t,std::uint32_t) override {throw std::logic_error("unexpected health integer query");}
        double ActorFloatVirtual(std::uint32_t,std::uint32_t,std::uint32_t) override {throw std::logic_error("unexpected health float query");}
        std::int32_t ActorStateVirtual(std::uint32_t a,std::uint32_t slot) override {if(a!=0x1000u || slot!=168u)throw std::logic_error("health state receiver");return state;}
        void ActorVoidVirtual(std::uint32_t a,std::uint32_t slot) override {if(a!=0x1000u || slot!=548u)throw std::logic_error("health alive receiver");events.BecameAlive();}
        void SetValidatedProperty(std::uint32_t,std::uint32_t,std::int32_t) override {throw std::logic_error("unexpected health property");}
        void UpdateHealthStatus(std::uint32_t) override {throw std::logic_error("unexpected health recalculation");}
        std::uint32_t TemporaryRecord() override{return 0x2000u;}
        std::uint32_t EventRouter() override{return 1u;}
        void DispatchEvent(std::uint32_t router,std::uint32_t key,std::uint32_t event,std::uint32_t mode) override {
            if(router!=1u || key!=1u || event!=0x2000u || mode!=1u || record[1]!=4u)throw std::logic_error("health event receiver");
            events.HealthStateChanged(std::bit_cast<std::int32_t>(record[2]),state);
        }
    } runtime(health_state_,events_);
    return player?ActorDamageEventSetters::SetCountState648(0x1000u,value,runtime)
                 :ActorDamageEventSetters::SetState648(0x1000u,value,runtime);
}
void CombatLiveStats::UpdateHealth() {
    const auto hp = CurrentStat(7);
    const auto next = hp <= 0 ? 3 : CombatHealthState(hp, Stat(0));
    if (next == health_state_) return;
    const auto old = health_state_;
    health_state_ = next;
    events_.HealthStateChanged(old, next);
    if (old == 3) events_.BecameAlive();
}
std::int32_t CombatLiveStats::SetCurrentStat(std::uint32_t index, std::int32_t requested) {
    if (index >= 10) return static_cast<std::int32_t>(index);
    const auto previous = CurrentStat(index);
    if (previous != requested) {
        if (index == 4) events_.MirrorCurrentStat4(requested);
        (void)PlayerPropertyValidator::Set(properties_, index, requested);
        if (index == 7) UpdateHealth();
        events_.CurrentStatChanged(index, previous, requested);
    }
    if (index == 7) UpdateHealth();
    return CurrentStat(index);
}
std::int32_t CombatLiveStats::AddCurrentStat(std::uint32_t index, std::int32_t delta) {
    const auto bits = std::bit_cast<std::uint32_t>(CurrentStat(index)) +
                      std::bit_cast<std::uint32_t>(delta);
    return SetCurrentStat(index, std::bit_cast<std::int32_t>(bits));
}
void CombatLiveStats::SetValidatedRaw(std::uint32_t index,std::uint32_t value) {
    (void)PlayerPropertyValidator::Set(properties_,index,std::bit_cast<std::int32_t>(value));
}
void CombatLiveStats::WriteCurrentRaw(std::uint32_t index,std::uint32_t value) {
    if(index>=10)throw std::out_of_range("invalid Combat current stat");
    properties_.words[51+index]=value;
}
std::int32_t CombatLiveStats::RefreshHealth() { UpdateHealth(); return health_state_; }
}
