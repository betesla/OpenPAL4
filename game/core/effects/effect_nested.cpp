#include "core/effects/effect_nested.h"
#include "core/effects/effect_queue_order.h"

#include "core/effects/effect_dialog.h"
#include "core/effects/effect_document.h"
#include "core/effects/effect_range_random.h"
#include "core/effects/effect_texture.h"
#include "core/scene/world.h"
#include "core/effects/dialog_object.h"
#include "core/effects/effect_object_configuration.h"
#include "core/effects/effect_object_aim_facet.h"
#include "core/compat/rw_math_compat.h"
#include "core/math/frame_rotation.h"
#include "core/math/game_vector_math.h"
#include "core/effects/effect_object_control.h"
#include "core/effects/effect_object_queue.h"
#include "core/effects/effect_object_playback_facet.h"
#include "core/effects/effect_object_task_slot_resolver.h"
#include "core/effects/effect_object_transform_facets.h"
#include "core/effects/effect_object_update.h"
#include "core/effects/effect_object_render.h"
#include "core/effects/effect_object_revolute_frame.h"
#include "core/effects/effect_handle.h"
#include "core/effects/effect_system_callbacks.h"
#include "core/effects/particle_random.h"
#include "core/effects/strip_properties.h"

#include <rw.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <optional>
#include <stdexcept>
#include <string>

