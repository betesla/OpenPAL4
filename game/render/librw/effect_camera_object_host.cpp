#include "render/librw/librw_effect_camera_object_host.h"

#include "core/effects/effect_camera_constraints.h"
#include "core/effects/effect_camera_lifecycle.h"
#include "core/effects/effect_camera_position.h"
#include "core/effects/effect_camera_properties.h"
#include "core/effects/effect_camera_transform_updater.h"
#include "core/math/game_math_tables.h"
#include "core/math/game_vector_math.h"
#include <rw.h>
#ifndef PAL4_EFFECT_CAMERA_PORTABLE_ONLY
#include "render/librw/librw_device.h"
#endif
#include "core/effects/render_device.h"
#include "core/resources/xml_float_to_int.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace pal4::graphics {
namespace {

void Require(bool value, const char* message) {
    if (!value) throw std::logic_error(message);
}

rw::V3d Vector(const CameraVector3& value) {
    return {value[0], value[1], value[2]};
}

rw::Matrix DecodeMatrix(const std::array<float, 16>& values) {
    for (const auto value : values)
        if (!std::isfinite(value))
            throw std::invalid_argument("effect camera parent transform is not finite");
    if (values[3] != 0.0f || values[7] != 0.0f || values[11] != 0.0f ||
        values[15] != 1.0f)
        throw std::invalid_argument("effect camera parent transform is not affine");
    rw::Matrix result{};
    result.right = {values[0], values[1], values[2]};
    result.up = {values[4], values[5], values[6]};
    result.at = {values[8], values[9], values[10]};
    result.pos = {values[12], values[13], values[14]};
    return result;
}

std::array<float, 16> EncodeMatrix(const rw::Matrix& matrix) {
    return {matrix.right.x, matrix.right.y, matrix.right.z, 0.0f,
            matrix.up.x, matrix.up.y, matrix.up.z, 0.0f,
            matrix.at.x, matrix.at.y, matrix.at.z, 0.0f,
            matrix.pos.x, matrix.pos.y, matrix.pos.z, 1.0f};
}

const GameMathTables& MathTables() {
    static const auto tables = [] {
        GameMathTables result;
        result.InitializeConstants();
        static_cast<void>(result.CalculateSquareRootTable());
        return result;
    }();
    return tables;
}

class SharedState;

class Host final : public portable::IEffectCameraObjectHost {
public:
    Host(std::shared_ptr<SharedState>, std::size_t, std::string_view,
         const BinaryXmlNode&,portable::IEffectCameraObjectHostFactory::DialogContext);
    ~Host() override;

    void BindParentBytes(std::function<std::uint8_t(std::uint32_t)>) override;
    void BindParentQueue(std::function<void(bool)>) override;
    void BindLiveTargetReader(LiveTargetReader read) override { live_target_reader_=std::move(read); }
    void BindStoredTargetReader(LiveTargetReader read) override { stored_target_reader_=std::move(read); }
    std::uint32_t ConfigurationDocument(const BinaryXmlNode&) override;
    pal4::IEffectCameraObjectRuntime& ObjectRuntime() override;
    pal4::IEffectCameraConfigurationRuntime& ConfigurationRuntime() override;
    pal4::IEffectCameraLifecycleRuntime& LifecycleRuntime() override;
    pal4::IEffectCameraTransformRuntime& TransformRuntime() override;
    pal4::IEffectCameraPropertiesRuntime& PropertiesRuntime() override;
    pal4::IEffectCameraRotationBasisRuntime& RotationBasisRuntime() override;
    pal4::IEffectCameraConstraintsRuntime& ConstraintsRuntime() override;
    std::array<float, 16> SourceTransform(std::uint32_t) override;
    bool HasSourceFrameParent(std::uint32_t) const override;
    void DetachSourceFrame(std::uint32_t) override;
    void SetSourceParentTransform(std::uint32_t,
                                 const std::array<float, 16>&) override;

    struct Object final : IEffectCameraObjectRuntime {
        Host& h;
        explicit Object(Host& owner) : h(owner) {}
        void ResetBase(EffectCameraObjectState&) override;
        void InitializeXml(EffectCameraObjectState&, std::uint32_t) override;
        void DestroyXml(EffectCameraObjectState&, std::uint32_t) override;
        void FinalizeField64(EffectCameraObjectState&, std::uint32_t,
                             std::uint32_t) override;
        void FinalizeBase(EffectCameraObjectState&) override;
        std::uint32_t SystemInstance() override;
        std::uint32_t ReadWord(std::uint32_t) override;
        void WriteWord(std::uint32_t, std::uint32_t) override;
        std::uint8_t StartCameraFacet(EffectCameraObjectState&,
                                      std::uint32_t) override;
    } object;

    struct Config final : IEffectCameraConfigurationRuntime {
        Host& h;
        explicit Config(Host& owner) : h(owner) {}
        std::int32_t ReadInt(std::uint32_t, std::string_view,
                             std::int32_t) override;
        float ReadFloat(std::uint32_t, std::string_view, float) override;
        float ReadTreeFloat(std::uint32_t, std::string_view, float) override;
        std::uint32_t ReadTargetName(std::uint32_t, std::string_view,
                                     std::uint32_t) override;
        void AssignTargetName(EffectCameraObjectState&, std::uint32_t) override;
        void ReleaseTargetName(std::uint32_t) override;
        std::uint32_t CreateFrame() override;
        void SetFrameIdentity(std::uint32_t) override;
        void RotateFrame(std::uint32_t, std::uint32_t, float,
                         std::uint32_t) override;
        void UpdateFrameObjects(std::uint32_t) override;
        void AssignXml(EffectCameraObjectState&, std::uint32_t) override;
        std::uint32_t CachedDocument(EffectCameraObjectState&) override;
        void StartCameraFacet(EffectCameraObjectState&,
                              std::uint32_t) override;
    } config;

