#pragma once
#include "core/combat/combat_actor_registry.h"
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>
namespace pal4 { class IStuntTaskRuntime; class IStuntActionTaskRuntime; class IEventSubscriptionRuntime; }
namespace pal4::portable {
struct OriginalCombatRecord;
struct CombatStuntEffectRecord {
    std::uint32_t id{},attached_skill{},rage_cost{},money_cost{},target_kind{};
    std::array<std::uint32_t,5> item_ids{},item_counts{};
    static CombatStuntEffectRecord FromOriginal(const OriginalCombatRecord&);
};
struct CombatStuntEffectServices {
    std::function<void(std::uint32_t,std::uint32_t,std::uint32_t)> notify_stunt;
    std::function<void(std::uint32_t,std::uint32_t,std::int32_t)> change_stat;
    std::function<void(std::uint32_t,std::int32_t)> change_money;
    std::function<std::uint32_t(std::uint32_t,std::uint32_t,std::int32_t)> change_item;
    std::function<float()> group_scale;
    std::function<std::vector<std::uint32_t>(std::uint32_t)> same_stage;
    std::function<bool(std::uint32_t)> eligible;
    std::function<bool(std::uint32_t,std::uint32_t)> allows_action;
    std::function<bool(std::uint32_t)> ready;
    std::function<void(std::uint32_t,std::uint32_t,std::uint32_t)> notify_hit;
    std::function<void(std::uint32_t,std::uint32_t,std::uint32_t)> trigger_skill;
    std::function<std::uint32_t(std::uint32_t,std::uint32_t)> set_state12;
    std::function<std::uint32_t(std::uint32_t)> set_state_one;
};
// Shared StuntTask cost and impact, called by the actual StuntActionTask owner.
class CombatStuntEffect final {
public:
    CombatStuntEffect(CombatActorRegistry&,CombatStuntEffectServices);
    ~CombatStuntEffect();
    CombatStuntEffect(const CombatStuntEffect&)=delete;
    CombatStuntEffect& operator=(const CombatStuntEffect&)=delete;
    void Begin(CombatStuntEffectRecord,std::uint32_t source,std::uint32_t target);
    // Bind before Prepare when the shared StuntActionTask owns the embedded
    // task image and original Stunt record token. The actor address mapping
    // must match this runtime's registry-backed mapping.
    void BindEmbedded(std::uint32_t task,std::uint32_t record);
    pal4::IStuntTaskRuntime& EmbeddedRuntime();
    std::uint8_t StartAction(std::uint32_t child,pal4::IStuntActionTaskRuntime&,pal4::IEventSubscriptionRuntime&);
    std::uint32_t Prepare();
    std::uint8_t Impact();
    std::uint8_t ImpactTarget(std::uint32_t target);
    [[nodiscard]] float Scale() const;
    void Close();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
