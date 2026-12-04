#pragma once
#include <cstdint>
#include <memory>

namespace pal4 {class NativeScriptEventRouter;}
namespace pal4::portable {
class CombatActorRegistry;class ObjectMemory;
struct CombatJointEventPair {std::uint32_t actor{},target{};};
// Records and actor leases exist only during synchronous router dispatch.
class CombatJointEventOwner final {
public:
    CombatJointEventOwner(ObjectMemory&,CombatActorRegistry&,NativeScriptEventRouter&);
    ~CombatJointEventOwner();
    CombatJointEventOwner(const CombatJointEventOwner&)=delete;
    CombatJointEventOwner& operator=(const CombatJointEventOwner&)=delete;
    std::uint32_t EmitJointRespond(std::uint32_t actor,std::uint32_t target);
    std::uint32_t EmitSelectJoin(std::uint32_t actor,std::uint32_t target);
    std::uint32_t EmitUiSelect(std::uint32_t actor,bool selected);
    std::uint32_t EmitUiControl(std::uint32_t actor);
    std::uint32_t EmitCanTakeAction(std::uint32_t player);
    std::uint32_t EmitMonsterCanTakeAction(std::uint32_t monster);
    std::uint32_t EmitActionProgress(std::uint32_t actor);
    [[nodiscard]] bool Owns(std::uint32_t token) const noexcept;
    [[nodiscard]] CombatJointEventPair Decode(std::uint32_t token) const;
    [[nodiscard]] bool OwnsActor(std::uint32_t token) const noexcept;
    [[nodiscard]] std::uint32_t DecodeActor(std::uint32_t token) const;
    [[nodiscard]] bool Uses(const ObjectMemory&,const CombatActorRegistry&,const NativeScriptEventRouter&) const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