    struct Life final : IEffectCameraLifecycleRuntime {
        Host& h;
        explicit Life(Host& owner) : h(owner) {}
        void StopFacet(EffectCameraObjectState&, std::uint32_t) override;
        void ProcessEvent2(EffectCameraObjectState&) override;
        std::uint32_t Finalize(EffectCameraObjectState&, std::uint32_t) override;
        void DestroyFrame(std::uint32_t) override;
        std::uint8_t UpdateTransform(EffectCameraObjectState&) override;
        bool ContextReady(EffectCameraObjectState&) override;
        bool HasTargetObject(EffectCameraObjectState&) override;
        std::uint32_t TargetFrame(EffectCameraObjectState&) override;
        std::uint32_t CloneHierarchy(std::uint32_t) override;
        void ProcessEvent(EffectCameraObjectState&) override;
        void TranslateFrame(std::uint32_t,
                            const std::array<std::uint32_t, 3>&,
                            std::uint32_t) override;
        void SetFrameIdentity(std::uint32_t) override;
        std::uint32_t ObjectTransform(std::uint32_t) override;
        void ApplyTransform(std::uint32_t, std::uint32_t,
                            std::uint32_t) override;
        std::uint8_t UpdateFrameObjects(std::uint32_t) override;
    } life;

    struct Transform final : IEffectCameraTransformRuntime {
        Host& h;
        explicit Transform(Host& owner) : h(owner) {}
        std::uint32_t ReadWord(std::uint32_t) override;
        CameraVector3 GetTargetPosition(const EffectCameraObjectState&,
                                        std::uint32_t) override;
        CameraVector3 GetTargetLookAt(const EffectCameraObjectState&,
                                      std::uint32_t) override;
        std::uint32_t ObjectTransform(std::uint32_t) override;
        float ReadFloat(std::uint32_t) override;
        void SetupMatrix(CameraMatrixWords&, std::uint32_t) override;
        void MultiplyMatrix(CameraMatrixWords&, std::uint32_t) override;
        void TransformPoint(CameraVector3&, const CameraMatrixWords&) override;
        void TransformVector(CameraVector3&, const CameraMatrixWords&) override;
        void Normalize(CameraVector3&) override;
        void UpdateMatrix(CameraMatrixWords&) override;
        void SetFrameIdentity(std::uint32_t) override;
        void ApplyMatrix(std::uint32_t, const CameraMatrixWords&,
                         std::uint32_t) override;
        std::uint32_t UpdateFrameObjects(std::uint32_t) override;
        void RotateFrame(std::uint32_t, const CameraVector3&, float,
                         std::uint32_t) override;
        void TranslateFrame(std::uint32_t,
                            const std::array<std::uint32_t, 3>&,
                            std::uint32_t) override;
    } transform;

    struct Properties final : IEffectCameraPropertiesRuntime {
        Host& h;
        explicit Properties(Host& owner) : h(owner) {}
        void CalculateAngles(std::uint32_t, EffectCameraObjectState&,
                             std::uint32_t) override;
    } properties;

    struct Rotation final : IEffectCameraRotationBasisRuntime {
        Host& h;
        explicit Rotation(Host& owner) : h(owner) {}
        void Normalize(CameraVector3&) override;
        void UpdateMatrix(CameraMatrixWords&) override;
        std::array<std::uint32_t, 3> CalculateAngles(
            const CameraMatrixWords&) override;
        std::uint8_t ApplyAngles(EffectCameraObjectState&,
                                 const std::array<std::uint32_t, 3>&,
                                 std::uint32_t) override;
    } rotation;

    struct Constraints final : IEffectCameraConstraintsRuntime {
        Host& h;
        explicit Constraints(Host& owner) : h(owner) {}
        void UpdateTransform(EffectCameraObjectState&) override;
        void Translate(std::uint32_t, const CameraVector3&,
                       std::uint32_t) override;
        void Rotate(std::uint32_t, const CameraVector3&, float,
                    std::uint32_t) override;
        CameraVector3 MatrixTranslation(std::uint32_t) override;
        std::uint32_t SetPosition(EffectCameraObjectState&,
                                  const CameraVector3&) override;
    } constraints;

private:
    friend class SharedState;
    std::shared_ptr<SharedState> shared_;
    std::string object_name_;
    portable::IEffectCameraObjectHostFactory::DialogContext context_;
    BinaryXmlNode document_;
    std::function<std::uint8_t(std::uint32_t)> read_parent_byte_;
    std::function<void(bool)> set_queued_;
    LiveTargetReader live_target_reader_;
    LiveTargetReader stored_target_reader_;
    EffectCameraObjectState* state_{};
    std::string target_name_;
    std::uint32_t document_token_{};
    std::uint32_t target_name_token_{};
    std::uint32_t source_frame_{};
    std::uint32_t parent_frame_{};
    std::vector<std::uint32_t> owned_frames_;
    std::uint64_t activation_{};
    bool queued_{};
    bool finalized_{};

    [[nodiscard]] const BinaryXmlNode& Node(std::uint32_t) const;
    [[nodiscard]] float Number(std::uint32_t, std::string_view, float) const;
    [[nodiscard]] std::int32_t Integer(std::uint32_t, std::string_view,
                                       std::int32_t) const;
    void RequireDevice(bool idle = false) const;
    void SetQueued(bool);
    void DestroyFrames() noexcept;
};

class SharedState final {
public:
    explicit SharedState(LibrwEffectCameraObjectCoreBindings bindings)
        : bindings_(bindings) {}

    struct FrameRecord {
        rw::Frame* frame{};
        std::uint32_t parent_token{};
        std::uint32_t matrix_token{};
        bool owned{};
        bool source{};
    };
    struct Pending {
        enum class Kind { identity, matrix, translate, rotate } kind{};
        rw::Matrix matrix{};
        rw::V3d vector{};
        float angle{};
        rw::CombineOp combine{rw::COMBINEREPLACE};
        bool restore{};
    };

    LibrwEffectCameraObjectCoreBindings bindings_;
    std::map<std::uint32_t, FrameRecord> frames_;
    std::map<std::uint32_t, rw::Frame*> transforms_;
    std::vector<Pending> pending_;
    std::uint64_t next_activation_{};
    std::uint64_t base_activation_{};
    std::uint32_t next_token_{0x61000000u};
    std::size_t live_hosts_{};

