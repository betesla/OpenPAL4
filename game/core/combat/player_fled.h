#pragma once
#include "core/combat/quick_end.h"
#include <functional>
#include <memory>

namespace pal4 {class NativeScriptEventRouter;}
namespace pal4::portable {
class ChapterCombatSystemOwner;class CombatStartOwner;class CombatSkillExecution;
class CombatSystemManagerEvents;class CombatActorActionEvents;class ChapterCombatStatsActors;

// Player slot552 and the Player branch of the original ae_fleed listener.
// All borrowed owners must outlive this object.
class ChapterCombatPlayerFled final : public ICombatQuickEndFled {
public:
    ChapterCombatPlayerFled(ChapterCombatSystemOwner&,CombatStartOwner&,CombatSkillExecution&,
        CombatSystemManagerEvents&,CombatActorActionEvents&,ChapterCombatStatsActors&,NativeScriptEventRouter&);
    ~ChapterCombatPlayerFled();
    ChapterCombatPlayerFled(const ChapterCombatPlayerFled&)=delete;
    ChapterCombatPlayerFled& operator=(const ChapterCombatPlayerFled&)=delete;
    void Fled(std::uint32_t actor) override;
    void BindMonsterFled(std::function<void(std::uint32_t)> callback);
    void Close();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
