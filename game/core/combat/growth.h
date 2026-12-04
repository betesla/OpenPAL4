#pragma once
#include "core/combat/rewards.h"
#include <functional>
#include <memory>

namespace pal4::portable {
class ChapterCombatGrowth final : public IChapterCombatRewardGrowth {
public:
    ChapterCombatGrowth(CombatStartOwner&,CombatSkillExecution&,
                        const OriginalDatabaseCatalogs&,std::span<const UpgradeRecord>,
                        std::function<std::uint32_t()> focus);
    ~ChapterCombatGrowth() override;
    std::uint32_t FocusActor() const override;
    void UpdatePlayerGrowth(std::uint32_t actor) override;
    std::vector<std::uint32_t> LearnPlayerStunts(std::uint32_t actor) override;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
