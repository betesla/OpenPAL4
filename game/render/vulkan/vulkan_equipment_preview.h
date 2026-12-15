#pragma once
#include "core/effects/render_device.h"
#include "ui/rmlui/rmlui_equipment_page.h"
#include <array>
#include <memory>
#include <optional>

namespace pal4::portable { struct ChapterHost; class RenderBackend; }
namespace pal4::vulkan {
// Resources are synchronized only between frames. The caller owns the original
// UI camera and supplies its actual projection to PrepareFrame; this object never
// changes the camera or presents a frame.
class VulkanEquipmentPreview final {
public:
    VulkanEquipmentPreview(portable::ChapterHost&,portable::RenderBackend&);
    ~VulkanEquipmentPreview();
    VulkanEquipmentPreview(const VulkanEquipmentPreview&)=delete;
    VulkanEquipmentPreview& operator=(const VulkanEquipmentPreview&)=delete;
    void SetSelection(std::optional<sdl_game::EquipmentPreviewSelection>);
    void SetVisible(bool);
    void PrepareFrame(float elapsed,const portable::RenderCamera&,
                      const std::array<float,16>& view_projection);
    void Draw();
    void Close();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
