#pragma once

#include "core/effects/effect_camera_configuration.h"
#include "core/effects/effect_camera_constraints.h"
#include "core/effects/effect_camera_lifecycle.h"
#include "core/effects/effect_camera_properties.h"
#include "core/effects/effect_camera_rotation_basis.h"
#include "core/effects/effect_camera_transform_updater.h"
#include "core/effects/effect_tasks.h"

#include <bit>
#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

namespace pal4::portable {
class RenderDevice;

// A per-CameraObject adapter bundle. Runtime references deliberately remain
// separate because the native configuration and transform interfaces expose
// different UpdateFrameObjects return types.
class IEffectCameraObjectHost {
public:
    virtual ~IEffectCameraObjectHost() = default;
    virtual void BindParentBytes(std::function<std::uint8_t(std::uint32_t)> read) = 0;
    virtual void BindParentQueue(std::function<void(bool)> set_queued) = 0;
    using LiveTargetReader=std::function<std::optional<std::array<float,3>>(std::string_view)>;
    virtual void BindLiveTargetReader(LiveTargetReader read) = 0;
    virtual void BindStoredTargetReader(LiveTargetReader read) = 0;
    [[nodiscard]] virtual std::uint32_t ConfigurationDocument(
        const BinaryXmlNode& configuration) = 0;
    [[nodiscard]] virtual pal4::IEffectCameraObjectRuntime& ObjectRuntime() = 0;
    [[nodiscard]] virtual pal4::IEffectCameraConfigurationRuntime&
    ConfigurationRuntime() = 0;
    [[nodiscard]] virtual pal4::IEffectCameraLifecycleRuntime&
    LifecycleRuntime() = 0;
    [[nodiscard]] virtual pal4::IEffectCameraTransformRuntime&
    TransformRuntime() = 0;
    [[nodiscard]] virtual pal4::IEffectCameraPropertiesRuntime&
    PropertiesRuntime() = 0;
    [[nodiscard]] virtual pal4::IEffectCameraRotationBasisRuntime&
    RotationBasisRuntime() = 0;
    [[nodiscard]] virtual pal4::IEffectCameraConstraintsRuntime&
    ConstraintsRuntime() = 0;
    [[nodiscard]] virtual std::array<float, 16> SourceTransform(
        std::uint32_t source_frame) = 0;
    [[nodiscard]] virtual bool HasSourceFrameParent(
        std::uint32_t source_frame) const = 0;
    virtual void DetachSourceFrame(std::uint32_t source_frame) = 0;
    virtual void SetSourceParentTransform(
        std::uint32_t source_frame,
        const std::array<float, 16>& parent_transform) = 0;
};

class IEffectCameraObjectHostFactory {
public:
    // Slot +16 of the owning EffectSystem receives the exact float from
    // SlowMotionTask. Shared storage preserves late binding for cached Dialogs.
    using ScaleReceiver = std::function<void(std::int32_t, float)>;
    struct DialogContext {std::uint32_t effect{},group{}; std::shared_ptr<ScaleReceiver> scale_receiver;};
    virtual ~IEffectCameraObjectHostFactory() = default;
    [[nodiscard]] virtual std::unique_ptr<IEffectCameraObjectHost> Create(
        std::size_t object_index, std::string_view object_name,
        const BinaryXmlNode& configuration) = 0;
    [[nodiscard]] virtual std::unique_ptr<IEffectCameraObjectHost> CreateForDialog(
        DialogContext context,std::size_t object_index,std::string_view object_name,
        const BinaryXmlNode& configuration) {
        if(context.effect || context.group)throw std::logic_error("effect camera factory does not accept Dialog identity");
        return Create(object_index,object_name,configuration);
    }
};

class IEffectCameraObjectRenderFactory : public IEffectCameraObjectHostFactory {
public:
    virtual void ApplyPendingCameraOverrides(RenderDevice&) = 0;
    virtual bool CanRetire() const noexcept = 0;
};

class EffectCameraObjectFactoryProxy final : public IEffectCameraObjectRenderFactory {
public:
    void Bind(std::unique_ptr<IEffectCameraObjectRenderFactory> factory) { factory_=std::move(factory); }
    std::unique_ptr<IEffectCameraObjectHost> Create(std::size_t i,std::string_view name,const BinaryXmlNode& configuration) override {
        if(!factory_)throw std::logic_error("effect camera device is unavailable");
        return factory_->Create(i,name,configuration);
    }
    std::unique_ptr<IEffectCameraObjectHost> CreateForDialog(DialogContext context,std::size_t i,std::string_view name,const BinaryXmlNode& configuration) override {
        if(!factory_)throw std::logic_error("effect camera device is unavailable");
        return factory_->CreateForDialog(context,i,name,configuration);
    }
    void ApplyPendingCameraOverrides(RenderDevice& device) override {
        if(!factory_)throw std::logic_error("effect camera device is unavailable");
        factory_->ApplyPendingCameraOverrides(device);
    }
    bool CanRetire() const noexcept override { return !factory_ || factory_->CanRetire(); }
private:
    std::unique_ptr<IEffectCameraObjectRenderFactory> factory_;
};

// Portable owner for the shared 0xc0 CameraObject state. The host owns XML,
// frame resources and the containing camera context; this class owns the
// shared algorithms' state and task-facing behavior.
class EffectCameraObject final : public EffectCameraTaskTarget,
                                public EffectRevolutionTarget {
public:
    EffectCameraObject(const BinaryXmlNode& configuration,
                       IEffectCameraObjectHost& host);
    ~EffectCameraObject() override;
    EffectCameraObject(const EffectCameraObject&) = delete;
    EffectCameraObject& operator=(const EffectCameraObject&) = delete;

    [[nodiscard]] bool Reset();
    void Advance();
    void Retire();
    [[nodiscard]] bool Ready() const;
    [[nodiscard]] bool InheritCurrent() const;
    void SetMode(bool enabled);
    [[nodiscard]] std::uint32_t SourceFrame() const noexcept;
    [[nodiscard]] const pal4::EffectCameraObjectState& State() const noexcept;
    [[nodiscard]] std::array<float, 16> Transform() const;
    void SetParentTransform(const std::array<float, 16>& parent_transform);

    [[nodiscard]] std::array<float, 3> Position() const override;
    void SetPosition(std::array<float, 3> position,
                     bool relative = false) override;
    [[nodiscard]] std::array<float, 3> Rotation() const override;
    void SetRotation(std::array<float, 3> rotation,
                    bool relative = false) override;
    [[nodiscard]] std::uint32_t TaskFacet(
        std::uint32_t owner, std::string_view task) const override;
    void StartCamera() override;
    void StopCamera() override;
    void SetLockedLookAt(bool locked) override;
    [[nodiscard]] bool HasSourceFrameParent() const override;
    void DetachSourceFrame() override;

    [[nodiscard]] bool CameraInheritsCurrent(std::uint32_t facet) override;
    [[nodiscard]] bool CameraHasLockedLookAt(std::uint32_t facet) override;
    void ReadCameraTarget(std::uint32_t facet,
                          std::array<float, 3>& target) override;
    void ApplyRevolution(std::uint32_t facet,
                         const std::array<float, 3>& origin,
                         const std::array<float, 6>& motion) override;

private:
    void DestroyUnownedFrames() noexcept;

    IEffectCameraObjectHost& host_;
    pal4::EffectCameraObjectState state_{};
    bool constructed_{};
    bool loaded_{};
    bool retired_{};
};

}  // namespace pal4::portable
