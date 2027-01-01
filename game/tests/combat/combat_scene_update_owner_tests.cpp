#include "core/combat/combat_scene_update_owner.h"
#include "core/combat/encounter_scope.h"
#include "core/mods/battle_port.h"
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace pal4;
using namespace pal4::portable;
struct Services final : ICombatSystemFrameUpdateServices, ICombatSceneUpdateHost {
    CombatSystemFrameState state{false,0u,7u,0.f,0u};
    std::uint32_t final_result{};
    std::vector<std::string_view> events;
    std::uint32_t next{};
    std::optional<bool> won;
    bool reject_transition{};

    [[noreturn]] static void Unexpected() { throw std::logic_error("unexpected frame phase"); }
    std::uint32_t RandomNumber() override { Unexpected(); }
    std::uint32_t CreateQuickEndIterator(std::uint32_t) override { Unexpected(); }
    std::int32_t GetCandidateCount(std::uint32_t) override { Unexpected(); }
    std::uint32_t GetCandidateActor(std::uint32_t) override { Unexpected(); }
    void RunCandidateAction(std::uint32_t) override { Unexpected(); }
    void ReleaseCandidate(std::uint32_t,std::uint32_t) override { Unexpected(); }
    void UpdateTimedEffects(float) override { Unexpected(); }
    void UpdateActorData(float) override { Unexpected(); }
    void DispatchSystemUpdate(float) override { Unexpected(); }
    void UpdateConsoleAnimation(float) override { Unexpected(); }
    void UpdateWorldAndInput(float) override { Unexpected(); }
    void UpdateGameObject(float) override { Unexpected(); }
    void CloseCombatUi(std::uint32_t) override { events.push_back("close"); }
    void EndCombat(std::uint32_t) override { events.push_back("end"); state.result=final_result; }
    void DispatchScriptEvent(std::string_view name,std::uint32_t result) override {
        if(name!="close_system" || result!=final_result) Unexpected();
        events.push_back("event");
    }
    void UpdateCombatUi(double delta) override {
        if(delta!=0.125) Unexpected();
        events.push_back("ui");
    }
    void CleanupCombatScriptCache() override { events.push_back("cleanup"); }
    void RequestCombatTransition(std::uint32_t state_id,std::optional<bool> result) override {
        if(reject_transition) throw std::runtime_error("transition rejected");
        events.push_back("transition"); next=state_id; won=result;
    }
};
void Check(bool ok) { if(!ok) throw std::logic_error("Combat result ordering or payload mismatch"); }
}
int main() try {
    Services services;
    CombatSceneUpdateOwner owner(12u,0u,services.state,services,services);
    {
        struct Replacement final:mods::BattlePort {
            bool running{true};
            int steps{};
            std::vector<mods::BattleLabel> rows;
            bool advance(CombatSystemFrameState& frame,float dt) override{
                if(frame.phase!=2 || !running)return false;
                Check(dt==.125f);++steps;return true;
            }
            bool visible()const noexcept override{return running;}
            const std::vector<mods::BattleLabel>& labels()const noexcept override{return rows;}
            void input(mods::BattleInput)noexcept override{}
        } battle;
        services.state.phase=2;
        mods::battlePort=&battle;
        (void)CombatSceneUpdate::Advance(.125f,owner);
        Check(battle.steps==1 && services.events.empty() && services.state.elapsed==0);
        battle.running=false;
        services.state.phase=7;
        (void)CombatSceneUpdate::Advance(.125f,owner);
        Check(battle.steps==1 && services.events==std::vector<std::string_view>{"close","end","event","ui","transition"});
        mods::battlePort=nullptr;
        services.events.clear();
    }
    services.reject_transition=true;
    try { (void)CombatSceneUpdate::Advance(0.125f,owner); Check(false); }
    catch(const std::runtime_error&) {}
    services.reject_transition=false;
    services.events.clear();
    (void)CombatSceneUpdate::Advance(0.125f,owner);
    Check(services.next==1 && services.won==false);
    Check(services.events==std::vector<std::string_view>{"close","end","event","ui","transition"});
    services.state.alternate=true;
    services.events.clear();
    (void)CombatSceneUpdate::Advance(0.125f,owner);
    Check(services.next==7 && !services.won);
    Check(services.events==std::vector<std::string_view>{"close","end","event","ui","cleanup","transition"});
    // Same original defeat, but the scoped caller still owns its stack.
    encounterReturnFrame=&services.state;
    services.events.clear();
    (void)CombatSceneUpdate::Advance(0.125f,owner);
    Check(services.next==1 && services.won==false && services.state.alternate);
    Check(services.events==std::vector<std::string_view>{"close","end","event","ui","transition"});
    encounterReturnFrame=nullptr;
    services.events.clear();
    (void)CombatSceneUpdate::Advance(0.125f,owner);
    Check(services.next==7 && !services.won);
    services.final_result=2u;
    (void)CombatSceneUpdate::Advance(0.125f,owner);
    Check(services.next==1 && services.won==true);
    std::cout << "Combat scene update owner result contract passed\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
