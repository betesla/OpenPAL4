#pragma once
#include <cstdint>
#include <memory>
namespace pal4 {class NativeScriptEventRouter;}
namespace pal4::portable {
class ChapterCombatSystemOwner;class CombatActorRegistry;class CombatActorStateQueries;
class CombatJointEventOwner;class CombatSkillExecution;class CombatStageEntry;class CombatSystemManagerEvents;
class ICombatMonsterAi {
public: virtual ~ICombatMonsterAi()=default;virtual void Process(std::uint32_t actor)=0;
};
// All borrowed owners, including the actual AI action producer, outlive this subscription.
class CombatMonsterReadyOwner final {
public:
    CombatMonsterReadyOwner(ChapterCombatSystemOwner&,CombatActorRegistry&,CombatActorStateQueries&,
        CombatJointEventOwner&,CombatSkillExecution&,CombatStageEntry&,CombatSystemManagerEvents&,
        pal4::NativeScriptEventRouter&,ICombatMonsterAi&);
    ~CombatMonsterReadyOwner();
    CombatMonsterReadyOwner(const CombatMonsterReadyOwner&)=delete;
    CombatMonsterReadyOwner& operator=(const CombatMonsterReadyOwner&)=delete;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
