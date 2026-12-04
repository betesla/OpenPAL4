#pragma once

#include "core/scene/application_states.h"
#include <stdexcept>

namespace pal4::portable {
class ChapterCombatSystemOwner;
inline void ValidateCombatReturnMonsterOwner(bool bound,bool verified_empty,bool catalog_empty) {
    if(!bound && !(verified_empty && catalog_empty))
        throw std::logic_error("scene return monster owner is missing or unverified");
}

// Bound for the application's lifetime; both borrowed owners must outlive it.
class ChapterCombatEndServices final : public IChapterSceneResultConsumer {
public:
    ChapterCombatEndServices(ChapterHost&,ChapterCombatSystemOwner&);
    ~ChapterCombatEndServices() override;
    ChapterCombatEndServices(const ChapterCombatEndServices&)=delete;
    ChapterCombatEndServices& operator=(const ChapterCombatEndServices&)=delete;
    void ConsumeCombatResult(const ChapterSceneResultSnapshot&) override;
private:
    ChapterHost& host_;
    ChapterCombatSystemOwner& system_;
    ChapterApplicationStates& states_;
};
}
