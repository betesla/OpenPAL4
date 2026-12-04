#pragma once
#include "core/scene/machine_reward_runtime.h"
#include "core/scene/machine_frame.h"
#include "core/scene/machine_task_owner.h"
#include <iosfwd>

namespace pal4 { struct BinaryXmlNode; class IGobMachineInventoryRuntime; }
namespace pal4::portable {
class ActorPlayback;
class Inventory;
class EquipmentInventory;
class ObjectMemory;

// Canonical CPU Machine image and containers. The scene owns its actual
// playback/resource; graphics retirement never replaces this object.
class SceneMachine final {
public:
    SceneMachine(ObjectMemory& scene_memory, std::string_view name);
    ~SceneMachine();
    SceneMachine(const SceneMachine&) = delete;
    SceneMachine& operator=(const SceneMachine&) = delete;
    // Stable logical identity in the shared scene ObjectMemory domain.
    std::uint32_t LogicalAddress() const noexcept;
    std::uint32_t Read(std::uint32_t offset) const;
    void Write(std::uint32_t offset, std::uint32_t value);
    void BindPlayback(ActorPlayback&, std::uint32_t clump);
    void FinalizeAnimation();
    void ApplyConfiguration(const pal4::BinaryXmlNode& root,
                            std::string_view section="PAL4_GameObject-machine");
    // Original GobMachine snapshot application into the canonical Machine image/playback.
    void RestoreSavedState(const pal4::BinaryXmlNode& root,const std::function<void(std::uint32_t)>& base_visible);
    void CaptureSavedFields(pal4::BinaryXmlNode&) const;
    void BindTasks(const pal4::BinaryXmlNode& machine, Inventory&, EquipmentInventory&,
                   pal4::IGobMachineInventoryRuntime&, MachineRewardServices,
                   MachineTriggerServices, MachineFrameServices);
    bool TasksBound() const;
    bool Failed() const;
    // Check before a scene callback removes world/collision membership.
    void RequireMutationBoundary() const;
    std::uint32_t Trigger();
    void Advance(float seconds);
    void SetVisible(std::uint32_t value, const std::function<void(std::uint32_t)>& base_visible);
    void WriteReport(std::ostream&) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace pal4::portable
