#pragma once
#include "core/tasks/get_item_task.h"
#include <functional>
#include <memory>
#include <cstddef>
namespace pal4 {class ScriptObjectTaskRuntime;}
namespace pal4::portable {
class ObjectMemory;class TaskStateViews;class Inventory;class EquipmentInventory;
struct MachineRewardServices {
    std::function<bool(std::uint32_t)> has_item,has_equipment;
    std::function<std::string_view(std::uint32_t)> item_name,equipment_name,game_string;
    std::function<void(std::string_view)> play_sound;
    std::function<std::uint32_t()> create_hint;
    std::function<void(std::uint32_t,std::string_view,float,float,float,bool,bool)> show_hint;
    std::function<bool(std::uint32_t)> hint_visible;
    std::function<void(std::uint32_t)> retire_task;
};
// Actual inventory owners are borrowed. Presentation remains with the existing
// UI/audio composition. Task image construction/lifecycle belongs to Machine.
class MachineRewardRuntime final:public IGetItemTaskRuntime {
public:
    MachineRewardRuntime(ObjectMemory&,TaskStateViews&,ScriptObjectTaskRuntime&,
        Inventory&,EquipmentInventory&,MachineRewardServices);
    ~MachineRewardRuntime();
    MachineRewardRuntime(const MachineRewardRuntime&)=delete;
    MachineRewardRuntime& operator=(const MachineRewardRuntime&)=delete;
    void BaseConstruct(std::uint32_t)override;
    std::uint32_t BaseDestruct(std::uint32_t)override;
    void FreeMemory(std::uint32_t)override;
    std::uint32_t ReadWord(std::uint32_t)override;
    std::uint8_t ReadByte(std::uint32_t)override;
    void WriteWord(std::uint32_t,std::uint32_t)override;
    void WriteByte(std::uint32_t,std::uint8_t)override;
    std::uint32_t BeginText()override;
    void ReleaseText(std::uint32_t)override;
    bool HasItem(std::uint32_t)override;
    bool HasEquipment(std::uint32_t)override;
    std::string_view ItemName(std::uint32_t)override;
    std::string_view EquipmentName(std::uint32_t)override;
    void GrantItem(std::uint32_t,std::uint32_t)override;
    void GrantEquipment(std::uint32_t)override;
    void AddMoney(std::uint32_t)override;
    std::string_view GameString(std::uint32_t)override;
    void FormatText(std::uint32_t,std::string_view,std::string_view,std::uint32_t)override;
    void AppendText(std::uint32_t,std::uint32_t)override;
    void PlaySound(std::string_view)override;
    std::uint32_t CreateHintWindow()override;
    void ShowHint(std::uint32_t,std::uint32_t,float,float,float,bool,bool)override;
    bool HintVisible(std::uint32_t)override;
    std::size_t LiveTextBuffers()const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
