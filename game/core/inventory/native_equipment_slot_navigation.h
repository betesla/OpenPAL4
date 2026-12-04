#pragma once
#include "core/inventory/equipment_window.h"
#include <functional>
#include <memory>
namespace pal4 {
class NativeEquipmentViewBinding;
class NativeEventHandlerArray;
// Original secondary member+118: selection, arrows/Tab/Esc/Enter and slot hover.
// Borrows live layout/activity; modern activation dispatches semantic callbacks,
// while the default compatibility consumer retains the DLL input path.
class NativeEquipmentSlotNavigation final {
public:
    NativeEquipmentSlotNavigation(EquipmentWindowState&,NativeEventHandlerArray&,
        std::function<void(bool)> panels_visible,std::function<void(std::uint32_t)> activate={},std::shared_ptr<NativeEquipmentViewBinding> view={});
    ~NativeEquipmentSlotNavigation();
    NativeEquipmentSlotNavigation(const NativeEquipmentSlotNavigation&)=delete;
    NativeEquipmentSlotNavigation& operator=(const NativeEquipmentSlotNavigation&)=delete;
    bool HandleKey(std::uint32_t event);
    bool HandleMouseMove(std::uint32_t event);
    bool SelectFirstEnabled();
    bool ClearHighlight();
private:
    class Runtime;
    std::unique_ptr<Runtime> runtime_;
};
}
