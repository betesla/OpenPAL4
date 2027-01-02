#pragma once
#include <memory>
namespace pal4::portable {struct ChapterHost;class RenderBackend;}
namespace pal4::sdl_game {struct RmlEquipmentPreviewState;}
namespace pal4::vulkan {
// Original BJ System UI world, owned by the active chapter presentation.
// Prepare the camera before the frame, then draw inside it.
class VulkanSystemBackground final {
public:
    VulkanSystemBackground(portable::ChapterHost&,portable::RenderBackend&);
    ~VulkanSystemBackground();
    VulkanSystemBackground(const VulkanSystemBackground&)=delete;
    VulkanSystemBackground& operator=(const VulkanSystemBackground&)=delete;
    void PrepareFrame();
    enum class PreviewAnchor { Center, ShopSheet };
    void PrepareEquipmentPreview(const sdl_game::RmlEquipmentPreviewState&,float elapsed,
                                 PreviewAnchor anchor=PreviewAnchor::Center);
    void CloseEquipmentPreview();
    void Draw(float elapsed);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
