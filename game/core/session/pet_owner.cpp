#include "core/session/pet_owner.h"

#include "core/effects/pet_manager.h"
#include "core/effects/pet_manager_movement_updater.h"
#include "core/characters/actor_playback.h"
#include "core/characters/borrowed_actor_base_members.h"
#include "core/characters/player.h"
#include "core/objects/object_memory.h"
#include "core/scene/arena_source.h"
#include "core/scene/game_scene_renderer.h"
#include "core/scene/world.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <stdexcept>

namespace pal4::portable {
struct ChapterPetOwner::Impl final : PetManagerRuntimeStub, IPetManagerMovementRuntime {
    static constexpr std::string_view directory = "gamedata\\PALActor\\339\\";
    static constexpr std::uint32_t world_actor = 0x6f339000u;
    ObjectMemory memory;
    std::array<std::uint32_t, PetManager::kObjectBytes/4> image{};
    std::array<std::uint32_t, 0x1f4u/4u> source_image{};
    BaseObjectState base{};
    std::uint32_t token{};
    std::uint32_t source_token{}, mode{};
    BorrowedActorBaseMembers members;
    ChapterSceneRenderer* renderer{};
    std::unique_ptr<Actor> actor;
    std::unique_ptr<ActorPlayback> playback;
    std::string animation;
    PetMovementScratch scratch;
    bool live{}, rendering{};