    [[nodiscard]] portable::RenderDevice& Device() const { return bindings_.device; }
    [[nodiscard]] rw::Camera* Camera() const { return bindings_.camera(); }
    [[nodiscard]] bool ContextCurrent() const { return bindings_.context_current(); }
    [[nodiscard]] std::uint32_t Token() {
        if (next_token_ > std::numeric_limits<std::uint32_t>::max() - 0x1000u)
            throw std::overflow_error("effect camera logical token space exhausted");
        const auto result = next_token_;
        next_token_ += 0x1000u;
        return result;
    }
    FrameRecord& Frame(std::uint32_t token) {
        const auto found = frames_.find(token);
        Require(found != frames_.end() && found->second.frame,
                "effect camera frame token is foreign or retired");
        return found->second;
    }
    const FrameRecord& Frame(std::uint32_t token) const {
        const auto found = frames_.find(token);
        Require(found != frames_.end() && found->second.frame,
                "effect camera frame token is foreign or retired");
        return found->second;
    }
    rw::Frame& FrameObject(std::uint32_t token) { return *Frame(token).frame; }
    std::uint32_t AddFrame(rw::Frame* frame, bool owned, bool source = false,
                           std::uint32_t parent = 0u) {
        Require(frame != nullptr, "effect camera frame allocation returned null");
        const auto token = Token();
        frames_.emplace(token, FrameRecord{frame, parent, Token(), owned, source});
        return token;
    }
    std::uint32_t Transform(std::uint32_t frame_token) {
        auto& entry = Frame(frame_token);
        if (entry.matrix_token == 0u) entry.matrix_token = Token();
        (void)entry.frame->getLTM();
        transforms_[entry.matrix_token] = entry.frame;
        return entry.matrix_token;
    }
    rw::Matrix& Matrix(std::uint32_t address) {
        for (auto& [token, entry] : frames_)
            if (entry.frame && address == token + 16u) return entry.frame->matrix;
        for (auto& [token, frame] : transforms_)
            if (address == token) {
                (void)frame->getLTM();
                return frame->ltm;
            }
        throw std::logic_error("effect camera matrix token is foreign");
    }
    const rw::Matrix& TransformMatrix(std::uint32_t token) {
        const auto found = transforms_.find(token);
        Require(found != transforms_.end() && found->second,
                "effect camera transform token is foreign");
        (void)found->second->getLTM();
        return found->second->ltm;
    }
    std::uint32_t Parent(std::uint32_t token) const { return Frame(token).parent_token; }
    void Destroy(std::uint32_t token) {
        auto found = frames_.find(token);
        Require(found != frames_.end() && found->second.owned && found->second.frame,
                "effect camera destroy requires an owned frame token");
        auto* frame = found->second.frame;
        const bool source = found->second.source;
        const auto parent_token = found->second.parent_token;
        transforms_.erase(found->second.matrix_token);
        if (source && frame->getParent()) frame->removeChild();
        frame->destroyHierarchy();
        found->second.frame = nullptr;
        if (source && parent_token != 0u) {
            const auto parent = frames_.find(parent_token);
            if (parent != frames_.end() && parent->second.frame) {
                parent->second.frame->destroyHierarchy();
                parent->second.frame = nullptr;
                transforms_.erase(parent->second.matrix_token);
            }
        }
    }
};

void ApplyCameraOperation(rw::Frame& frame,
                          const SharedState::Pending& operation) {
    switch (operation.kind) {
    case SharedState::Pending::Kind::identity:
        frame.matrix.setIdentity();
        break;
    case SharedState::Pending::Kind::matrix:
        frame.transform(&operation.matrix, operation.combine);
        break;
    case SharedState::Pending::Kind::translate:
        frame.translate(&operation.vector, operation.combine);
        break;
    case SharedState::Pending::Kind::rotate:
        frame.rotate(&operation.vector, operation.angle, operation.combine);
        break;
    }
    frame.updateObjects();
}

Host::Host(std::shared_ptr<SharedState> shared, std::size_t,
           const std::string_view object_name, const BinaryXmlNode& document,
           const portable::IEffectCameraObjectHostFactory::DialogContext context)
    : object(*this), config(*this), life(*this), transform(*this),
      properties(*this), rotation(*this), constraints(*this),
      shared_(std::move(shared)),
      object_name_(object_name), context_(context), document_(document) {
    document_token_ = shared_->Token();
    target_name_token_ = shared_->Token();
    ++shared_->live_hosts_;
}

Host::~Host() {
    DestroyFrames();
    if (queued_) {
        try { SetQueued(false); } catch (...) {}
    }
    if (shared_ && shared_->live_hosts_) --shared_->live_hosts_;
}

void Host::RequireDevice(const bool idle) const {
    Require(shared_ && shared_->ContextCurrent(),
            "effect camera requires its current librw device");
    if (idle)
        Require(shared_->Device().resourceChangesAllowed(),
                "effect camera resource operation requires an idle librw device");
}

void Host::BindParentBytes(std::function<std::uint8_t(std::uint32_t)> read) {
    Require(bool(read), "effect camera parent-byte reader is missing");
    Require(!read_parent_byte_, "effect camera parent-byte reader already bound");
    read_parent_byte_ = std::move(read);
}

void Host::BindParentQueue(std::function<void(bool)> set_queued) {
    Require(bool(set_queued), "effect camera queue callback is missing");
    Require(!set_queued_, "effect camera queue callback already bound");
    set_queued_ = std::move(set_queued);
}

std::uint32_t Host::ConfigurationDocument(const BinaryXmlNode& configuration) {
    Require(configuration.name == "CameraObject" &&
                configuration.name == document_.name,
            "effect camera configuration document changed after host creation");
    return document_token_;
}

pal4::IEffectCameraObjectRuntime& Host::ObjectRuntime() { return object; }
pal4::IEffectCameraConfigurationRuntime& Host::ConfigurationRuntime() { return config; }
pal4::IEffectCameraLifecycleRuntime& Host::LifecycleRuntime() { return life; }
pal4::IEffectCameraTransformRuntime& Host::TransformRuntime() { return transform; }
pal4::IEffectCameraPropertiesRuntime& Host::PropertiesRuntime() { return properties; }
pal4::IEffectCameraRotationBasisRuntime& Host::RotationBasisRuntime() { return rotation; }
pal4::IEffectCameraConstraintsRuntime& Host::ConstraintsRuntime() { return constraints; }

std::array<float, 16> Host::SourceTransform(const std::uint32_t source_frame) {
    Require(source_frame == source_frame_ && source_frame != 0u,
            "foreign effect camera source transform frame");
    RequireDevice();
    const auto role = shared_->Transform(source_frame);
    return EncodeMatrix(shared_->TransformMatrix(role));
}

const BinaryXmlNode& Host::Node(const std::uint32_t document) const {
    Require(document == document_token_, "foreign effect camera XML document");
    return document_;
}

std::int32_t Host::Integer(const std::uint32_t document, const std::string_view key,
                           const std::int32_t fallback) const {
    const auto* attribute = Node(document).FindAttribute(key);
    if (!attribute) return fallback;
    Require(std::holds_alternative<std::int8_t>(attribute->value) ||
                std::holds_alternative<std::int32_t>(attribute->value) ||
                std::holds_alternative<float>(attribute->value),
            "effect camera XML integer conversion is not bound");
    if (const auto* value = std::get_if<float>(&attribute->value))
        return XmlFloatToInt(std::bit_cast<std::uint32_t>(*value));
    return std::bit_cast<std::int32_t>(attribute->ToInt(
        std::bit_cast<std::uint32_t>(fallback)));
}

float Host::Number(const std::uint32_t document, const std::string_view key,
                   const float fallback) const {
    const auto* attribute = Node(document).FindAttribute(key);
    if (!attribute) return fallback;
    Require(std::holds_alternative<std::int8_t>(attribute->value) ||
                std::holds_alternative<std::int32_t>(attribute->value) ||
                std::holds_alternative<float>(attribute->value),
            "effect camera XML numeric conversion is not bound");
    const auto value = attribute->ToFloat(fallback);
    Require(std::isfinite(value), "effect camera XML value is not finite");
    return value;
}

void Host::SetQueued(const bool queued) {
    Require(bool(set_queued_), "effect camera parent queue binding is missing");
    if (queued_ == queued) return;
    set_queued_(queued);
    queued_ = queued;
}

void Host::DestroyFrames() noexcept {
    for (auto token = owned_frames_.rbegin(); token != owned_frames_.rend(); ++token) {
        try {
            const auto found = shared_->frames_.find(*token);
            if (found != shared_->frames_.end() && found->second.frame)
                shared_->Destroy(*token);
        } catch (...) {}
    }
    owned_frames_.clear();
    source_frame_ = parent_frame_ = 0u;
}

bool Host::HasSourceFrameParent(const std::uint32_t source_frame) const {
    Require(source_frame == source_frame_ && source_frame_ != 0u,
            "foreign effect camera source frame");
    return shared_->Frame(source_frame).frame->getParent() != nullptr;
}

void Host::DetachSourceFrame(const std::uint32_t source_frame) {
    Require(source_frame == source_frame_ && source_frame_ != 0u,
            "foreign effect camera source frame");
    RequireDevice(true);
    auto& frame = shared_->Frame(source_frame);
    if (frame.frame->getParent()) frame.frame->removeChild();
    frame.parent_token = 0u;
}

void Host::SetSourceParentTransform(
    const std::uint32_t source_frame,
    const std::array<float, 16>& parent_transform) {
    Require(source_frame == source_frame_ && source_frame_ != 0u && parent_frame_ != 0u,
            "foreign effect camera source hierarchy");
    RequireDevice(true);
    auto value = DecodeMatrix(parent_transform);
    auto& parent = shared_->FrameObject(parent_frame_);
    parent.transform(&value, rw::COMBINEREPLACE);
    parent.updateObjects();
}

void Host::Object::ResetBase(EffectCameraObjectState& state) {
    state = {};
    state.words[3] = h.context_.effect;
    state.words[4] = h.context_.group;
}
void Host::Object::InitializeXml(EffectCameraObjectState& state, std::uint32_t offset) {
    Require(offset == 132u, "effect camera XML owner offset");
    Require(h.state_ == nullptr, "effect camera state already initialized");
    h.state_ = &state;
}
void Host::Object::DestroyXml(EffectCameraObjectState&, std::uint32_t offset) {
    Require(offset == 132u, "effect camera XML owner offset");
}
void Host::Object::FinalizeField64(EffectCameraObjectState& state,
                                  std::uint32_t offset, std::uint32_t flag) {
    Require(offset == 64u && flag == 1u, "effect camera finalize field");
    h.target_name_.clear();
    state.words[16] = 0u;
}
void Host::Object::FinalizeBase(EffectCameraObjectState& state) { state.words[0] = 0u; }
std::uint32_t Host::Object::SystemInstance() {
    return h.context_.group;
}
std::uint32_t Host::Object::ReadWord(const std::uint32_t address) {
    Require(address == SystemInstance() + 164u, "foreign effect-system count token");
    return h.shared_->bindings_.camera_object_count;
}
void Host::Object::WriteWord(const std::uint32_t address, const std::uint32_t value) {
    Require(address == SystemInstance() + 164u, "foreign effect-system count token");
    h.shared_->bindings_.camera_object_count = value;
}
std::uint8_t Host::Object::StartCameraFacet(EffectCameraObjectState& state,
                                           const std::uint32_t facet) {
    Require(facet == 24u, "effect camera mode facet");
    EffectCameraLifecycle::Pause(state, h.life);
    return 1u;
}

std::int32_t Host::Config::ReadInt(std::uint32_t document, std::string_view key,
                                  std::int32_t fallback) {
    return h.Integer(document, key, fallback);
}
float Host::Config::ReadFloat(std::uint32_t document, std::string_view key,
                              float fallback) {
    return h.Number(document, key, fallback);
}
float Host::Config::ReadTreeFloat(std::uint32_t document, std::string_view key,
                                  float fallback) {
    return h.Number(document, key, fallback);
}
std::uint32_t Host::Config::ReadTargetName(std::uint32_t document,
                                           std::string_view key,
                                           std::uint32_t) {
    const auto* attribute = h.Node(document).FindAttribute(key);
    h.target_name_.clear();
    if (attribute) {
        const auto* text = std::get_if<std::string>(&attribute->value);
        Require(text != nullptr, "effect camera target name is not an XML string");
        h.target_name_ = *text;
    }
    return h.target_name_token_;
}
void Host::Config::AssignTargetName(EffectCameraObjectState& state,
                                   const std::uint32_t token) {
    Require(&state == h.state_ && token == h.target_name_token_,
            "foreign effect camera target-name owner/token");
    state.words[16] = token;
}
void Host::Config::ReleaseTargetName(const std::uint32_t token) {
    Require(token == h.target_name_token_, "foreign effect camera target-name token");
}
std::uint32_t Host::Config::CreateFrame() {
    h.RequireDevice(true);
    h.owned_frames_.reserve(h.owned_frames_.size() + 2u);
    auto* parent = rw::Frame::create();
    if (!parent) throw std::bad_alloc();
    std::uint32_t parent_token{};
    std::uint32_t source_token{};
    rw::Frame* source{};
    try {
        parent_token = h.shared_->AddFrame(parent, true);
        source = rw::Frame::create();
        if (!source) throw std::bad_alloc();
        source_token = h.shared_->AddFrame(source, true, true, parent_token);
        source->matrix.setIdentity();
        Require(parent->addChild(source) != nullptr,
                "effect camera source frame attach failed");
        h.parent_frame_ = parent_token;
        h.source_frame_ = source_token;
        h.owned_frames_.push_back(parent_token);
        h.owned_frames_.push_back(source_token);
        return source_token;
    } catch (...) {
        if (source) {
            if (source->getParent()) source->removeChild();
            source->destroyHierarchy();
        }
        if (source_token) {
            const auto found = h.shared_->frames_.find(source_token);
            if (found != h.shared_->frames_.end()) {
                found->second.frame = nullptr;
                h.shared_->transforms_.erase(found->second.matrix_token);
            }
        }
        if (parent_token) {
            const auto found = h.shared_->frames_.find(parent_token);
            if (found != h.shared_->frames_.end()) {
                if (found->second.frame) found->second.frame->destroyHierarchy();
                found->second.frame = nullptr;
            }
        } else {
            parent->destroyHierarchy();
        }
        throw;
    }
}
void Host::Config::SetFrameIdentity(std::uint32_t frame) {
    h.RequireDevice();
    h.shared_->FrameObject(frame).matrix.setIdentity();
    h.shared_->FrameObject(frame).updateObjects();
}
void Host::Config::RotateFrame(std::uint32_t frame, std::uint32_t axis,
                               float angle, std::uint32_t mode) {
    Require(axis >= 0x84a1e8u && axis <= 0x84a200u &&
                (axis - 0x84a1e8u) % 12u == 0u,
            "effect camera configuration axis token");
    CameraVector3 vector{};
    vector[(axis - 0x84a1e8u) / 12u] = 1.0f;
    h.transform.RotateFrame(frame, vector, angle, mode);
}
void Host::Config::UpdateFrameObjects(std::uint32_t frame) {
    h.transform.UpdateFrameObjects(frame);
}
void Host::Config::AssignXml(EffectCameraObjectState&, std::uint32_t document) {
    static_cast<void>(h.Node(document));
}
std::uint32_t Host::Config::CachedDocument(EffectCameraObjectState&) {
    return h.document_token_;
}
void Host::Config::StartCameraFacet(EffectCameraObjectState& state,
                                   std::uint32_t facet) {
    Require(facet == 24u, "effect camera reload facet");
    EffectCameraLifecycle::Pause(state, h.life);
}

void Host::Life::StopFacet(EffectCameraObjectState& state, std::uint32_t facet) {
    Require(facet == 24u, "effect camera stop facet");
    EffectCameraLifecycle::Pause(state, *this);
}
void Host::Life::ProcessEvent2(EffectCameraObjectState&) { h.SetQueued(false); }
std::uint32_t Host::Life::Finalize(EffectCameraObjectState&, std::uint32_t flag) {
    Require(flag == 1u, "effect camera finalization flag");
    h.finalized_ = true;
    return 1u;
}
void Host::Life::DestroyFrame(std::uint32_t frame) {
    h.RequireDevice(true);
    h.shared_->Destroy(frame);
}
std::uint8_t Host::Life::UpdateTransform(EffectCameraObjectState& state) {
    static_cast<void>(EffectCameraTransformUpdater::Update(state, h.transform));
    return 1u;
}
bool Host::Life::ContextReady(EffectCameraObjectState&) {
    Require(bool(h.read_parent_byte_), "effect camera parent readiness binding is missing");
    Require(bool(h.set_queued_), "effect camera parent queue binding is missing");
    return h.read_parent_byte_(88u) != 0u;
}
bool Host::Life::HasTargetObject(EffectCameraObjectState&) {
    h.RequireDevice();
    return h.shared_->Camera() != nullptr;
}
std::uint32_t Host::Life::TargetFrame(EffectCameraObjectState&) {
    h.RequireDevice();
    auto* camera = h.shared_->Camera();
    Require(camera && camera->getFrame(), "effect camera target camera frame is unavailable");
    for (const auto& [token, entry] : h.shared_->frames_)
        if (entry.frame == camera->getFrame()) return token;
    return h.shared_->AddFrame(camera->getFrame(), false);
}
std::uint32_t Host::Life::CloneHierarchy(std::uint32_t frame) {
    h.RequireDevice(true);
    h.owned_frames_.reserve(h.owned_frames_.size() + 1u);
    auto* clone = h.shared_->FrameObject(frame).cloneHierarchy();
    if (!clone) throw std::bad_alloc();
    try {
        // Start snapshots the presented pose before this tick's offsets.
        // A simultaneous hand-off can also restore a previous camera.
        const auto token = h.shared_->AddFrame(clone, true);
        // Native Stop restores immediately. Include only restores that
        // have already happened; another sibling may stop *after* Start.
        for(const auto& op:h.shared_->pending_)
            if(op.restore)ApplyCameraOperation(*clone,op);
        h.owned_frames_.push_back(token);
        return token;
    } catch (...) {
        clone->destroyHierarchy();
        throw;
    }
}
void Host::Life::ProcessEvent(EffectCameraObjectState&) {
    h.activation_ = ++h.shared_->next_activation_;
    h.SetQueued(true);
}
void Host::Life::TranslateFrame(std::uint32_t frame,
                               const std::array<std::uint32_t, 3>& position,
                               std::uint32_t mode) {
    // Camera updates share a target across nested dialogs. An absolute
    // camera started later replaces earlier offsets, even when traversal
    // visits its parent last. Offsets activated afterwards still compose.
    if (h.activation_ < h.shared_->base_activation_) return;
    h.transform.TranslateFrame(frame, position, mode);
}
void Host::Life::SetFrameIdentity(std::uint32_t frame) {
    h.transform.SetFrameIdentity(frame);
}
std::uint32_t Host::Life::ObjectTransform(std::uint32_t frame) {
    return h.transform.ObjectTransform(frame);
}
void Host::Life::ApplyTransform(std::uint32_t frame, std::uint32_t matrix,
                                std::uint32_t mode) {
    Require(mode == 0u, "effect camera target transform mode");
    auto* camera = h.shared_->Camera();
    Require(camera && camera->getFrame(), "effect camera target frame is unavailable");
    auto& target = h.shared_->Frame(frame);
    Require(target.frame == camera->getFrame(),
            "effect camera may only override the active device camera");
    // Pause restores a snapshot (running byte 6 is already cleared); that
    // is not a new base camera and must not filter subsequent translations.
    const bool running = h.state_ && (h.state_->words[1] & 0x00ff0000u);
    h.shared_->base_activation_ = running ? h.activation_ : 0;
    const auto value = h.shared_->Matrix(matrix);
    SharedState::Pending operation;
    operation.kind = SharedState::Pending::Kind::matrix;
    operation.matrix = value;
    operation.restore = !running;
    operation.combine = rw::COMBINEREPLACE;
    h.shared_->pending_.push_back(operation);
}
std::uint8_t Host::Life::UpdateFrameObjects(std::uint32_t frame) {
    const auto& record = h.shared_->Frame(frame);
    if (record.frame == h.shared_->Camera()->getFrame()) return 1u;
    record.frame->updateObjects();
    return 1u;
}

std::uint32_t Host::Transform::ReadWord(std::uint32_t address) {
    Require((address & 3u) == 0u, "unaligned effect camera word token");
    for (const auto& [token, frame] : h.shared_->frames_) {
        if (frame.frame && address == token + 4u)
            return h.shared_->Parent(token);
        if (!frame.frame || address < token + 16u ||
            address >= token + 16u + sizeof(rw::Matrix))
            continue;
        std::uint32_t value{};
        std::memcpy(&value,
                    reinterpret_cast<const char*>(&frame.frame->matrix) +
                        address - (token + 16u),
                    sizeof(value));
        return value;
    }
    for (const auto& [token, frame] : h.shared_->transforms_) {
        if (!frame || address < token ||
            address >= token + sizeof(rw::Matrix))
            continue;
        const auto& matrix = h.shared_->TransformMatrix(token);
        std::uint32_t value{};
        std::memcpy(&value,
                    reinterpret_cast<const char*>(&matrix) + address - token,
                    sizeof(value));
        return value;
    }
    throw std::logic_error("foreign effect camera frame word");
}
CameraVector3 Host::Transform::GetTargetPosition(const EffectCameraObjectState& state,
                                                 std::uint32_t offset) {
    Require(offset == 64u && state.words[3] == h.context_.effect &&
                &state == h.state_ && state.words[16] == h.target_name_token_,
            "effect camera target position owner/name token");
    if(h.live_target_reader_){const auto value=h.live_target_reader_(h.target_name_);if(value)return *value;}
    Require(h.shared_->bindings_.targets != nullptr,
            "effect camera named target resolver is not bound");
    const auto value = h.shared_->bindings_.targets->LivePosition(
        state.words[3], h.target_name_);
    Require(value.has_value(), "effect camera named target live position is unavailable");
    return *value;
}
CameraVector3 Host::Transform::GetTargetLookAt(const EffectCameraObjectState& state,
                                              std::uint32_t offset) {
    Require(offset == 64u && state.words[3] == h.context_.effect &&
                &state == h.state_ && state.words[16] == h.target_name_token_,
            "effect camera target look-at owner/name token");
    if(h.stored_target_reader_){const auto value=h.stored_target_reader_(h.target_name_);if(value)return *value;}
    Require(h.shared_->bindings_.targets != nullptr,
            "effect camera named target resolver is not bound");
    const auto value = h.shared_->bindings_.targets->StoredLookAt(
        state.words[3], h.target_name_);
    Require(value.has_value(), "effect camera named target stored look-at is unavailable");
    return *value;
}
std::uint32_t Host::Transform::ObjectTransform(std::uint32_t frame) {
    return h.shared_->Transform(frame);
}
float Host::Transform::ReadFloat(std::uint32_t address) {
    Require((address & 3u) == 0u, "unaligned effect camera float token");
    for (const auto& [token, matrix] : h.shared_->transforms_) {
        if (address < token || address >= token + sizeof(rw::Matrix)) continue;
        const auto& value = h.shared_->TransformMatrix(token);
        float result{};
        std::memcpy(&result, reinterpret_cast<const char*>(&value) + address - token,
                    sizeof(result));
        return result;
    }
    for (const auto& [token, entry] : h.shared_->frames_) {
        if (!entry.frame || address < token + 16u ||
            address >= token + 16u + sizeof(rw::Matrix)) continue;
        float result{};
        std::memcpy(&result, reinterpret_cast<const char*>(&entry.frame->matrix) +
                    address - (token + 16u), sizeof(result));
        return result;
    }
    throw std::logic_error("foreign effect camera float token");
}
void Host::Transform::SetupMatrix(CameraMatrixWords& output, std::uint32_t transform) {
    rw::Matrix inverse{};
    Require(rw::Matrix::invert(&inverse, &h.shared_->TransformMatrix(transform)),
            "effect camera target transform is not invertible");
    std::memcpy(output.data(), &inverse, sizeof(inverse));
}
void Host::Transform::MultiplyMatrix(CameraMatrixWords& output,
                                     std::uint32_t frame_matrix) {
    rw::Matrix left{}, result{};
    std::memcpy(&left, output.data(), sizeof(left));
    auto& right = h.shared_->Matrix(frame_matrix);
    rw::Matrix::mult(&result, &left, &right);
    std::memcpy(output.data(), &result, sizeof(result));
}
void Host::Transform::TransformPoint(CameraVector3& value,
                                     const CameraMatrixWords& words) {
    rw::Matrix matrix{};
    std::memcpy(&matrix, words.data(), sizeof(matrix));
    auto point = Vector(value);
    rw::V3d::transformPoints(&point, &point, 1, &matrix);
    value = {point.x, point.y, point.z};
}
void Host::Transform::TransformVector(CameraVector3& value,
                                     const CameraMatrixWords& words) {
    rw::Matrix matrix{};
    std::memcpy(&matrix, words.data(), sizeof(matrix));
    const auto input = Vector(value);
    const rw::V3d output{
        input.x * matrix.right.x + input.y * matrix.up.x + input.z * matrix.at.x,
        input.x * matrix.right.y + input.y * matrix.up.y + input.z * matrix.at.y,
        input.x * matrix.right.z + input.y * matrix.up.z + input.z * matrix.at.z};
    value = {output.x, output.y, output.z};
}
void Host::Transform::Normalize(CameraVector3& value) {
    auto vector = Vector(value);
    const auto normalized = rw::normalize(vector);
    vector = normalized;
    value = {vector.x, vector.y, vector.z};
}
void Host::Transform::UpdateMatrix(CameraMatrixWords& words) {
    rw::Matrix matrix{};
    std::memcpy(&matrix, words.data(), sizeof(matrix));
    matrix.update();
    std::memcpy(words.data(), &matrix, sizeof(matrix));
}
void Host::Transform::SetFrameIdentity(std::uint32_t frame) {
    auto& entry = h.shared_->Frame(frame);
    if (entry.frame == h.shared_->Camera()->getFrame()) {
        SharedState::Pending pending;
        pending.kind = SharedState::Pending::Kind::identity;
        h.shared_->pending_.push_back(pending);
    } else {
        entry.frame->matrix.setIdentity();
    }
}
void Host::Transform::ApplyMatrix(std::uint32_t frame,
                                  const CameraMatrixWords& words,
                                  std::uint32_t mode) {
    Require(mode == 0u, "effect camera frame matrix combine mode");
    rw::Matrix value{};
    std::memcpy(&value, words.data(), sizeof(value));
    auto& entry = h.shared_->Frame(frame);
    if (entry.frame == h.shared_->Camera()->getFrame()) {
        SharedState::Pending pending;
        pending.kind = SharedState::Pending::Kind::matrix;
        pending.matrix = value;
        pending.combine = rw::COMBINEREPLACE;
        h.shared_->pending_.push_back(pending);
    } else {
        entry.frame->transform(&value, rw::COMBINEREPLACE);
    }
}
std::uint32_t Host::Transform::UpdateFrameObjects(std::uint32_t frame) {
    auto& entry = h.shared_->Frame(frame);
    if (entry.frame == h.shared_->Camera()->getFrame()) return 1u;
    entry.frame->updateObjects();
    return 1u;
}
void Host::Transform::RotateFrame(std::uint32_t frame, const CameraVector3& axis,
                                  float degrees, std::uint32_t mode) {
    Require(mode == 0u || mode == 2u, "effect camera frame rotation mode");
    auto& entry = h.shared_->Frame(frame);
    const auto combine = mode == 0u ? rw::COMBINEREPLACE : rw::COMBINEPOSTCONCAT;
    if (entry.frame == h.shared_->Camera()->getFrame()) {
        SharedState::Pending pending;
        pending.kind = SharedState::Pending::Kind::rotate;
        pending.vector = Vector(axis);
        pending.angle = degrees;
        pending.combine = combine;
        h.shared_->pending_.push_back(pending);
    } else {
        const auto vector = Vector(axis);
        entry.frame->rotate(&vector, degrees, combine);
    }
}
void Host::Transform::TranslateFrame(std::uint32_t frame,
                                     const std::array<std::uint32_t, 3>& words,
                                     std::uint32_t mode) {
    Require(mode == 2u, "effect camera frame translation mode");
    const auto values = std::bit_cast<CameraVector3>(words);
    const auto vector = Vector(values);
    auto& entry = h.shared_->Frame(frame);
    if (entry.frame == h.shared_->Camera()->getFrame()) {
        SharedState::Pending pending;
        pending.kind = SharedState::Pending::Kind::translate;
        pending.vector = vector;
        pending.combine = rw::COMBINEPOSTCONCAT;
        h.shared_->pending_.push_back(pending);
    } else {
        entry.frame->translate(&vector, rw::COMBINEPOSTCONCAT);
    }
}

void Host::Properties::CalculateAngles(std::uint32_t address,
                                       EffectCameraObjectState& state,
                                       std::uint32_t offset) {
    Require(offset + 12u <= sizeof(state), "effect camera angle output offset");
    const auto matrix = h.shared_->Matrix(address);
    std::array<float, 11> basis{};
    std::memcpy(basis.data(), &matrix, sizeof(basis));
    CameraVector3 angles{};
    GameVectorMath::CalculateAngles(basis, angles, MathTables());
    std::memcpy(reinterpret_cast<std::uint8_t*>(&state) + offset, angles.data(),
                sizeof(angles));
}
void Host::Rotation::Normalize(CameraVector3& value) {
    GameVectorMath::Normalize(value, MathTables());
}
void Host::Rotation::UpdateMatrix(CameraMatrixWords& words) {
    h.transform.UpdateMatrix(words);
}
std::array<std::uint32_t, 3> Host::Rotation::CalculateAngles(
    const CameraMatrixWords& words) {
    std::array<float, 11> basis{};
    std::memcpy(basis.data(), words.data(), sizeof(basis));
    CameraVector3 angles{};
    GameVectorMath::CalculateAngles(basis, angles, MathTables());
    return std::bit_cast<std::array<std::uint32_t, 3>>(angles);
}
std::uint8_t Host::Rotation::ApplyAngles(
    EffectCameraObjectState& state,
    const std::array<std::uint32_t, 3>& angles, std::uint32_t mode) {
    return EffectCameraProperties::SetRotation(state, angles,
                                               static_cast<std::uint8_t>(mode),
                                               h.properties);
}
void Host::Constraints::UpdateTransform(EffectCameraObjectState& state) {
    static_cast<void>(EffectCameraTransformUpdater::Update(state, h.transform));
}
void Host::Constraints::Translate(std::uint32_t address,
                                  const CameraVector3& offset,
                                  std::uint32_t mode) {
    Require(mode == 2u, "effect camera constraint matrix translation mode");
    const auto vector = Vector(offset);
    h.shared_->Matrix(address).translate(&vector, rw::COMBINEPOSTCONCAT);
}
void Host::Constraints::Rotate(std::uint32_t address,
                               const CameraVector3& axis, float degrees,
                               std::uint32_t mode) {
    Require(mode == 2u, "effect camera constraint matrix rotation mode");
    const auto vector = Vector(axis);
    h.shared_->Matrix(address).rotate(&vector, degrees, rw::COMBINEPOSTCONCAT);
}
CameraVector3 Host::Constraints::MatrixTranslation(std::uint32_t address) {
    const auto& position = h.shared_->Matrix(address).pos;
    return {position.x, position.y, position.z};
}
std::uint32_t Host::Constraints::SetPosition(EffectCameraObjectState& state,
                                            const CameraVector3& position) {
    return EffectCameraRotationBasis::SetProperties(
        state, std::bit_cast<std::array<std::uint32_t, 3>>(position));
}

}  // namespace

