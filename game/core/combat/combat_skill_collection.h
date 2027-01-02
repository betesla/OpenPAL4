#pragma once

#include <cstdint>
#include <vector>

namespace pal4::portable {

enum class CombatSkillContextKind : std::uint8_t { combat_actor, copied_scene_self };

// Context identifies the caller-owned source of a Combat skill record.
struct CombatOwnedSkill {
    std::int32_t id{};
    std::uint64_t context{};
    bool permanent{};
    std::uint32_t elapsed{};
    bool tombstone{};
    CombatSkillContextKind context_kind{CombatSkillContextKind::combat_actor};
    bool operator==(const CombatOwnedSkill&) const = default;
};

class ICombatSkillRemovalEvents {
public:
    virtual ~ICombatSkillRemovalEvents() = default;
    virtual void SkillRemoved(const CombatOwnedSkill&) = 0;
};

class CombatSkillCollection final {
public:
    void Adopt(CombatOwnedSkill skill);
    void Cleanup(ICombatSkillRemovalEvents& events);
    void MarkTimedRemoved(std::size_t index);
    void MarkPermanentRemoved(std::size_t index);
    void AdvanceTimedCounter(std::size_t index,std::uint32_t elapsed);
    void EraseForRefresh(bool permanent,std::size_t index,ICombatSkillRemovalEvents& events);
    void CompactRemoved();
    [[nodiscard]] bool Empty() const noexcept {
        return timed_.empty() && permanent_.empty();
    }
    [[nodiscard]] const std::vector<CombatOwnedSkill>& Timed() const noexcept {
        return timed_;
    }
    [[nodiscard]] const std::vector<CombatOwnedSkill>& Permanent() const noexcept {
        return permanent_;
    }
    [[nodiscard]] std::uint64_t Generation() const noexcept { return generation_; }
private:
    std::vector<CombatOwnedSkill> timed_, permanent_;
    std::uint64_t generation_{};
    bool cleaning_{};
};

} // namespace pal4::portable
