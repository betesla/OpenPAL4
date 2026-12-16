#include "core/effects/portable_effect_camera_object.h"

#include "core/scene/camera_task_slot_resolver.h"
#include "core/effects/effect_camera_position.h"

#include <bit>
#include <stdexcept>

namespace pal4::portable {
namespace {

void Require(bool value, const char* message) {
    if (!value) throw std::logic_error(message);
}

std::array<std::uint32_t, 3> Words(const std::array<float, 3>& values) {
    return {std::bit_cast<std::uint32_t>(values[0]),
            std::bit_cast<std::uint32_t>(values[1]),
            std::bit_cast<std::uint32_t>(values[2])};
}

std::array<float, 3> Floats(const std::array<std::uint32_t, 3>& values) {
    return {std::bit_cast<float>(values[0]), std::bit_cast<float>(values[1]),
            std::bit_cast<float>(values[2])};
}

std::uint8_t ReadByte(const pal4::EffectCameraObjectState& state,
                      const std::uint32_t offset) {
    return static_cast<std::uint8_t>(
        state.words[offset / 4u] >> (8u * (offset % 4u)));
}

}  // namespace

EffectCameraObject::EffectCameraObject(
    const BinaryXmlNode& configuration, IEffectCameraObjectHost& host)
    : host_(host) {
    pal4::EffectCameraObject::Construct(state_, 0u, host_.ObjectRuntime());
    constructed_ = true;
    try {
        const auto document = host_.ConfigurationDocument(configuration);
        Require(document != 0u, "effect camera XML document is not bound");
        loaded_ = pal4::EffectCameraConfiguration::Load(
            state_, document, host_.ConfigurationRuntime());
        Require(loaded_, "effect camera configuration load failed");
        Require(state_.words[31u] != 0u,
                "effect camera configuration has no source frame");
    } catch (...) {
        DestroyUnownedFrames();
        constructed_ = false;
        pal4::EffectCameraObject::Destroy(state_, host_.ObjectRuntime());
        throw;
    }
}

EffectCameraObject::~EffectCameraObject() {
    if (!constructed_) return;
    try {
        Retire();
    } catch (...) {
        if (constructed_) {
            DestroyUnownedFrames();
            constructed_ = false;
            try {
                pal4::EffectCameraObject::Destroy(state_, host_.ObjectRuntime());
            } catch (...) {
            }
        }
    }
}

bool EffectCameraObject::Reset() {
    Require(constructed_ && loaded_ && !retired_,
            "effect camera object is not active");
    return pal4::EffectCameraConfiguration::Reload(
        state_, host_.ConfigurationRuntime());
}

void EffectCameraObject::Advance() {
    Require(constructed_ && loaded_ && !retired_,
            "effect camera object is not active");
    static_cast<void>(pal4::EffectCameraLifecycle::Update(
        state_, host_.LifecycleRuntime()));
}

void EffectCameraObject::Retire() {
    if (retired_ || !constructed_) return;
    static_cast<void>(pal4::EffectCameraLifecycle::Stop(
        state_, host_.LifecycleRuntime()));
    retired_ = true;
    for (const auto index : {31u, 32u}) {
        const auto frame = state_.words[index];
        if (frame == 0u) continue;
        host_.LifecycleRuntime().DestroyFrame(frame);
        state_.words[index] = 0u;
    }
    constructed_ = false;
    pal4::EffectCameraObject::Destroy(state_, host_.ObjectRuntime());
}

bool EffectCameraObject::Ready() const { return ReadByte(state_, 80u) != 0u; }

bool EffectCameraObject::InheritCurrent() const {
    return pal4::EffectCameraObject::InheritCurrentFlag(state_) != 0u;
}

void EffectCameraObject::SetMode(const bool enabled) {
    Require(constructed_ && loaded_ && !retired_,
            "effect camera object is not active");
    static_cast<void>(pal4::EffectCameraObject::SetStartTaskFlag(
        state_, static_cast<std::uint8_t>(enabled), host_.ObjectRuntime()));
}

std::uint32_t EffectCameraObject::SourceFrame() const noexcept {
    return state_.words[31u];
}

const pal4::EffectCameraObjectState& EffectCameraObject::State() const noexcept {
    return state_;
}

std::array<float, 16> EffectCameraObject::Transform() const {
    Require(constructed_ && state_.words[31u] != 0u,
            "effect camera source frame is missing");
    return host_.SourceTransform(state_.words[31u]);
}

void EffectCameraObject::SetParentTransform(
    const std::array<float, 16>& parent_transform) {
    Require(constructed_ && !retired_ && state_.words[31u] != 0u,
            "effect camera source frame is missing");
    host_.SetSourceParentTransform(state_.words[31u], parent_transform);
}

std::array<float, 3> EffectCameraObject::Position() const {
    std::array<std::uint32_t, 3> values{};
    static_cast<void>(pal4::EffectCameraProperties::GetPosition(
        state_, values, 0u));
    return Floats(values);
}

void EffectCameraObject::SetPosition(const std::array<float, 3> position,
                                     const bool relative) {
    static_cast<void>(pal4::EffectCameraProperties::SetPosition(
        state_, Words(position), static_cast<std::uint8_t>(relative)));
}

std::array<float, 3> EffectCameraObject::Rotation() const {
    std::array<std::uint32_t, 3> values{};
    static_cast<void>(pal4::EffectCameraProperties::GetRotation(
        state_, values, 0u));
    return Floats(values);
}

void EffectCameraObject::SetRotation(const std::array<float, 3> rotation,
                                     const bool relative) {
    static_cast<void>(pal4::EffectCameraProperties::SetRotation(
        state_, Words(rotation), static_cast<std::uint8_t>(relative),
        host_.PropertiesRuntime()));
}

std::uint32_t EffectCameraObject::TaskFacet(
    const std::uint32_t owner, const std::string_view task) const {
    std::uint32_t facet{};
    if (!pal4::CameraTaskSlotResolver::Resolve(owner, task, facet)) return 0u;
    return facet;
}

void EffectCameraObject::StartCamera() {
    Require(constructed_ && loaded_ && !retired_,
            "effect camera object is not active");
    static_cast<void>(pal4::EffectCameraLifecycle::Start(
        state_, host_.LifecycleRuntime()));
}

void EffectCameraObject::StopCamera() {
    Require(constructed_ && loaded_ && !retired_,
            "effect camera object is not active");
    pal4::EffectCameraLifecycle::Pause(state_, host_.LifecycleRuntime());
}

void EffectCameraObject::SetLockedLookAt(const bool locked) {
    static_cast<void>(pal4::EffectCameraObject::SetLockLookAtFlag(
        state_, static_cast<std::uint8_t>(locked)));
}

bool EffectCameraObject::HasSourceFrameParent() const {
    const auto frame = SourceFrame();
    return frame != 0u && host_.HasSourceFrameParent(frame);
}

void EffectCameraObject::DetachSourceFrame() {
    const auto frame = SourceFrame();
    Require(frame != 0u, "effect camera source frame is missing");
    host_.DetachSourceFrame(frame);
}

namespace {
void RequireRevolutionFacet(const std::uint32_t facet,
                            const std::uint32_t slot) {
    Require(facet != 0u && facet >= slot && (facet & 0xffu) == slot,
            "foreign effect camera revolution facet");
}
}

bool EffectCameraObject::CameraInheritsCurrent(const std::uint32_t facet) {
    RequireRevolutionFacet(facet, 24u);
    Require(constructed_ && loaded_ && !retired_,
            "effect camera is not available to RevoluteTask");
    return InheritCurrent();
}

bool EffectCameraObject::CameraHasLockedLookAt(const std::uint32_t facet) {
    RequireRevolutionFacet(facet, 24u);
    Require(constructed_ && loaded_ && !retired_,
            "effect camera is not available to RevoluteTask");
    return pal4::EffectCameraObject::LockLookAtFlag(state_) != 0u;
}

void EffectCameraObject::ReadCameraTarget(
    const std::uint32_t facet, std::array<float, 3>& target) {
    RequireRevolutionFacet(facet, 24u);
    Require(constructed_ && loaded_ && !retired_,
            "effect camera is not available to RevoluteTask");
    std::array<std::uint32_t, 3> words{};
    for (std::size_t index = 0; index < target.size(); ++index)
        words[index] = std::bit_cast<std::uint32_t>(target[index]);
    // RevoluteTask ignores this virtual's AL result. The original GetLookAtWorld
    // writes outputs only when the CameraObject is active and ready.
    static_cast<void>(pal4::EffectCameraPosition::GetLookAtWorld(
        state_, words, 0u, host_.TransformRuntime()));
    for (std::size_t index = 0; index < target.size(); ++index)
        target[index] = std::bit_cast<float>(words[index]);
}

void EffectCameraObject::ApplyRevolution(
    const std::uint32_t facet, const std::array<float, 3>& origin,
    const std::array<float, 6>& motion) {
    RequireRevolutionFacet(facet, 28u);
    Require(constructed_ && loaded_ && !retired_,
            "effect camera is not available to RevoluteTask");
    // RevoluteTask passes angular deltas first, then approach distances.
    // The camera facet uses that same order (608410), like strips and clumps.
    const std::array<float, 3> rotation{motion[0], motion[1], motion[2]};
    const std::array<float, 3> step{motion[3], motion[4], motion[5]};
    static_cast<void>(pal4::EffectCameraConstraints::Apply(
        state_, origin, rotation, step, host_.ConstraintsRuntime()));
}

void EffectCameraObject::DestroyUnownedFrames() noexcept {
    for (const auto index : {31u, 32u}) {
        const auto frame = state_.words[index];
        if (frame == 0u) continue;
        try {
            host_.LifecycleRuntime().DestroyFrame(frame);
            state_.words[index] = 0u;
        } catch (...) {
        }
    }
}

}  // namespace pal4::portable
