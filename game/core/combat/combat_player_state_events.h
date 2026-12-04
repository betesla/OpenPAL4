#pragma once
#include "core/combat/combat_live_stats.h"
#include "core/combat/combat_monster_state_events.h"
#include <cstdint>
#include <memory>
namespace pal4 {class NativeScriptEventRouter;}
namespace pal4::portable {
class CombatActorRegistry;class CombatPlayerModel;
class ICombatPlayerStateServices {
public:
    virtual ~ICombatPlayerStateServices()=default;
    virtual void MirrorLevel(CombatPlayerModel&,std::uint32_t actor,std::int32_t value)=0;
    virtual void BecomeAlive(CombatPlayerModel&,std::uint32_t actor)=0;
};

// Optional registration lifecycle for a PlayerBinding's stat receiver.
class ICombatPlayerStatBinding {
public:
    virtual ~ICombatPlayerStatBinding()=default;
    virtual void BindActor(CombatActorRegistry&,std::uint32_t,CombatPlayerModel&)=0;
    virtual void UnbindActor(CombatActorRegistry&,std::uint32_t,CombatPlayerModel&)=0;
};

// Each Receiver wraps the actual existing level/alive/stat callbacks. The
// wrapped callbacks, router and owner must outlive every bound Player model.
class CombatPlayerStateEvents final {
public:
    explicit CombatPlayerStateEvents(pal4::NativeScriptEventRouter&);
    ~CombatPlayerStateEvents();
    CombatPlayerStateEvents(const CombatPlayerStateEvents&)=delete;
    CombatPlayerStateEvents& operator=(const CombatPlayerStateEvents&)=delete;
    ICombatLiveStatEvents& Receiver(std::uint32_t slot,ICombatLiveStatEvents& actual);
    ICombatLiveStatEvents& Receiver(std::uint32_t slot,ICombatPlayerStateServices& actual);
    [[nodiscard]] bool OwnsCurrentPayload(std::uint32_t token) const noexcept;
    [[nodiscard]] const CombatStatEventRecord& Record(std::uint32_t token) const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
