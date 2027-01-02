#pragma once
#include "core/combat/combat_stage_entry.h"
#include "core/combat/request_config.h"
#include <array>
#include <span>
#include <stdexcept>

namespace pal4::portable {
class EquipmentInventory;
// The host supplies real skill/effect/motion and actor-entry owners. These
// methods must perform the original preparation and complete 52CFD0 entry.
class ICombatActorStartServices {
public:
    virtual ~ICombatActorStartServices()=default;
    virtual void ValidateReady()=0;
    virtual void PreparePlayerSource(std::uint32_t source_index)=0;
    virtual void PrepareMonster(CombatMonsterModel&,std::uint32_t actor)=0;
    virtual void PreparePlayer(CombatPlayerModel&,std::uint32_t actor)=0;
    virtual void InitializeMonster(CombatMonsterModel&,std::uint32_t actor,std::uint32_t slot,CombatStageEntry&)=0;
    virtual void ApplyMonsterEntrySkill(std::uint32_t,std::uint32_t){
        throw std::logic_error("Monster entry skill owner is not bound");
    }
    virtual void InitializePlayer(CombatPlayerModel&,std::uint32_t actor,std::uint32_t slot,CombatStageEntry&)=0;
};

// Created after world, stage, and system subscribers are installed. Borrowed
// owners and activation/stat services must outlive creation and their actors.
class CombatActorStart final {
public:
    // Span storage must remain stable until CreatePlayers completes.
    CombatActorStart(CombatRoster&,CombatActorRegistry&,CombatStageEntry&,
                     pal4::NativeScriptEventRouter&,const ChapterCombatRequestConfig&,
                     const PlayerRoster&,std::span<const EquipmentInstance>,
                     std::array<CombatRoster::PlayerBinding,4>,ICombatActorStartServices&);
    // Resolve the live inventory at CreatePlayers; the owner must outlive this object.
    CombatActorStart(CombatRoster&,CombatActorRegistry&,CombatStageEntry&,
                     pal4::NativeScriptEventRouter&,const ChapterCombatRequestConfig&,
                     const PlayerRoster&,const EquipmentInventory&,
                     std::array<CombatRoster::PlayerBinding,4>,ICombatActorStartServices&);
    ~CombatActorStart();
    CombatActorStart(const CombatActorStart&)=delete;
    CombatActorStart& operator=(const CombatActorStart&)=delete;
    void CreateMonsters(std::uint32_t config,std::int32_t count);
    void CreateSummonedMonster(std::int32_t id);
    void CreatePlayers();
    void InitializeReplacement(std::uint32_t actor,std::uint32_t slot);
    [[nodiscard]] bool HasPlayers() const noexcept;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