    Impl() : members(memory, [this](BaseObjectState& value) {
        if (&value != &base) throw std::invalid_argument("foreign pet base object");
        return token;
    }) {
        token = memory.MapBorrowed(image);
        try {
            source_token = memory.MapBorrowed(source_image);
            (void)PetManager::Construct(token, *this);
            live = true;
        } catch (...) {
            if (source_token) memory.UnmapBorrowed(source_token);
            memory.UnmapBorrowed(token);
            throw;
        }
    }
    ~Impl() override {
        if (live) { try { Close(); } catch (...) { std::terminate(); } }
    }
    void BaseConstruct(std::uint32_t object) override {
        Require(object);
        (void)members.Construct(base, token);
        std::copy(base.words.begin(), base.words.end(), image.begin());
    }
    void BaseDestroy(std::uint32_t object) override {
        Require(object);
        std::copy_n(image.begin(), base.words.size(), base.words.begin());
        members.Destroy(base);
    }
    std::uint32_t ReadDword(std::uint32_t address) override { return memory.ReadDword(address); }
    void WriteDword(std::uint32_t address, std::uint32_t value) override { memory.WriteDword(address, value); }
    std::uint32_t UpdateGameObject(std::uint32_t object, std::uint32_t) override {
        Require(object);
        // The world pass draws the registered actor; this callback must not submit it twice.
        if (!renderer || !renderer->HasDynamicWorldActor(world_actor) || !playback)
            throw std::logic_error("active chapter pet is not attached to the world");
        return 1u;
    }
    double GetDoubleProperty(std::uint32_t source) override {
        if (source != source_token) throw std::invalid_argument("foreign pet source");
        return static_cast<double>(std::bit_cast<float>(ReadDword(source + 0xdcu))) * 2.0;
    }
    void SetPetPosition(std::uint32_t object, const PetVector3& value, std::uint32_t) override {
        SetPosition(object, value);
    }
    std::uint32_t SetPetFacing(std::uint32_t object, std::uint32_t facing, std::uint32_t flags) override {
        SetFacingTarget(object, {std::bit_cast<float>(ReadDword(facing)),
            std::bit_cast<float>(ReadDword(facing + 4u)), std::bit_cast<float>(ReadDword(facing + 8u))}, flags);
        return 0u;
    }
    std::uint32_t ActorControl() override { return 1u; }
    std::uint32_t ActorMode(std::uint32_t) override { return mode; }
    double Magnitude(const PetVector3& v) override { return std::hypot(v.x, v.y, v.z); }
    void ClampDirection(PetVector3& v) override {
        const auto length = Magnitude(v);
        if (length > 0) {
            v = {static_cast<float>(v.x / length), static_cast<float>(v.y / length),
                 static_cast<float>(v.z / length)};
        }
    }
    double NormalizeFloatRange(float dot) override {
        return std::acos(std::clamp(static_cast<double>(dot), -1.0, 1.0));
    }
    void SetFacingTarget(std::uint32_t object, const PetVector3& value, std::uint32_t) override {
        Require(object);
        image[0xa0u/4] = std::bit_cast<std::uint32_t>(value.x);
        image[0xa4u/4] = std::bit_cast<std::uint32_t>(value.y);
        image[0xa8u/4] = std::bit_cast<std::uint32_t>(value.z);
    }
    void SetPosition(std::uint32_t object, const PetVector3& value) override {
        Require(object);
        image[0xacu/4] = std::bit_cast<std::uint32_t>(value.x);
        image[0xb0u/4] = std::bit_cast<std::uint32_t>(value.y);
        image[0xb4u/4] = std::bit_cast<std::uint32_t>(value.z);
    }
    std::string_view AnimationName(std::uint32_t) override { return animation; }
    int CompareNames(std::string_view a, std::string_view b) override { return a.compare(b); }
    std::uint32_t SelectAnimation(std::uint32_t, std::string_view action) override {
        if (!playback || !playback->Select(action))
            throw std::runtime_error("missing original pet animation");
        playback->SetRestart(true);
        animation = action;
        return 1u;
    }
    auto Transform() const {
        const Point3 position{std::bit_cast<float>(image[0xacu/4]),
            std::bit_cast<float>(image[0xb0u/4]), std::bit_cast<float>(image[0xb4u/4])};
        return InstanceMatrix(position, std::bit_cast<float>(image[0xa4u/4]));
    }
    void Attach(ArenaSource& assets, ChapterSceneRenderer& scene) {
        if (!actor) actor = std::make_unique<Actor>(assets.ReadOriginalActorResource(directory, "339", {}, true));
        (void)PetManager::InitializePetData(token, source_token, *this);
        scene.AddDynamicWorldActor(world_actor, *actor, Transform());
        renderer = &scene;
        try {
            playback = std::make_unique<ActorPlayback>(*actor,"339",[&assets](std::string_view member) {
                if (!member.starts_with("339\\")) throw std::logic_error("foreign pet animation member");
                return assets.ReadObjectMember(directory, member.substr(4));
            },ActorMessageCallback{},false,ActorClipLoader{},scene.DynamicWorldActorAnimationConsumer(world_actor));
            SelectAnimation(token + 0x170u, "C01");
            image[0x1f0u/4] = 1u;
        } catch (...) {
            Detach();
            throw;
        }
    }
    void Detach() {
        playback.reset();
        if (renderer) renderer->RemoveDynamicWorldActor(world_actor);
        renderer = nullptr;
        animation.clear();
        image[0x1f0u/4] = 0u;
        image[0x658u/4] = 0u;
    }
    void Update(ArenaSource& assets, ChapterSceneRenderer& scene, const PlayerRoster& players,
                std::uint32_t control_mode, bool control_active, float elapsed) {
        if (!image[0x654u/4] || !control_active || !players.Prepared() || players.Leader() != 0u ||
            !players.Slots()[0].active || !players.Resource(0)) {
            if (renderer) Detach();
            return;
        }
        if (renderer && renderer != &scene)
            throw std::logic_error("pet must detach before its world changes");
        const auto words = players.ResourceWords(0);
        if (words.size() <= 0xecu/4u) throw std::logic_error("pet source bounds are absent");
        // Only the two original bounds fields come from the resource prefix;
        // the active flag and transform belong to the live Player slot.
        source_image[0xdcu/4u] = words[0xdcu/4u];
        source_image[0xecu/4u] = words[0xecu/4u];
        const auto& player = players.Slots()[0];
        for (unsigned i = 0; i < 3; ++i) {
            source_image[0xa0u/4+i] = std::bit_cast<std::uint32_t>(player.rotation[i]);
            source_image[0xacu/4+i] = std::bit_cast<std::uint32_t>(player.position[i]);
        }
        source_image[0x1f0u/4] = 1u;
        mode = control_mode;
        if (!renderer) Attach(assets, scene);
        playback->Advance(elapsed);
        (void)PetManagerMovementUpdater::Update(token, elapsed, scratch, *this);
        scene.SetDynamicWorldActorTransform(world_actor, Transform());
    }
    void Require(std::uint32_t object) const {
        if (!token || object != token) throw std::invalid_argument("foreign chapter pet owner");
    }
    void RequireLive() const { if (!live) throw std::logic_error("chapter pet owner is retired"); }
    void Close() {
        if (!live) return;
        if (rendering) throw std::logic_error("chapter pet frame is active");
        Detach();
        PetManager::Destroy(token, *this);
        memory.UnmapBorrowed(source_token);
        memory.UnmapBorrowed(token);
        token = 0; live = false;
    }
};
ChapterPetOwner::ChapterPetOwner() : impl_(std::make_unique<Impl>()) {}
ChapterPetOwner::~ChapterPetOwner() = default;
std::uint32_t ChapterPetOwner::Identity() const { impl_->RequireLive(); return impl_->token; }
bool ChapterPetOwner::Enabled() const { impl_->RequireLive(); return impl_->image[0x654/4] != 0; }
bool ChapterPetOwner::Attached() const { impl_->RequireLive(); return impl_->renderer != nullptr; }
void ChapterPetOwner::SetEnabled(bool enabled) {
    impl_->RequireLive();
    impl_->Detach();
    impl_->image[0x654u/4] = enabled ? 1u : 0u;
}
void ChapterPetOwner::Detach() { impl_->RequireLive(); impl_->Detach(); }
void ChapterPetOwner::Update(ArenaSource& source, ChapterSceneRenderer& renderer,
    const PlayerRoster& players, std::uint32_t mode, bool control_active, float elapsed) {
    impl_->RequireLive();
    impl_->Update(source, renderer, players, mode, control_active, elapsed);
}
void ChapterPetOwner::InitializeStoredData() {
    impl_->RequireLive();
    if (impl_->rendering) throw std::logic_error("pet frame is active");
    (void)PetManager::InitializeStoredPetData(impl_->token, *impl_);
}
void ChapterPetOwner::Render(std::uint32_t camera) {
    impl_->RequireLive();
    if (!camera || impl_->rendering) throw std::logic_error("invalid or reentrant pet frame");
    struct Guard { bool& active; explicit Guard(bool& v):active(v){active=true;} ~Guard(){active=false;} } guard(impl_->rendering);
    (void)PetManager::ConditionalUpdate(impl_->token, camera, *impl_);
}
void ChapterPetOwner::Close() { impl_->Close(); }
} // namespace pal4::portable
