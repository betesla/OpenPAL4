#pragma once

#include "core/effects/effect_object.h"
#include "core/effects/effect_tasks.h"
#include "core/effects/effect_transform.h"
#include "core/effects/portable_effect_camera_object.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <ostream>
#include <string_view>

namespace pal4 {
class INativeEffectSound;
}

namespace pal4::portable {

class EffectDialog;
class EffectRangeRandom;
class EffectTextures;
class ParticleRandom;
struct EffectObjectCounts;
struct ParticleCounts;
struct RenderCamera;

// Owns one original EffectObject and the Dialog embedded in its first XML child.
// Shared PAL4 algorithms manage playback, timing, transform, and task facets.
class EffectNested final : public EffectPositionTarget,
                           public EffectRotationTarget,
                           public EffectNestedTarget {
public:
    using ConfiguredIdReader = std::function<std::int32_t(
        std::uint32_t owner, std::string_view key, std::int32_t fallback)>;
    using MessageSender = std::function<void(
        std::uint32_t owner, std::int32_t id, std::string_view text)>;

    EffectNested(const BinaryXmlNode&, EffectTextures&, ParticleRandom&,
                 ParticleCounts&, EffectObjectCounts&, bool distance_clip,
                 pal4::INativeEffectSound* audio = nullptr,
                 EffectRangeRandom* ranges = nullptr,
                 IEffectCameraObjectHostFactory* camera_hosts = nullptr,
                 IEffectCameraObjectHostFactory::DialogContext context = {},
                 EffectTaskClock task_clock = {});
    ~EffectNested() override;
    EffectNested(const EffectNested&) = delete;
    EffectNested& operator=(const EffectNested&) = delete;

    void BindMessages(ConfiguredIdReader, MessageSender);
    void BindParentBytes(std::function<std::uint8_t(std::uint32_t offset)>);
    std::uint8_t Capabilities() const noexcept override;
    std::uint32_t TaskFacet(std::uint32_t owner,
                            std::string_view task) const override;
    void PlayEffect(std::uint32_t facet, std::uint8_t loop) override;
    float RemainingEffectTime(std::uint32_t facet) override;
    void StopEffect(std::uint32_t facet) override;
    void PauseEffect(std::uint32_t facet) override;
    std::int32_t ReadConfiguredId(std::uint32_t owner, std::string_view key,
                                  std::int32_t fallback) override;
    void SendMessage(std::uint32_t facet, std::int32_t id,
                     std::string_view text) override;

    bool Reset();
    void Start(std::uint8_t loop);
    void ClearPlayback();
    void PausePlayback();
    void ResumePlayback();
    void SetTimedMode(bool enabled);
    double RemainingPlaybackTime();
    double Duration() const;
    void Advance(double elapsed);
    // A parent Dialog schedules the child's emitters together with its own.
    EffectDialog* AdvanceTasks(double elapsed);

    void SetSceneCamera(const RenderCamera&);
    void SetParentTransform(const EffectMatrix&);
    const EffectMatrix& Transform() const;
    bool RenderEnabled() const;
    const EffectDialog* Child() const;
    EffectObjectState& State();
    const EffectObjectState& State() const;

    std::array<float, 3> Scale() const;
    void SetScale(std::array<float, 3>, bool additive = false);
    std::array<float, 3> Position() const override;
    void SetPosition(std::array<float, 3>, bool relative = false) override;
    void SetFaceTarget(const std::array<float,3>&) override;
    void SetFaceRotation(const std::array<float,3>&) override;
    void ActivateFace() override;
    std::array<float, 3> Rotation() const override;
    void SetRotation(std::array<float, 3>, bool relative = false) override;
    void ApplyRevolution(const std::array<float,3>& origin, const std::array<float,6>& motion);
    void WriteReport(std::ostream&, bool include_particles = true) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace pal4::portable
