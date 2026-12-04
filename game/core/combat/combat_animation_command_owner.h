#pragma once

#include "core/combat/combat_animation_command_processor.h"
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace pal4 { class NativeScriptEventRouter; }
namespace pal4::portable {
class ObjectMemory;
class CombatActorRegistry;
class EffectPlayback;

// One per live Combat effect group. Payloads exist only during synchronous
// effect_message dispatch and share the System owner's logical memory domain.
class CombatEffectMessageOwner final {
public:
    CombatEffectMessageOwner(ObjectMemory&,EffectPlayback&,NativeScriptEventRouter&);
    ~CombatEffectMessageOwner();
    CombatEffectMessageOwner(const CombatEffectMessageOwner&)=delete;
    CombatEffectMessageOwner& operator=(const CombatEffectMessageOwner&)=delete;
    [[nodiscard]] bool OwnsEffectEvent(std::uint32_t) const noexcept;
    [[nodiscard]] CombatEffectHandle ReadEffectEvent(std::uint32_t) const;
    [[nodiscard]] std::string ReadEffectText(std::uint32_t) const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};

enum class CombatAnimationTaskKind { physical, message };
// One per message child; task+96..215 remains the authoritative five slots.
// Task, registry, effect group and frame-scale owner outlive this object.
class CombatAnimationCommandOwner final {
public:
    CombatAnimationCommandOwner(ObjectMemory&,CombatActorRegistry&,EffectPlayback&,
                                float& frame_scale,std::uint32_t task,
                                CombatAnimationTaskKind kind=CombatAnimationTaskKind::physical);
    ~CombatAnimationCommandOwner();
    CombatAnimationCommandOwner(const CombatAnimationCommandOwner&)=delete;
    CombatAnimationCommandOwner& operator=(const CombatAnimationCommandOwner&)=delete;
    void Process(std::uint32_t task,std::string_view command);
    [[nodiscard]] bool SlotActive(std::uint32_t slot);
    void ReleaseSlot(std::uint32_t slot);
    void SyncAttachments();
    void ReleaseTask(std::uint32_t task);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
} // namespace pal4::portable
