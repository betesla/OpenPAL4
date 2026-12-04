#pragma once

#include "core/combat/combat_system_lifecycle.h"
#include "core/combat/combat_system_start.h"
#include "core/combat/combat_system_update.h"
#include "core/objects/object_memory.h"
#include "core/scripting/script_combat_config.h"

namespace pal4::portable {

// Owns the System identity, scalar configuration and the one typed frame state.
// The remaining System members still require their respective real owners.
class ChapterCombatSystemOwner final : public ICombatConfigurationState,
                                       public ICombatSystemStartFieldsRuntime,
                                       private ICombatSystemLifecycleRuntime {
public:
    ChapterCombatSystemOwner();
    ~ChapterCombatSystemOwner() override;
    ChapterCombatSystemOwner(const ChapterCombatSystemOwner&) = delete;
    ChapterCombatSystemOwner& operator=(const ChapterCombatSystemOwner&) = delete;

    ObjectMemory& Memory() noexcept { return memory_; }
    std::uint32_t Token() const noexcept { return token_; }
    CombatSystemFrameState& Frame() noexcept { return image_.frame; }
    void InitializeRequest(std::uint32_t mode);
    // Original 579770 tail reset, used by 575ED0 after Combat ends.
    void ResetConfigurationTail();

    std::uint32_t CombatSystem() override { return token_; }
    std::uint32_t ReadWord(std::uint32_t address) override;
    std::uint8_t ReadByte(std::uint32_t address) override;
    void WriteWord(std::uint32_t address, std::uint32_t value) override;
    void WriteByte(std::uint32_t address, std::uint8_t value) override;
    CombatConfigText ReadTextProperty(std::uint32_t address) override;
    void ApplyConfiguration(const CombatConfigSnapshot&) override;
    std::uint32_t ReleaseText(CombatConfigText&, std::uint32_t) noexcept override;
    void SetText(CombatConfigTextSlot, std::string_view) override;
    CombatConfigSnapshot Snapshot() const override;

private:
    std::uint32_t Allocate(std::uint32_t bytes) override;
    std::uint32_t Construct(std::uint32_t object) override;
    void Destruct(std::uint32_t object) override;
    std::uint32_t Free(std::uint32_t object) override;
    void CheckAddress(std::uint32_t address, std::uint32_t size) const;

    struct Image { std::array<std::byte, 500> prefix{}; CombatSystemFrameState frame{}; };
    static_assert(sizeof(Image) == CombatSystemLifecycle::kObjectBytes);
    static_assert(offsetof(Image, frame) == 500u);
    Image image_;
    ObjectMemory memory_;
    std::uint32_t token_{};
    std::array<CombatConfigText, 3> texts_{};
};
} // namespace pal4::portable
