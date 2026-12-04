#include "combat_system_end.h"
#include "combat_host_services.h"
#include "core/combat/combat_system_end_combat.h"
#include "core/combat/roster_retirement.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_attack_actions.h"
#include "core/combat/combat_target_command_owner.h"
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
struct ChapterCombatSystemEnd::Impl final : ICombatSystemEndRuntime {
    portable::ChapterCombatSystemOwner& system;
    portable::CombatTargetCommandOwner& target;
    portable::CombatAttackActions& attacks;
    portable::ChapterCombatRosterRetirement& roster;
    ChapterCombatConsoleQueue& console;
    RetireBorrowers retire_borrowers;
    CleanupGameObject cleanup_game_object;
    RestoreRenderCallback restore_render_callback;
    bool running{};
    Impl(portable::ChapterCombatSystemOwner& s,portable::CombatTargetCommandOwner& t,
         portable::CombatAttackActions& a,portable::ChapterCombatRosterRetirement& r,
         ChapterCombatConsoleQueue& c,RetireBorrowers b,CleanupGameObject g,RestoreRenderCallback restore)
        :system(s),target(t),attacks(a),roster(r),console(c),retire_borrowers(std::move(b)),
         cleanup_game_object(std::move(g)),restore_render_callback(std::move(restore)){
        if(!retire_borrowers || !cleanup_game_object || !restore_render_callback)
            throw std::invalid_argument("Combat end requires live actor, effect and render owners");
    }
    std::uint32_t ReadWord(std::uint32_t address) override {
        if(address!=system.Token()+424u && address!=system.Token()+428u)
            throw std::invalid_argument("foreign Combat end read");
        return system.ReadWord(address);
    }
    void WriteWord(std::uint32_t address,std::uint32_t value) override {
        if(address!=system.Token()+388u && address!=system.Token()+392u && address!=system.Token()+508u)
            throw std::invalid_argument("foreign Combat end word");
        system.WriteWord(address,value);
    }
    void WriteByte(std::uint32_t address,std::uint8_t value) override {
        if(address!=system.Token()+516u)throw std::invalid_argument("foreign Combat end byte");
        system.WriteByte(address,value);
    }
    void DispatchActorEnd(std::uint32_t owner) override {
        if(owner!=system.Token())throw std::invalid_argument("foreign Combat target reset");
        target.ResetCommandState();
        // The host selector owns an actor lease that must end before roster retirement.
        target.Cancel();
    }
    void DeinitializeGameObject(std::uint32_t object) override {
        if(!object || object!=system.ReadWord(system.Token()+424u))
            throw std::invalid_argument("foreign Combat effect game object");
        attacks.Clear();retire_borrowers();cleanup_game_object(object);
    }
    std::uint32_t GetActorManager() override{throw std::logic_error("Combat end uses actual roster owner");}
    void DestructActorManager(std::uint32_t) override{throw std::logic_error("Combat end uses actual roster owner");}
    void ClearCombatRosters() override{roster.Run();}
    std::uint32_t GetConsole() override{return console.Console();}
    void ResetConsole(std::uint32_t object) override {
        if(!object || object!=console.Console())throw std::invalid_argument("foreign Combat end console");
        console.Reset();
    }
    void SetRenderCallback(std::uint32_t callback) override{restore_render_callback(callback);}
    void InitializeStrings(std::uint32_t tail) override {
        if(tail!=system.Token()+432u)throw std::invalid_argument("foreign Combat end configuration");
        system.ResetConfigurationTail();
    }
};
ChapterCombatSystemEnd::ChapterCombatSystemEnd(portable::ChapterCombatSystemOwner& s,
    portable::CombatTargetCommandOwner& t,portable::CombatAttackActions& a,
    portable::ChapterCombatRosterRetirement& r,ChapterCombatConsoleQueue& c,
    RetireBorrowers b,CleanupGameObject g,RestoreRenderCallback restore)
    :impl_(std::make_unique<Impl>(s,t,a,r,c,std::move(b),std::move(g),std::move(restore))){}
ChapterCombatSystemEnd::~ChapterCombatSystemEnd()=default;
void ChapterCombatSystemEnd::Run(std::uint32_t system){
    auto& p=*impl_;
    if(system!=p.system.Token() || p.running)
        throw std::logic_error("Combat end requires its live System and no reentry");
    struct Guard{bool& value;~Guard(){value=false;}} guard{p.running};p.running=true;
    (void)CombatSystemEndCombat::End(system,p);
}
}
