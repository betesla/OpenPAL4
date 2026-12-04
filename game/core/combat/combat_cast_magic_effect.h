#pragma once
#include "core/combat/combat_actor_registry.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>
namespace pal4 {class ICastMagicTaskRuntime;class IMagicActionTaskRuntime;class IEventSubscriptionRuntime;}
namespace pal4::portable {
struct OriginalCombatRecord;class ObjectMemory;
struct CombatCastMagicRecord {
    std::uint32_t id{},element{},attached_skill{},mp_cost{},target_kind{};
    float hit_extra{};
    static CombatCastMagicRecord FromOriginal(const OriginalCombatRecord&);
};
// Operations are the original actor virtual calls, backed by the live actor,
// stat, skill and effect owners. They must remain valid during dispatch.
struct CombatCastMagicServices {
    std::function<void(std::uint32_t,std::uint32_t,std::uint32_t)> notify_cast;
    std::function<int(std::uint32_t,std::uint32_t,std::int32_t)> change_stat;
    std::function<float(std::uint32_t)> formula;
    std::function<std::vector<std::uint32_t>(std::uint32_t)> same_stage;
    std::function<bool(std::uint32_t)> eligible;
    std::function<bool(std::uint32_t)> allows_magic;
    std::function<bool(std::uint32_t,std::uint32_t,float)> check_dodge;
    // Slots 488/512 carry actor IDs; 488's second word is the Magic ID.
    // Slot 264 carries attached Skill ID and target ID, slot 260 carries the
    // trigger and actor ID, slot 340 carries the source ID, and slot 396
    // carries its original scalar mode. Slots 136/144 query actor state.
    std::function<int(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t)> actor_call;
};
// Shared 558E30 cast logic only. The real MagicActionTask effect/animation
// owner decides when to prepare and when each impact callback occurs.
class CombatCastMagicEffect final {
public:
    CombatCastMagicEffect(CombatActorRegistry&,CombatCastMagicServices);
    ~CombatCastMagicEffect();
    CombatCastMagicEffect(const CombatCastMagicEffect&)=delete;
    CombatCastMagicEffect& operator=(const CombatCastMagicEffect&)=delete;
    void Begin(CombatCastMagicRecord,std::uint32_t source,std::uint32_t target);
    void BindEmbedded(std::uint32_t task,std::uint32_t record,ObjectMemory&);
    [[nodiscard]] pal4::ICastMagicTaskRuntime& EmbeddedRuntime();
    std::uint8_t StartAction(std::uint32_t child,pal4::IMagicActionTaskRuntime&,pal4::IEventSubscriptionRuntime&);
    int Prepare();
    void ProcessQuick();
    int Impact(int mode);
    int ImpactTarget(std::uint32_t target,int mode);
    [[nodiscard]] float Scale() const;
    void Close();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
