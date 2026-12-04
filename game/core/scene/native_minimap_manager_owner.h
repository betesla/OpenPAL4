#pragma once

#include "core/objects/native_base_object_memory.h"
#include "core/resources/native_package_archive.h"
#include "core/scripting/native_script_player_position_runtime.h"

#include <cstddef>
#include <cstdint>
#include <array>
#include <filesystem>
#include <memory>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace pal4 {

class NativeSceneGobAssets;
namespace portable { class DrawOverlayView; }

struct NativeMinimapSaveSnapshot {
    std::uint32_t header = 0u;
    std::vector<std::vector<std::uint32_t>> elements;
};

class NativeMinimapManagerOwner final : public INativeScriptGrid {
public:
    NativeMinimapManagerOwner();
    ~NativeMinimapManagerOwner();
    NativeMinimapManagerOwner(const NativeMinimapManagerOwner&) = delete;
    NativeMinimapManagerOwner& operator=(const NativeMinimapManagerOwner&) = delete;

    [[nodiscard]] bool Initialize(const std::filesystem::path& game_root);
    [[nodiscard]] bool LoadSceneWithoutLayers(
        const std::filesystem::path& game_root,
        std::string_view folder, std::string_view scene);
    [[nodiscard]] bool LoadScene(
        const std::filesystem::path& game_root,
        std::string_view folder, std::string_view scene);
    void BindSceneObjects(const NativeSceneGobAssets& objects) noexcept {
        scene_objects_ = &objects;
    }
    [[nodiscard]] bool AddLeadingRole();
    [[nodiscard]] bool ActivateLeadingRole();
    void RefreshObjectSprites(const NativeSceneGobAssets& objects);
    void UpdateSkillDiscovery(const NativeSceneGobAssets& objects,bool treasure,bool enabled);
    void SetupTexture(const std::array<std::uint32_t, 4>& region);
    void ResizeTexturePreservingCenter(const std::array<std::uint32_t, 4>& region);
    void SetLevel(std::uint32_t level);
    void Draw(std::uint32_t camera_slot);
    // Dedicated immediate batch preserves the map-before-HUD drawing order.
    void BindCaptionOverlay(std::shared_ptr<portable::DrawOverlayView> captions);
    // Original40E1D0/40F890 query in map-region pixels. The returned identity
    // belongs to this collection and expires when scene icons are reloaded.
    [[nodiscard]] std::uint32_t FindIconAtOffset(std::int32_t x,std::int32_t y,std::uint32_t group);
    [[nodiscard]] std::string_view IconName(std::uint32_t icon) const;
    void UpdateGrid(std::uint32_t position,
                    std::uint32_t context) override;
    void Destroy();

    [[nodiscard]] std::uint32_t Address() const noexcept { return manager_; }
    [[nodiscard]] std::uint32_t ActiveIcon() const;
    [[nodiscard]] NativeMinimapSaveSnapshot CaptureSaveSnapshot();
    void RestoreSaveSnapshot(const NativeMinimapSaveSnapshot& snapshot);
    [[nodiscard]] std::uint32_t GridUpdates() const noexcept {
        return grid_updates_;
    }
    [[nodiscard]] std::size_t OutstandingAllocations() const noexcept {
        return memory_.OutstandingAllocations();
    }

private:
    class CollectionRuntime;
    class HitRuntime;
    class SkillRuntime;
    class RemoveRuntime;
    class IconRuntime;
    class AddRuntime;
    class ActiveRuntime;
    class ManagerRuntime;
    class ClearRuntime;
    class ScriptRuntime;
    class LayerFileRuntime;
    class TextureRuntime;
    class SnapshotRuntime;
    class RestoreRuntime;

    NativeBaseObjectMemory memory_;
    NativePackageArchive archive_;
    std::unique_ptr<CollectionRuntime> collection_runtime_;
    std::unique_ptr<IconRuntime> icon_runtime_;
    std::unique_ptr<AddRuntime> add_runtime_;
    std::unique_ptr<ActiveRuntime> active_runtime_;
    std::unique_ptr<ManagerRuntime> manager_runtime_;
    std::unique_ptr<ClearRuntime> clear_runtime_;
    std::unique_ptr<ScriptRuntime> script_runtime_;
    std::unique_ptr<TextureRuntime> texture_runtime_;
    std::filesystem::path game_root_;
    const NativeSceneGobAssets* scene_objects_ = nullptr;
    std::uint32_t manager_ = 0u;
    std::uint32_t grid_updates_ = 0u;
    std::shared_ptr<portable::DrawOverlayView> captions_;
    std::map<std::string, std::uint32_t, std::less<>> service_markers_;
};

}  // namespace pal4
