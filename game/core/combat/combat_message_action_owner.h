#pragma once
#include <cstdint>
#include <memory>
#include <string_view>

namespace pal4 { class NativeScriptEventRouter; }
namespace pal4::portable {
class ActorPlayback;
class CombatActorRegistry;
class ObjectMemory;

// All callbacks operate on real task/effect owners and are synchronous. They
// and the playback must outlive the binding, including Stop and exceptional exit.
class ICombatMessageActionServices {
public:
    virtual ~ICombatMessageActionServices() = default;
    virtual ActorPlayback& Playback(std::uint32_t actor) = 0;
    // A registered actor without a model child has no animation message source.
    virtual ActorPlayback* AnimationPlayback(std::uint32_t actor) {return &Playback(actor);}
    virtual void BeginEffects(std::uint32_t task) = 0;
    virtual void ReleaseEffects(std::uint32_t task) = 0;
    virtual bool OwnsEffectEvent(std::uint32_t event) const = 0;
    virtual std::uint8_t PlayAction(std::uint32_t task, std::uint32_t actor,
                                    std::string_view action) = 0;
    virtual bool AnimationComplete(std::uint32_t task, std::uint32_t actor,
                                   std::string_view action) = 0;
    virtual bool EffectSlotActive(std::uint32_t slot) = 0;
    virtual void HandleEffectEvent(std::uint32_t slot, std::uint32_t context,
                                   bool active) = 0;
    virtual std::uint32_t ProcessCommand(std::uint32_t task, std::string_view name) = 0;
    virtual std::uint32_t ProcessEffectMessage(std::uint32_t task, std::uint32_t first,
        std::uint32_t second, std::uint32_t payload) = 0;
};

class CombatMessageActionOwner final {
public:
    CombatMessageActionOwner(ObjectMemory&, CombatActorRegistry&, NativeScriptEventRouter&);
    ~CombatMessageActionOwner();
    CombatMessageActionOwner(const CombatMessageActionOwner&) = delete;
    CombatMessageActionOwner& operator=(const CombatMessageActionOwner&) = delete;
    // task+60 contains actor_address. Both the logical task image and actor
    // identity must be live until the caller stops or releases the binding.
    std::uint8_t Start(std::uint32_t task, std::uint32_t actor_id,
        std::uint32_t actor_address, std::string_view action, ICombatMessageActionServices&);
    bool Complete(std::uint32_t task);
    void Stop(std::uint32_t task, std::uint32_t context);
    // For tasks whose original completion bypasses StopAction. ReleaseEffects
    // performs the task's actual effect-slot destruction.
    void Release(std::uint32_t task);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
