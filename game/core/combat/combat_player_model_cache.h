#pragma once
#include "core/combat/combat_model_binding.h"
#include <memory>
#include <functional>
#include <source_location>
namespace pal4 {class NativeScriptEventRouter;}

namespace pal4::portable {
class CombatPlayerModel;
// The implementation must apply the real Player equipment/hand state.
class IPlayerCacheActivation {
public:
    virtual ~IPlayerCacheActivation()=default;
    virtual void RefreshEquipment(CombatPlayerModel&,ICombatSceneModel&)=0;
};

// Owns checked-out models locally until Close; pool and registry outlive it.
class CombatPlayerModelCache final {
public:
    ~CombatPlayerModelCache();
    CombatPlayerModelCache(const CombatPlayerModelCache&)=delete;
    CombatPlayerModelCache& operator=(const CombatPlayerModelCache&)=delete;
    void Activate();
    void DeactivateCurrent();
    void LeaveStage(pal4::NativeScriptEventRouter&);
    void Close();
    [[nodiscard]] bool Active() const noexcept;
    [[nodiscard]] bool OwnsLease() const noexcept;
    [[nodiscard]] std::size_t CachedCount() const noexcept;
    [[nodiscard]] CombatBoundModelView Current(std::source_location caller = std::source_location::current());
    [[nodiscard]] ICombatSceneModel& CurrentSceneModel();
    // A dedicated stunt body must be active before subscribing to its AMF events.
    void PrepareStunt(std::string_view action);
    void PlayAction(std::string_view action,std::uint8_t flag,const std::function<void()>& touch_skill_system);
    void RestoreRequestedModel(pal4::NativeScriptEventRouter&,const std::function<void()>& touch_skill_system);
private:
    friend class CombatPlayerModel;
    friend class CombatStageEntry;
    void EnterStage(pal4::NativeScriptEventRouter&,std::uint32_t slot);
    CombatPlayerModelCache(CombatActorRegistry&,std::uint32_t,CombatModelPool&,IPlayerCacheActivation&);
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
