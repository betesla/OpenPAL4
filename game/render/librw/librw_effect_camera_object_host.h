#pragma once

#include "core/effects/portable_effect_camera_object.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <functional>

namespace rw {struct Camera;}

namespace pal4::portable {
class RenderDevice;
}

namespace pal4::graphics {
class LibrwDevice;

// Named Dialog targets stay owned by the application/UI composition. Camera
// effects request live position and stored look-at separately, matching the
// shared EffectCameraPosition contract.
class IEffectCameraObjectTargetResolver {
public:
    virtual ~IEffectCameraObjectTargetResolver() = default;
    [[nodiscard]] virtual std::optional<std::array<float, 3>> LivePosition(
        std::uint32_t dialog_token, std::string_view target_name) = 0;
    [[nodiscard]] virtual std::optional<std::array<float, 3>> StoredLookAt(
        std::uint32_t dialog_token, std::string_view target_name) = 0;
};

struct LibrwEffectCameraObjectBindings {
    LibrwDevice& device;
    std::uint32_t dialog_token;
    std::uint32_t effect_system_token;
    std::uint32_t& camera_object_count;
    IEffectCameraObjectTargetResolver* targets{};
};

// Backend-neutral access to the actual librw camera and render device. The
// callbacks and device are borrowed and must outlive the factory and its hosts.
struct LibrwEffectCameraObjectCoreBindings {
    portable::RenderDevice& device;
    std::function<rw::Camera*()> camera;
    std::function<bool()> context_current;
    std::uint32_t dialog_token;
    std::uint32_t effect_system_token;
    std::uint32_t& camera_object_count;
    IEffectCameraObjectTargetResolver* targets{};
    // Backends with a separate camera state mirror synchronize it after the
    // actual rw::Frame receives all queued transforms.
    std::function<void()> camera_changed;
};

// Creates actual librw CameraObject hosts for one effect Dialog. Parent bytes
// and queue membership are bound later by EffectSequence through the portable
// IEffectCameraObjectHost methods. Tokens returned into shared object state are
// logical IDs; native rw::Frame pointers remain private to this adapter.
class LibrwEffectCameraObjectHostFactory final
    : public portable::IEffectCameraObjectRenderFactory {
public:
    explicit LibrwEffectCameraObjectHostFactory(
        LibrwEffectCameraObjectBindings bindings);
    explicit LibrwEffectCameraObjectHostFactory(
        LibrwEffectCameraObjectCoreBindings bindings);
    ~LibrwEffectCameraObjectHostFactory() override;
    LibrwEffectCameraObjectHostFactory(
        const LibrwEffectCameraObjectHostFactory&) = delete;
    LibrwEffectCameraObjectHostFactory& operator=(
        const LibrwEffectCameraObjectHostFactory&) = delete;

    [[nodiscard]] std::unique_ptr<portable::IEffectCameraObjectHost> Create(
        std::size_t object_index, std::string_view object_name,
        const BinaryXmlNode& configuration) override;
    [[nodiscard]] std::unique_ptr<portable::IEffectCameraObjectHost> CreateForDialog(
        DialogContext context,std::size_t object_index,std::string_view object_name,
        const BinaryXmlNode& configuration) override;

    // Call after the platform has set its base CombatCamera pose and before
    // BeginFrame. Deferred Object updates then override the live rw::Camera
    // frame in the same order as the effect ObjectList.
    void ApplyPendingCameraOverrides(portable::RenderDevice& device) override;
    bool CanRetire() const noexcept override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace pal4::graphics