namespace pal4::portable {
namespace {

constexpr std::uint32_t kSystemToken = 0x1000u;
constexpr std::uint32_t kParentToken = 1u;
constexpr std::uint32_t kDialogToken = 0x2000u;
constexpr std::uint32_t kDocumentToken = 0x3000u;
constexpr std::uint32_t kOwnerFrameToken = 0x4000u;
constexpr std::uint32_t kChildXmlToken = 0x5000u;
constexpr float kRenderRadius = 1200.0f;

void Require(const bool value, const char* message) {
    if (!value)
        throw std::logic_error(message);
}

const GameMathTables& AimMath() {
    static const auto tables=[]{
        GameMathTables value;
        value.InitializeConstants();
        (void)value.CalculateSquareRootTable();
        return value;
    }();
    return tables;
}

rw::V3d Vector(const Point3& point){return {point[0],point[1],point[2]};}

class AimFrameRotation final : public IFrameRotationRuntime {
public:
    explicit AimFrameRotation(rw::Matrix& matrix):matrix_(matrix){}
    void Read(FrameRotationState& frame){std::memcpy(frame.words.data()+4,&matrix_,60u);}
    void Store(const FrameRotationState& frame){std::memcpy(&matrix_,frame.words.data()+4,60u);matrix_.update();}
    void ClampAxis(float* axis) override{
        GameVector3 value{axis[0],axis[1],axis[2]};
        GameVectorMath::NormalizeAndClamp(value,AimMath());
        std::copy(value.begin(),value.end(),axis);
    }
    void Translate(FrameRotationState& frame,const Point3& value,std::uint32_t mode) override {
        Store(frame);
        const auto offset=Vector(value);
        matrix_.translate(&offset,static_cast<rw::CombineOp>(mode));
        Read(frame);
    }
    void Rotate(FrameRotationState& frame,float* axis,float degrees,std::uint32_t mode) override {
        Store(frame);
        const rw::V3d value{axis[0],axis[1],axis[2]};
        matrix_.rotate(&value,degrees,static_cast<rw::CombineOp>(mode));
        Read(frame);
    }
    void UpdateObjects(FrameRotationState& frame) override{Store(frame);Read(frame);}
    int CalculateAngles(const float* axis,Point3& output) override{
        std::array<float,11> basis{};
        std::copy_n(axis,basis.size(),basis.begin());
        GameVectorMath::CalculateAngles(basis,output,AimMath());
        return 1;
    }

private:
    rw::Matrix& matrix_;
};

std::uint8_t StateByte(const EffectObjectState& state,
                       const std::uint32_t offset) {
    return static_cast<std::uint8_t>(
        state.words[offset / 4u] >> ((offset % 4u) * 8u));
}

EffectPlan ReadEmbeddedPlan(const BinaryXmlNode& node,
                            const bool distance_clip) {
    Require(!node.children.empty(), "nested EffectObject has no Dialog child");
    const auto bytes = BinaryXmlConfig::Serialize(node.children[0]);
    Require(bytes.has_value(), "cannot serialize nested Dialog XML");

    EffectDocument document;
    document.name = "nested";
    document.member = "embedded EffectObject Dialog";
    Require(document.xml.Parse(*bytes), "nested Dialog XML is invalid");
    auto plan = ReadEffectPlan(document);
    plan.distance_clip = distance_clip;
    return plan;
}

}  // namespace

struct EffectNested::Impl final : IEffectObjectRuntime,
                                  IEffectObjectConfigurationRuntime,
                                  IEffectObjectControlRuntime,
                                  IEffectObjectPlaybackRuntime,
                                  IEffectObjectPlaybackFacetRuntime,
                                  IEffectObjectFrameRuntime,
                                  IEffectObjectMetricRuntime {
    EffectTextures& textures;
    ParticleRandom& random;
    ParticleCounts& particle_counts;
    EffectObjectCounts& object_counts;
    pal4::INativeEffectSound* audio{};
    EffectRangeRandom* ranges{};
    IEffectCameraObjectHostFactory* camera_hosts{};
    IEffectCameraObjectHostFactory::DialogContext camera_context{};
    EffectTaskClock task_clock;
    BinaryXmlNode document;
    const bool distance_clip;
    EffectObjectState state{};
    std::unique_ptr<EffectDialog> child;
    std::uint32_t owner_frame{};
    bool instance_created{};
    bool queuedAfterTurn{};
    bool instance_cleaned{};
    bool frame_alive{};
    bool owner_parent_attached{};
    bool child_frame_attached{};
    bool destroyed{};
    EffectMatrix parent = IdentityEffectMatrix();
    EffectMatrix local = IdentityEffectMatrix();
    EffectMatrix world = IdentityEffectMatrix();
    Point3 frame_position{};
    Point3 frame_rotation{};
    Point3 frame_scale{1.0f, 1.0f, 1.0f};
    std::optional<RenderCamera> scene_camera;
    std::function<std::uint8_t(std::uint32_t)> parent_bytes;
    ConfiguredIdReader id_reader;
    MessageSender message_sender;

    struct Update final : IEffectObjectUpdateRuntime {
        Impl& owner;
        explicit Update(Impl& value) : owner(value) {}
        std::uint32_t ReadWord(std::uint32_t address) override {
            return owner.ReadWord(address);
        }
        std::uint8_t ReadByte(std::uint32_t address) override {
            return owner.ReadByte(address);
        }
        void WriteWord(std::uint32_t address,
                       std::uint32_t value) override {
            owner.WriteWord(address, value);
        }
        void WriteByte(std::uint32_t address,
                       std::uint8_t value) override {
            owner.WriteByte(address, value);
        }
        std::uint32_t Advance(std::uint32_t instance,
                              float elapsed) override {
            return owner.AdvanceDialog(instance, elapsed);
        }
        std::uint32_t Prepare(std::uint32_t instance) override {
            return owner.PrepareDialog(instance);
        }
        std::uint32_t Activate(std::uint32_t instance) override {
            return owner.ActivateDialog(instance);
        }
        void AddFrameChild(std::uint32_t parent,
                           std::uint32_t child) override {
            owner.AttachChildFrame(parent, child);
        }
        void RemoveFrameChild(std::uint32_t frame) override {
            owner.RemoveFrameChild(frame);
        }
        std::uint32_t DestroyFrame(std::uint32_t frame) override {
            owner.DestroyFrame(frame);
            return 1u;
        }
        void CleanupInstance(std::uint32_t instance,
                             std::uint32_t context) override {
            owner.CleanupInstance(instance, context);
        }
        void DestroyInstance(std::uint32_t instance,
                             std::uint32_t context) override {
            owner.DestroyInstance(instance, context);
        }
    };

    struct Transform final : IEffectObjectTransformFacetRuntime {
        Impl& owner;
        explicit Transform(Impl& value) : owner(value) {}
        std::uint32_t UpdateFrame(EffectObjectState& value) override {
            Require(&value == &owner.state,
                    "foreign nested EffectObject transform state");
            owner.UpdateFrameProperties(value);
            return 1u;
        }
    };

    Impl(const BinaryXmlNode& source, EffectTextures& effect_textures,
         ParticleRandom& particle_random, ParticleCounts& particles,
         EffectObjectCounts& objects, const bool clip,
         pal4::INativeEffectSound* sound, EffectRangeRandom* range_random,
         IEffectCameraObjectHostFactory* cameras,
         IEffectCameraObjectHostFactory::DialogContext context,EffectTaskClock clock)
        : textures(effect_textures), random(particle_random),
          particle_counts(particles), object_counts(objects), audio(sound),
          ranges(range_random), camera_hosts(cameras), camera_context(context), task_clock(std::move(clock)), document(source), distance_clip(clip) {
        Require(!camera_hosts || camera_context.group!=0u,
                "nested CameraObject factory requires the real Dialog group");
        EffectObject::Construct(state, *this);
        state.words[3u] = kParentToken;
        state.words[4u] = kParentToken;
        try {
            if (EffectObjectConfiguration::Load(
                    state, kDocumentToken, kParentToken, *this) == 0u)
                throw std::runtime_error("nested EffectObject configuration failed");
        } catch (...) {
            try {
                ClearPartial();
            } catch (...) {
                EffectObject::Destroy(state, *this);
                destroyed = true;
                throw;
            }
            EffectObject::Destroy(state, *this);
            destroyed = true;
            throw;
        }
    }

    ~Impl() override {
        if (destroyed)
            return;
        Release();
        EffectObject::Destroy(state, *this);
    }

    void ClearPartial() {
        if (instance_created) {
            CleanupInstance(kDialogToken, kParentToken);
            DestroyInstance(kDialogToken, kParentToken);
        }
        if (frame_alive)
            DestroyFrame(owner_frame);
        state.words[1u] = 0u;
    }

    void Release() {
        if (StateByte(state, 4u) != 0u)
            (void)EffectObjectControl::Stop(state, 0u, *this);
        ClearPartial();
    }

    void CheckDialogAddress(const std::uint32_t address,
                            const std::uint32_t offset) const {
        Require(address == kDialogToken + offset && child != nullptr,
                "invalid nested Dialog field address");
    }

    void CheckFrame(const std::uint32_t frame) const {
        Require(frame == owner_frame && frame_alive,
                "invalid nested EffectObject frame");
    }

    void RebuildFrame() {
        (void)EffectObjectFrame::Rebuild(state, *this);
    }

    void AttachChildFrame(const std::uint32_t parent_frame,
                          const std::uint32_t child_frame) {
        Require(parent_frame == owner_frame && frame_alive && child != nullptr &&
                    child_frame != 0u &&
                    child_frame == child->RuntimeWord(172u),
                "invalid nested Dialog frame attachment");
        child_frame_attached = true;
        child->SetParentTransform(world);
    }

    void DetachChildFrame(const std::uint32_t child_frame) {
        Require(child != nullptr && child_frame != 0u &&
                    child_frame == child->RuntimeWord(172u),
                "invalid nested Dialog frame detachment");
        if (!child_frame_attached)
            return;
        const auto detached = child->WorldTransform();
        child->DetachParentFrame();
        child_frame_attached = false;
        try { child->RestoreDetachedTransform(detached); }
        catch(const std::exception& error) {
            throw std::runtime_error("nested effect frame restore: "+std::string(error.what()));
        }
    }

    void SetEnabled(const bool enabled) {
        EffectObjectPlayback::SetEnabled(state,
                                         static_cast<std::uint8_t>(enabled),
                                         *this);
    }

    bool HasMessageBinding() const noexcept {
        return static_cast<bool>(id_reader) &&
               static_cast<bool>(message_sender);
    }

    std::uint32_t ResolveTaskFacet(const std::uint32_t owner,
                                   const std::string_view task) const {
        std::uint32_t facet{};
        if (!EffectObjectTaskSlotResolver::Resolve(owner, task, facet))
            return 0u;
        return facet;
    }

    std::uint32_t FacetOwner(const std::uint32_t facet,
                             const std::string_view task,
                             const std::uint32_t offset) const {
        Require(facet >= offset, "invalid nested EffectObject task facet");
        const auto owner = facet - offset;
        std::uint32_t expected{};
        Require(EffectObjectTaskSlotResolver::Resolve(owner, task, expected) &&
                    expected == facet,
                "foreign nested EffectObject task facet");
        return owner;
    }

    // IEffectObjectRuntime
    std::uint32_t SystemInstance() override { return kSystemToken; }
    std::uint32_t ReadWord(const std::uint32_t address) override {
        if (address == kSystemToken + 164u)
            return object_counts.cylinders;
        if (address == owner_frame + 4u && frame_alive)
            return static_cast<std::uint32_t>(owner_parent_attached);
        if (child) {
            for (const auto offset : {8u, 12u, 172u}) {
                if (address == kDialogToken + offset)
                    return child->RuntimeWord(offset);
            }
        }
        throw std::logic_error("unsupported nested EffectObject word read");
    }
    void WriteWord(const std::uint32_t address,
                   const std::uint32_t value) override {
        if (address == kSystemToken + 164u) {
            object_counts.cylinders = value;
            return;
        }
        CheckDialogAddress(address, 12u);
        child->SetRuntimeWord(12u, value);
    }
    void FreeObject(EffectObjectState&) override {
        throw std::logic_error("portable EffectNested cannot self-delete");
    }

    // IEffectObjectConfigurationRuntime
    float ReadFloat(const std::uint32_t source, const std::string_view key,
                    const float fallback) override {
        Require(source == kDocumentToken,
                "invalid nested EffectObject configuration handle");
        const auto* attribute = document.FindAttribute(key);
        if (attribute == nullptr)
            return fallback;
        Require(std::holds_alternative<std::int8_t>(attribute->value) ||
                    std::holds_alternative<std::int32_t>(attribute->value) ||
                    std::holds_alternative<float>(attribute->value),
                "nested EffectObject text-number conversion is not bound");
        const auto value = attribute->ToFloat(fallback);
        Require(std::isfinite(value), "nonfinite nested EffectObject transform");
        return value;
    }
    std::uint32_t GetChildByIndex(const std::uint32_t source,
                                  const std::uint32_t index) override {
        Require(source == kDocumentToken,
                "invalid nested EffectObject child lookup");
        return index == 0u && !document.children.empty() ? kChildXmlToken : 0u;
    }
    std::uint32_t CreateInstance() override {
        Require(!instance_created && child == nullptr,
                "nested Dialog instance already exists");
        instance_created = true;
        instance_cleaned = false;
        return kDialogToken;
    }
    bool InitializeInstance(const std::uint32_t instance,
                            const std::uint32_t xml) override {
        if (instance != kDialogToken || xml != kChildXmlToken ||
            !instance_created)
            return false;
        auto plan = ReadEmbeddedPlan(document, distance_clip);
        child = std::make_unique<EffectDialog>(
            std::move(plan), textures, random, particle_counts, object_counts,
            audio, ranges, camera_hosts,
            IEffectCameraObjectHostFactory::DialogContext{0u,camera_context.group,camera_context.scale_receiver},task_clock);
        if (message_sender)
            child->BindMessageSender(message_sender);
        return true;
    }
    bool UpdateInstance(const std::uint32_t instance) override {
        Require(instance == kDialogToken && child != nullptr,
                "invalid nested Dialog start");
        return child->Prepare();
    }
    void CleanupInstance(const std::uint32_t instance,
                         std::uint32_t) override {
        Require(instance == kDialogToken && instance_created,
                "invalid nested Dialog cleanup");
        if (child) {
            (void)child->Stop(true);
            child_frame_attached = false;
        }
        instance_cleaned = true;
    }
    void DestroyInstance(const std::uint32_t instance,
                         std::uint32_t) override {
        Require(instance == kDialogToken && instance_created,
                "invalid nested Dialog destruction");
        if (child && !instance_cleaned)
            CleanupInstance(instance, 0u);
        child.reset();
        instance_created = false;
        instance_cleaned = false;
        child_frame_attached = false;
    }
    std::uint32_t CreateFrame() override {
        Require(!frame_alive, "nested EffectObject frame already exists");
        frame_alive = true;
        owner_frame = kOwnerFrameToken;
        return owner_frame;
    }
    void UpdateFrameProperties(EffectObjectState& value) override {
        Require(&value == &state, "foreign nested EffectObject frame state");
        RebuildFrame();
    }
    std::uint8_t ReadByte(const std::uint32_t address) override {
        if (address == kParentToken + 83u)
            return parent_bytes ? parent_bytes(83u)
                                : static_cast<std::uint8_t>(distance_clip);
        if (address == kParentToken + 88u)
            return parent_bytes ? parent_bytes(88u) : 0u;
        if (child) {
            for (const auto offset : {4u, 80u, 81u, 82u, 83u, 88u}) {
                if (address == kDialogToken + offset)
                    return child->RuntimeByte(offset);
            }
        }
        throw std::logic_error("unsupported nested EffectObject byte read");
    }
    void WriteByte(const std::uint32_t address,
                   const std::uint8_t value) override {
        Require(child != nullptr && address >= kDialogToken,
                "invalid nested Dialog byte write");
        const auto offset = address - kDialogToken;
        child->SetRuntimeByte(offset, value);
    }

    // IEffectObjectControlRuntime
    void ResetPlaybackFacet(EffectObjectState& value) override {
        Require(&value == &state, "foreign nested EffectObject playback state");
        (void)EffectObjectPlaybackFacet::Clear(value, 0u, *this);
    }
    void ResetInstance(const std::uint32_t instance) override {
        Require(instance == kDialogToken && child != nullptr,
                "invalid nested Dialog reset");
        child->Reset();
        child_frame_attached = false;
        instance_cleaned = false;
    }
    void UpdateFrame(EffectObjectState& value) override {
        UpdateFrameProperties(value);
    }
    bool FinalizeInstance(const std::uint32_t instance) override {
        Require(instance == kDialogToken && child != nullptr,
                "invalid nested Dialog finalization");
        return child->Prepare();
    }
    void DestroyFrame(const std::uint32_t frame) override {
        CheckFrame(frame);
        if (child_frame_attached && child) {
            const auto child_frame = child->RuntimeWord(172u);
            DetachChildFrame(child_frame);
        }
        frame_alive = false;
        owner_frame = 0u;
        owner_parent_attached = false;
        parent = IdentityEffectMatrix();
        local = IdentityEffectMatrix();
        world = IdentityEffectMatrix();
    }
    void ProcessStop(std::uint32_t, EffectObjectState&) override {
        // Portable EffectNested is owned directly by its parent's EffectSequence;
        // it is not registered in the native inline queue being pruned here.
    }
    std::uint32_t DeleteObject(EffectObjectState& value,
                              std::uint32_t) override {
        Require(&value == &state, "foreign nested EffectObject deletion");
        return 0u;
    }

    // IEffectObjectPlaybackRuntime
    double ResetAndMeasure(const std::uint32_t instance,
                           std::uint8_t) override {
        Require(instance == kDialogToken && child != nullptr,
                "invalid nested Dialog measurement");
        return child->Stop(false);
    }

    // IEffectObjectPlaybackFacetRuntime is shared with the methods above.

    // UpdateRuntime calls these through the shared updater interface.
    std::uint32_t AdvanceDialog(const std::uint32_t instance,
                                const float elapsed) {
        Require(instance == kDialogToken && child != nullptr,
                "invalid nested Dialog update");
        child->AdvanceTasks(elapsed);
        return 0u;
    }
    std::uint32_t PrepareDialog(const std::uint32_t instance) {
        Require(instance == kDialogToken && child != nullptr,
                "invalid nested Dialog prepare");
        return static_cast<std::uint32_t>(child->Prepare());
    }
    std::uint32_t ActivateDialog(const std::uint32_t instance) {
        Require(instance == kDialogToken && child != nullptr,
                "invalid nested Dialog activation");
        return static_cast<std::uint32_t>(child->BeginWaiting());
    }
    void RemoveFrameChild(const std::uint32_t frame) {
        if (frame == owner_frame && frame_alive) {
            owner_parent_attached = false;
            parent = IdentityEffectMatrix();
            RebuildFrame();
            return;
        }
        DetachChildFrame(frame);
    }
    // IEffectObjectFrameRuntime
    void SetIdentity(const std::uint32_t frame) override {
        CheckFrame(frame);
        frame_position = {};
        frame_rotation = {};
        frame_scale = {1.0f, 1.0f, 1.0f};
    }
    void Scale(const std::uint32_t frame,
               const std::array<std::uint32_t, 3u>& values,
               const std::uint32_t mode) override {
        CheckFrame(frame);
        Require(mode == 0u, "unsupported nested EffectObject scale mode");
        frame_scale = std::bit_cast<Point3>(values);
    }
    void Rotate(const std::uint32_t frame,
                const std::array<float, 3u>& axis, const float angle,
                const std::uint32_t mode) override {
        CheckFrame(frame);
        Require(mode == 2u && std::isfinite(angle),
                "unsupported nested EffectObject rotation operation");
        for (std::uint32_t index = 0u; index != 3u; ++index) {
            const std::array<float, 3u> expected{
                index == 0u ? 1.0f : 0.0f,
                index == 1u ? 1.0f : 0.0f,
                index == 2u ? 1.0f : 0.0f};
            if (axis == expected) {
                frame_rotation[index] = angle;
                return;
            }
        }
        throw std::logic_error("unknown nested EffectObject rotation axis");
    }
    void Translate(const std::uint32_t frame,
                   const std::array<std::uint32_t, 3u>& values,
                   const std::uint32_t mode) override {
        CheckFrame(frame);
        Require(mode == 2u, "unsupported nested EffectObject translation mode");
        frame_position = std::bit_cast<Point3>(values);
    }
    std::uint32_t UpdateObjects(const std::uint32_t frame) override {
        CheckFrame(frame);
        local = InstanceMatrix(frame_position, frame_rotation);
        for (std::uint32_t column = 0u; column != 3u; ++column) {
            Require(std::isfinite(frame_scale[column]),
                    "nonfinite nested EffectObject scale");
            for (std::uint32_t row = 0u; row != 3u; ++row)
                local[column * 4u + row] *= frame_scale[column];
        }
        world = owner_parent_attached
            ? MultiplyEffectMatrices(parent, local)
            : local;
        if (child_frame_attached && child)
            child->SetParentTransform(world);
        return 1u;
    }

    // IEffectObjectMetricRuntime
    void Prime(EffectObjectState& value, const std::uint32_t mode) override {
        Require(&value == &state && mode <= 1u,
                "invalid nested EffectObject metric mode");
        SetEnabled(mode != 0u);
    }
    double Read(EffectObjectState& value) override {
        Require(&value == &state, "foreign nested EffectObject metric state");
        return EffectObject::GetDuration(value);
    }
};

EffectNested::EffectNested(
    const BinaryXmlNode& node, EffectTextures& textures,
    ParticleRandom& random, ParticleCounts& particles,
    EffectObjectCounts& objects, const bool distance_clip,
    pal4::INativeEffectSound* audio, EffectRangeRandom* ranges,
    IEffectCameraObjectHostFactory* camera_hosts,
    IEffectCameraObjectHostFactory::DialogContext context,EffectTaskClock task_clock)
    : impl_(std::make_unique<Impl>(node, textures, random, particles, objects,
                                   distance_clip, audio, ranges, camera_hosts, context,std::move(task_clock))) {}

EffectNested::~EffectNested() = default;

void EffectNested::BindMessages(ConfiguredIdReader read,
                                MessageSender send) {
    Require(static_cast<bool>(read) && static_cast<bool>(send),
            "nested EffectObject message owner is not bound");
    impl_->id_reader = std::move(read);
    impl_->message_sender = std::move(send);
    if (impl_->child)
        impl_->child->BindMessageSender(impl_->message_sender);
}

void EffectNested::BindParentBytes(
    std::function<std::uint8_t(std::uint32_t)> read) {
    Require(static_cast<bool>(read),
            "nested EffectObject parent byte reader is not bound");
    impl_->parent_bytes = std::move(read);
}

std::uint8_t EffectNested::Capabilities() const noexcept {
    auto capabilities = static_cast<std::uint8_t>(EffectNestedCapability::Playback);
    if (impl_->HasMessageBinding())
        capabilities |= static_cast<std::uint8_t>(EffectNestedCapability::Message);
    return capabilities;
}

std::uint32_t EffectNested::TaskFacet(const std::uint32_t owner,
                                      const std::string_view task) const {
    return impl_->ResolveTaskFacet(owner, task);
}

void EffectNested::PlayEffect(const std::uint32_t facet,
                              const std::uint8_t loop) {
    (void)impl_->FacetOwner(facet, "PlayEffectTask", 36u);
    Start(loop);
}

float EffectNested::RemainingEffectTime(const std::uint32_t facet) {
    (void)impl_->FacetOwner(facet, "StopEffectTask", 36u);
    return static_cast<float>(RemainingPlaybackTime());
}

void EffectNested::StopEffect(const std::uint32_t facet) {
    (void)impl_->FacetOwner(facet, "StopEffectTask", 36u);
    ClearPlayback();
}

void EffectNested::PauseEffect(const std::uint32_t facet) {
    (void)impl_->FacetOwner(facet, "PauseEffectTask", 36u);
    PausePlayback();
}

std::int32_t EffectNested::ReadConfiguredId(const std::uint32_t owner,
                                           const std::string_view key,
                                           const std::int32_t fallback) {
    Require(impl_->HasMessageBinding(),
            "nested EffectObject message ID reader is not bound");
    return impl_->id_reader(owner, key, fallback);
}

void EffectNested::SendMessage(const std::uint32_t facet,
                               const std::int32_t id,
                               const std::string_view text) {
    Require(impl_->HasMessageBinding(),
            "nested EffectObject message consumer is not bound");
    (void)impl_->FacetOwner(facet, "MessageTask", 44u);
    struct Queue final : IEffectObjectQueueRuntime {
        Impl& owner;
        std::string_view text;
        Queue(Impl& value, const std::string_view message)
            : owner(value), text(message) {}
        void Dispatch(const std::uint32_t system, const std::uint32_t slot,
                      const EffectSystemHandleWords handle,
                      const std::uint32_t opaque) override {
            Require(system == owner.state.words[4u] && slot == 12u &&
                        handle.system == system && opaque == 1u,
                    "invalid nested EffectObject message queue dispatch");
            owner.message_sender(kParentToken,
                                 std::bit_cast<std::int32_t>(handle.id), text);
        }
        std::uint32_t Reset(EffectSystemHandleWords& handle) override {
            EffectHandle::ResetThunk(handle);
            return 0u;
        }
    } queue(*impl_, text);
    (void)EffectObjectQueue::Add(
        impl_->state, std::bit_cast<std::uint32_t>(id), 1u, queue);
}

bool EffectNested::Reset() {
    impl_->queuedAfterTurn=false;
    return EffectObjectControl::Reset(impl_->state, *impl_);
}

void EffectNested::Start(const std::uint8_t loop) {
    Impl::Update runtime(*impl_);
    const bool starting = (impl_->state.words[1] & 0xff0000u) == 0;
    EffectObjectUpdater::Start(impl_->state, loop, 0u, runtime);
    if (starting)
        impl_->queuedAfterTurn = ScopedEffectQueueOrder::AlreadyVisited(this);
}

void EffectNested::ClearPlayback() {
    (void)EffectObjectPlaybackFacet::Clear(impl_->state, 0u, *impl_);
}

void EffectNested::PausePlayback() {
    (void)EffectObjectPlaybackFacet::Pause(impl_->state, *impl_);
}

void EffectNested::ResumePlayback() {
    (void)EffectObjectPlaybackFacet::Resume(impl_->state, *impl_);
}

void EffectNested::SetTimedMode(const bool enabled) {
    impl_->SetEnabled(enabled);
}

double EffectNested::RemainingPlaybackTime() {
    return EffectObjectMetric::GetProgress(impl_->state, *impl_);
}

double EffectNested::Duration() const {
    return EffectObject::GetDuration(impl_->state);
}

void EffectNested::Advance(const double elapsed) {
    if (auto* child = AdvanceTasks(elapsed))
        child->AdvanceObjects(elapsed);
}

EffectDialog* EffectNested::AdvanceTasks(const double elapsed) {
    Require(std::isfinite(elapsed) && elapsed >= 0.0,
            "invalid nested EffectObject frame delta");
    Impl::Update runtime(*impl_);
    if (impl_->queuedAfterTurn) {
        impl_->queuedAfterTurn = false;
        return nullptr;
    }
    (void)EffectObjectUpdater::Update(impl_->state, elapsed, 0u, 0u, runtime);
    return impl_->child.get();
}

void EffectNested::SetSceneCamera(const RenderCamera& camera) {
    impl_->scene_camera = camera;
    if (impl_->child)
        impl_->child->SetSceneCamera(camera);
}

void EffectNested::SetParentTransform(const EffectMatrix& matrix) {
    ValidateEffectMatrix(matrix);
    impl_->parent = matrix;
    impl_->owner_parent_attached = true;
    impl_->RebuildFrame();
}

const EffectMatrix& EffectNested::Transform() const { return impl_->world; }

bool EffectNested::RenderEnabled() const {
    struct Render final:IEffectObjectRenderRuntime {
        const Impl& owner;bool enabled{};
        explicit Render(const Impl& value):owner(value){}
        std::uint8_t ReadByte(std::uint32_t address)override{Require(owner.child&&address==kDialogToken+83u,"invalid nested render flag");return owner.child->RuntimeByte(83u);}
        std::uint32_t ReadWord(std::uint32_t address)override{Require(owner.child&&address==kDialogToken+172u,"invalid nested render frame");return owner.child->RuntimeWord(172u);}
        std::uint32_t GetObjectTransform(std::uint32_t frame)override{Require(owner.child&&frame==owner.child->RuntimeWord(172u),"foreign nested render frame");return 0x6000u;}
        std::uint32_t EffectManager()override{return 0x1000u;}
        std::uint8_t ValidateTransform(std::uint32_t manager,std::uint32_t context,std::uint32_t transform)override{
            Require(manager==0x1000u&&context==0x2000u&&transform==0x6030u&&owner.scene_camera&&owner.child,"nested distance camera is unavailable");
            struct Proximity final:IEffectProximityRuntime {
                Point3 eye;explicit Proximity(Point3 p):eye(p){}
                std::uint8_t ReadByte(std::uint32_t a)override{Require(a==0x1004u,"foreign nested effect gate");return 1;}
                std::uint32_t ReadWord(std::uint32_t a)override{Require(a==0x2004u,"foreign nested camera frame");return 0x3000u;}
                float ReadFloat(std::uint32_t a)override{Require(a==0x1008u,"foreign nested effect radius");return kRenderRadius*kRenderRadius;}
                EffectPosition ObjectPosition(std::uint32_t a)override{Require(a==0x3000u,"foreign nested camera");return {eye[0],eye[1],eye[2]};}
            } proximity(owner.scene_camera->eye);
            const auto& matrix=owner.child->WorldTransform();
            return EffectSystemCallbacks::ValidateObjectTransform(manager,context,{matrix[12],matrix[13],matrix[14]},proximity);
        }
        void NoOpDraw(std::uint32_t context)override{Require(context==0x2000u,"foreign nested draw context");enabled=true;}
    } runtime(*impl_);
    EffectObjectRenderer::Render(impl_->state,0x2000u,runtime);return runtime.enabled;
}

const EffectDialog* EffectNested::Child() const { return impl_->child.get(); }
EffectObjectState& EffectNested::State() { return impl_->state; }
const EffectObjectState& EffectNested::State() const { return impl_->state; }

std::array<float, 3> EffectNested::Scale() const {
    std::array<std::uint32_t, 3> values{};
    (void)EffectObjectTransformFacets::GetScale(impl_->state, values);
    return std::bit_cast<Point3>(values);
}

void EffectNested::SetScale(const std::array<float, 3> values,
                            const bool additive) {
    Impl::Transform runtime(*impl_);
    (void)EffectObjectTransformFacets::SetScale(
        impl_->state, values, static_cast<std::uint8_t>(additive), 0u,
        runtime);
}

std::array<float, 3> EffectNested::Position() const {
    std::array<std::uint32_t, 3> values{};
    (void)StripProperties::GetRotation(
        std::span<const std::uint32_t, 22u>(impl_->state.words.data(), 22u),
        values);
    return std::bit_cast<Point3>(values);
}

void EffectNested::SetPosition(const std::array<float, 3> values,
                               const bool relative) {
    Impl::Transform runtime(*impl_);
    (void)EffectObjectTransformFacets::SetPosition(
        impl_->state, values, static_cast<std::uint8_t>(relative), 0u,
        runtime);
}

std::array<float, 3> EffectNested::Rotation() const {
    std::array<std::uint32_t, 3> values{};
    (void)StripProperties::GetScale(
        std::span<const std::uint32_t, 19u>(impl_->state.words.data(), 19u),
        values);
    return std::bit_cast<Point3>(values);
}

void EffectNested::SetRotation(const std::array<float, 3> values,
                               const bool relative) {
    Impl::Transform runtime(*impl_);
    (void)EffectObjectTransformFacets::SetRotation(
        impl_->state, values, static_cast<std::uint8_t>(relative), 0u,
        runtime);
}

void EffectNested::SetFaceTarget(const Point3& target){
    for(float axis:target)Require(std::isfinite(axis),"nonfinite nested EffectObject face target");
    (void)EffectObjectAimFacet::SetTarget(impl_->state,std::bit_cast<std::array<std::uint32_t,3>>(target));
}

void EffectNested::SetFaceRotation(const Point3& angles){
    for(float angle:angles)Require(std::isfinite(angle),"nonfinite nested EffectObject face rotation");
    (void)EffectObjectAimFacet::SetRotationOffset(impl_->state,std::bit_cast<std::array<std::uint32_t,3>>(angles));
}

void EffectNested::ActivateFace(){
    struct Runtime final : IEffectObjectAimRuntime {
        Impl& owner;
        rw::Matrix matrix;
        explicit Runtime(Impl& owner):owner(owner){}
        void GetPosition(const EffectObjectState& state,std::array<std::uint32_t,3>& output) override {
            (void)StripProperties::GetRotation(std::span(state.words).first<22u>(),output);
        }
        void Normalize(Point3& value) override {
            const auto source=value;
            (void)rw_math::Normalize(value,source);
        }
        void UpdateMatrix(EffectObjectAimMatrix& value) override {
            auto updated=std::bit_cast<rw::Matrix>(value);
            updated.update();
            value=std::bit_cast<EffectObjectAimMatrix>(updated);
        }
        std::uint32_t GetFrame(const EffectObjectState& state) override {
            Require(&state==&owner.state,"foreign nested EffectObject aim state");
            return owner.owner_frame;
        }
        void SetFrameIdentity(std::uint32_t frame) override {owner.CheckFrame(frame);matrix.setIdentity();}
        void ScaleFrame(std::uint32_t frame,const std::array<std::uint32_t,3>& bits,std::uint32_t mode) override {
            owner.CheckFrame(frame);
            const auto value=Vector(std::bit_cast<Point3>(bits));
            matrix.scale(&value,static_cast<rw::CombineOp>(mode));
        }
        void ApplyMatrix(std::uint32_t frame,const EffectObjectAimMatrix& value,std::uint32_t mode) override {
            owner.CheckFrame(frame);
            const auto basis=std::bit_cast<rw::Matrix>(value);
            matrix.transform(&basis,static_cast<rw::CombineOp>(mode));
        }
        void TranslateFrame(std::uint32_t frame,const std::array<std::uint32_t,3>& bits,std::uint32_t mode) override {
            owner.CheckFrame(frame);
            const auto value=Vector(std::bit_cast<Point3>(bits));
            matrix.translate(&value,static_cast<rw::CombineOp>(mode));
        }
        void UpdateFrameRotation(std::uint32_t frame,const std::array<std::uint32_t,3>& bits,Point3& output) override {
            owner.CheckFrame(frame);
            AimFrameRotation rotation(matrix);
            FrameRotationState state{};
            rotation.Read(state);
            (void)FrameRotation::Update(state,std::bit_cast<Point3>(bits),output,rotation);
        }
        std::uint8_t SetRotation(EffectObjectState& state,const Point3& angles,std::uint32_t mode) override {
            Require(&state==&owner.state && mode==0u,"invalid nested EffectObject aim rotation");
            Impl::Transform transform(owner);
            return static_cast<std::uint8_t>(EffectObjectTransformFacets::SetRotation(state,angles,0u,0u,transform));
        }
    } runtime(*impl_);
    (void)EffectObjectAimFacet::UpdateFrame(impl_->state,1u,runtime);
}

void EffectNested::ApplyRevolution(const std::array<float,3>& origin,const std::array<float,6>& motion) {
    struct Runtime final:IEffectObjectRevoluteFrameRuntime {
        EffectNested& owner; explicit Runtime(EffectNested& v):owner(v){}
        std::uint32_t GetFrame(EffectObjectState& state) override{Require(&state==&owner.impl_->state && owner.impl_->frame_alive,"nested revolution frame missing");return kOwnerFrameToken;}
        void Combine(std::uint32_t matrix,const EffectMatrix& op,std::uint32_t mode){Require(matrix==kOwnerFrameToken+16 && mode==2,"invalid nested revolution matrix");owner.impl_->local=MultiplyEffectMatrices(op,owner.impl_->local);}
        void TranslateMatrix(std::uint32_t matrix,const std::array<float,3>& v,std::uint32_t mode)override{auto op=IdentityEffectMatrix();for(unsigned i=0;i<3;++i)op[12+i]=v[i];Combine(matrix,op,mode);}
        void RotateMatrix(std::uint32_t matrix,const std::array<float,3>& axis,float angle,std::uint32_t mode)override{
            Point3 rotation{};for(unsigned i=0;i<3;++i)rotation[i]=axis[i]*angle;Combine(matrix,InstanceMatrix({},rotation),mode);
        }
        void UpdateFrameObjects(std::uint32_t frame)override{owner.impl_->CheckFrame(frame);auto& p=*owner.impl_;p.world=p.owner_parent_attached?MultiplyEffectMatrices(p.parent,p.local):p.local;if(p.child_frame_attached && p.child)p.child->SetParentTransform(p.world);}
        float ReadFloat(std::uint32_t address)override{Require(address>=kOwnerFrameToken+64 && address<=kOwnerFrameToken+72 && (address-kOwnerFrameToken-64)%4==0,"invalid nested revolution position");return owner.impl_->local[12+(address-kOwnerFrameToken-64)/4];}
        std::uint32_t SetPosition(EffectObjectState& state,const std::array<float,3>& value,std::uint32_t mode)override{Require(&state==&owner.impl_->state && mode==0,"invalid nested revolution position mode");owner.SetPosition(value,false);return 1;}
    } runtime(*this);
    (void)EffectObjectRevoluteFrame::Apply(impl_->state,origin,{motion[0],motion[1],motion[2]},{motion[3],motion[4],motion[5]},0,runtime);
}

void EffectNested::WriteReport(std::ostream& output,
                               const bool include_particles) const {
    output << std::setprecision(9) << "{\"class\":\"EffectObject\",\"active\":"
           << unsigned(StateByte(impl_->state, 4u)) << ",\"enabled\":"
           << unsigned(StateByte(impl_->state, 7u)) << ",\"loop\":"
           << unsigned(StateByte(impl_->state, 88u)) << ",\"duration\":"
           << Duration() << ",\"message_bound\":"
           << (impl_->HasMessageBinding() ? "true" : "false")
           << ",\"transform\":[";
    for (std::size_t index = 0; index != impl_->world.size(); ++index) {
        if (index != 0u)
            output << ',';
        output << impl_->world[index];
    }
    output << "],\"child\":";
    if (impl_->child)
        impl_->child->Sequence().WriteReport(output, include_particles);
    else
        output << "null";
    output << '}';
}

}  // namespace pal4::portable