struct LibrwEffectCameraObjectHostFactory::Impl {
    std::shared_ptr<SharedState> shared;
    explicit Impl(LibrwEffectCameraObjectCoreBindings bindings)
        : shared(std::make_shared<SharedState>(bindings)) {
        Require(bool(bindings.camera) && bool(bindings.context_current),
                "effect camera backend access callbacks are missing");
        Require(bindings.effect_system_token != 0u,
                "effect camera logical group token must be nonzero");
    }
};

#ifndef PAL4_EFFECT_CAMERA_PORTABLE_ONLY
LibrwEffectCameraObjectHostFactory::LibrwEffectCameraObjectHostFactory(
    LibrwEffectCameraObjectBindings bindings)
    : LibrwEffectCameraObjectHostFactory(LibrwEffectCameraObjectCoreBindings{
        bindings.device,[&device=bindings.device]{return device.camera();},
        [&device=bindings.device]{return device.contextCurrent();},bindings.dialog_token,
        bindings.effect_system_token,bindings.camera_object_count,bindings.targets,
        /*camera_changed=*/{}}) {}
#endif
LibrwEffectCameraObjectHostFactory::LibrwEffectCameraObjectHostFactory(
    LibrwEffectCameraObjectCoreBindings bindings)
    : impl_(std::make_unique<Impl>(std::move(bindings))) {}

