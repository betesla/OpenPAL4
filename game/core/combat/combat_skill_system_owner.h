#pragma once

#include "core/combat/original_combat_data.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace pal4 {
class RandomNumberGenerator;
}

namespace pal4::portable {

class ICombatSkillExecutionCallbacks {
public:
    virtual ~ICombatSkillExecutionCallbacks() = default;
    virtual void ActorEvent(std::uint32_t slot, std::uint32_t actor,
                            std::uint32_t skill, std::uint32_t skill_id,
                            std::uint32_t target) = 0;
    virtual void TargetEvent(std::uint32_t slot, std::uint32_t target,
                             std::uint32_t actor, std::uint32_t skill,
                             std::uint32_t skill_id) = 0;
    virtual void InvokeCallback(std::uint32_t callback, std::uint32_t skill,
                                std::uint32_t context, std::uint32_t actor,
                                std::uint32_t target) = 0;
};

// Owns the portable logical image for the shared SkillSystem lifecycle and a
// Skill-record view built from the original combat database. Callback tokens
// remain identities; actor callback execution is a separate provider.
class CombatSkillSystemOwner final {
public:
    using TimeSource = std::function<std::uint32_t()>;

    CombatSkillSystemOwner(const OriginalCombatData&, RandomNumberGenerator&,
                           std::filesystem::path output_directory,
                           TimeSource = {});
    ~CombatSkillSystemOwner();
    CombatSkillSystemOwner(const CombatSkillSystemOwner&) = delete;
    CombatSkillSystemOwner& operator=(const CombatSkillSystemOwner&) = delete;

    [[nodiscard]] std::uint32_t Construct();
    void Destroy();
    [[nodiscard]] bool IsConstructed() const noexcept;
    [[nodiscard]] std::uint32_t SkillSystemAddress() const;
    [[nodiscard]] std::uint32_t FindSkill(std::int32_t id) const;
    [[nodiscard]] std::uint32_t ReadSkillWord(std::uint32_t address) const;
    [[nodiscard]] std::uint8_t ReadSkillByte(std::uint32_t address) const;
    [[nodiscard]] std::uint32_t FindCallback(std::int32_t id) const;
    [[nodiscard]] const OriginalCombatData& OriginalData() const noexcept;
    [[nodiscard]] std::vector<std::pair<std::int32_t, std::uint32_t>>
        CallbackVector() const;
    [[nodiscard]] std::uint32_t PropertyEvent(std::uint32_t index) const;
    [[nodiscard]] std::uint32_t Seed() const noexcept;
    // The generator borrowed at construction; all Combat calculators must
    // consume this same sequence.
    [[nodiscard]] RandomNumberGenerator& Random() const noexcept;
    [[nodiscard]] std::size_t SkillCount() const noexcept;
    [[nodiscard]] std::size_t PropertyEventCount() const noexcept;
    void BindExecution(ICombatSkillExecutionCallbacks&);
    void UnbindExecution(ICombatSkillExecutionCallbacks&);
    void RegisterExecutionToken(ICombatSkillExecutionCallbacks&,std::uint32_t token);
    void UnregisterExecutionToken(ICombatSkillExecutionCallbacks&,std::uint32_t token);
    void ProcessSkillById(std::int32_t skill_id, std::uint32_t context,
                          std::uint32_t actor, std::uint32_t target);
    // For shared callers that already resolved a Skill record. FUNCTION at
    // record+16 is the callback key, not the database Skill ID.
    void ProcessSkillRecord(std::uint32_t skill_record,
                            std::uint32_t context, std::uint32_t actor,
                            std::uint32_t target,
                            ICombatSkillExecutionCallbacks* explicit_owner=nullptr);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace pal4::portable
