#pragma once
#include "core/combat/combat_property_terminal.h"
#include <cstdint>
#include <memory>
namespace pal4 {class IThrowPropertyTaskRuntime;}
namespace pal4::portable {
class ObjectMemory;class ChapterCombatStatsActors;struct CombatStuntActionDependencies;
// Owns the live animation/event binding of one borrowed original child image.
// The parent owns image, original Property record and actor leases.
class CombatPropertyLiveChild final {
public:
 enum class Kind {direct,cast,throwing};
 CombatPropertyLiveChild(CombatStuntActionDependencies&,ChapterCombatStatsActors&,ObjectMemory&,std::uint32_t child,
     std::uint32_t record,CombatPropertyRecord,std::uint32_t source,std::uint32_t target,Kind,
     pal4::IThrowPropertyTaskRuntime* projectile=nullptr);
 ~CombatPropertyLiveChild();
 CombatPropertyLiveChild(const CombatPropertyLiveChild&)=delete;
 CombatPropertyLiveChild& operator=(const CombatPropertyLiveChild&)=delete;
 void Start();void Update(float);[[nodiscard]] bool Complete();void Stop(std::uint32_t context);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
