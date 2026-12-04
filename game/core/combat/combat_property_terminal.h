#pragma once
#include "core/combat/use_property_task.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <vector>
namespace pal4::portable {
struct OriginalDatabaseCatalogs;
struct CombatPropertyRecord {std::uint32_t id{},target{},skill{},ai_type{};};
// Original Property table fields used by command targeting and terminal task.
class CombatPropertyCatalog final {
public:
 explicit CombatPropertyCatalog(const OriginalDatabaseCatalogs&);
 [[nodiscard]] const CombatPropertyRecord* Find(std::uint32_t id)const noexcept;
private:std::map<std::uint32_t,CombatPropertyRecord> records_;
};
// The owning animated action domain supplies the real actor/event/effect
// services; callbacks must remain live through completion of the child task.
struct CombatPropertyServices {
 std::function<void(std::uint32_t,std::uint32_t,std::uint32_t)> use,receive,skill;
 std::function<void(std::uint32_t)> consume;
 std::function<bool(std::uint32_t)> available,eligible;
 std::function<std::uint32_t(std::uint32_t)> actor_kind;
 std::function<std::vector<std::uint32_t>(std::uint32_t)> group;
 std::function<std::array<float,3>(std::uint32_t)> scale;
 std::function<pal4::PropertyTaskEffectHandle(std::uint32_t)> create_effect;
 std::function<void(pal4::PropertyTaskEffectHandle&)> release_effect;
 std::function<void(pal4::PropertyTaskEffectHandle,const std::array<float,3>&)> scale_effect;
 std::function<void(std::uint32_t,std::uint32_t)> wounded;
 std::function<bool(pal4::PropertyTaskEffectHandle)> effect_busy;
};
// Executes the original terminal task, never a substitute HP write. Parent
// animation/task ownership, stock validation, and queue scheduling are external.
class CombatPropertyTerminal final:private pal4::IUsePropertyTaskRuntime {
public:
 CombatPropertyTerminal(CombatPropertyRecord,std::uint32_t source,std::uint32_t target,CombatPropertyServices);
 void Process();[[nodiscard]] bool Complete();
 // Bind an embedded child task to its original logical address before Start.
 pal4::IUsePropertyTaskRuntime& EmbeddedRuntime(std::uint32_t address);
private:
 std::uint32_t ReadWord(std::uint32_t)override;void WriteWord(std::uint32_t,std::uint32_t)override;
 void UseProperty(std::uint32_t,std::uint32_t,std::uint32_t)override;void ConsumeProperty(std::uint32_t,std::uint32_t,std::int32_t)override;
 std::uint32_t TargetProperty(std::uint32_t,std::uint32_t)override;std::uint32_t PropertyKind(std::uint32_t)override;
 std::uint32_t TargetIterator(std::uint32_t)override;bool IteratorAtEnd(std::uint32_t)override;std::uint32_t IteratorCurrent(std::uint32_t)override;void IteratorNext(std::uint32_t)override;void DestroyIterator(std::uint32_t)override;
 bool CandidateEligible(std::uint32_t)override;void ApplyToTarget(std::uint32_t,std::uint32_t,std::uint32_t)override;void NotifySource(std::uint32_t,std::uint32_t,std::uint32_t)override;
 std::array<float,3> ActorScale(std::uint32_t)override;pal4::PropertyTaskEffectHandle CreateChestEffect(std::uint32_t,std::string_view,std::string_view)override;
 void ResetTemporaryEffect(pal4::PropertyTaskEffectHandle&)override;void SetEffectScale(std::uint32_t,const std::array<float,3>&,std::uint8_t)override;void NotifyTarget(std::uint32_t,std::uint32_t)override;bool NeedsUpdate(std::uint32_t)override;
 CombatPropertyRecord record_;std::uint32_t source_,target_;CombatPropertyServices services_;std::array<std::uint32_t,20> task_{};std::vector<std::uint32_t> group_;std::size_t cursor_{};std::uint32_t base_{0x10000000u};bool cursor_open_{},processed_{};
};
}