LibrwEffectCameraObjectHostFactory::~LibrwEffectCameraObjectHostFactory() = default;
bool LibrwEffectCameraObjectHostFactory::CanRetire() const noexcept { return impl_->shared.use_count()==1; }

std::unique_ptr<portable::IEffectCameraObjectHost>
LibrwEffectCameraObjectHostFactory::Create(
    const std::size_t object_index, const std::string_view object_name,
    const BinaryXmlNode& configuration) {
    return CreateForDialog({impl_->shared->bindings_.dialog_token,impl_->shared->bindings_.effect_system_token},object_index,object_name,configuration);
}

std::unique_ptr<portable::IEffectCameraObjectHost>
LibrwEffectCameraObjectHostFactory::CreateForDialog(
    DialogContext context,const std::size_t object_index,
    const std::string_view object_name,const BinaryXmlNode& configuration) {
    if(!context.effect && !context.group)context={impl_->shared->bindings_.dialog_token,impl_->shared->bindings_.effect_system_token};
    Require(context.effect != 0u && context.group == impl_->shared->bindings_.effect_system_token,
            "effect camera Dialog/group identity is absent or foreign");
    // The object-list name is an instance ID, not the template class.
    const auto* attribute = configuration.FindAttribute("Attr_Class_Name");
    const auto* class_name = attribute ? std::get_if<std::string>(&attribute->value) : nullptr;
    Require(!object_name.empty() && class_name && *class_name == "CameraObject",
            "librw effect camera factory received a foreign object class");
    return std::make_unique<Host>(impl_->shared, object_index, object_name,
                                  configuration,context);
}

void LibrwEffectCameraObjectHostFactory::ApplyPendingCameraOverrides(
    portable::RenderDevice& device) {
    Require(&device == &impl_->shared->Device(),
            "effect camera factory used with a foreign render device");
    auto& native = impl_->shared->Device();
    if (impl_->shared->pending_.empty()) return;
    Require(impl_->shared->ContextCurrent() && native.resourceChangesAllowed(),
            "effect camera overrides require an idle current librw device");
    auto* camera = impl_->shared->Camera();
    Require(camera && camera->getFrame(), "effect camera override target is unavailable");
    for (auto& operation : impl_->shared->pending_) {
        ApplyCameraOperation(*camera->getFrame(), operation);
    }
    impl_->shared->pending_.clear();
    impl_->shared->base_activation_ = 0;
    if (impl_->shared->bindings_.camera_changed) impl_->shared->bindings_.camera_changed();
}

}  // namespace pal4::graphics
