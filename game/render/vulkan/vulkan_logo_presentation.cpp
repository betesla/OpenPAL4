#include "vulkan_logo_presentation.h"

#include "core/objects/collection_camera_bootstrap.h"
#include "core/effects/effect_cylinder.h"
#include "core/effects/effect_document.h"
#include "core/effects/effect_particle.h"
#include "core/effects/effect_playback.h"
#include "core/effects/effect_texture.h"
#include "core/objects/game_camera.h"
#include "core/resources/game_path.h"
#include "core/session/gameplay_crt_random.h"
#include "core/resources/package.h"
#include "core/effects/render_backend.h"
#include "core/effects/scene_render_queue.h"
#include "ui/game/ui_world.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace pal4::vulkan {
using namespace pal4::portable;
namespace {
constexpr float logoAspect = 800.f / 600.f;

std::ifstream OpenEffects(const std::filesystem::path& gameData) {
    std::ifstream stream(ResolveOriginalPath(gameData / "effect.cpk"), std::ios::binary);
    if (!stream) throw std::runtime_error("Logo effect.cpk is unavailable");
    return stream;
}

void Accumulate(std::uint64_t& fingerprint, float value) {
    fingerprint = (fingerprint ^ std::bit_cast<std::uint32_t>(value)) * 1099511628211ull;
}
}

struct VulkanLogoPresentation::Impl {
    struct ParticleGraphics {
        Scene scene;
        std::unique_ptr<EffectRenderer> renderer;
    };

    RenderDevice& device;
    RenderBackend& backend;
    UiWorld world;
    GameCameraSystem camera{{5.f, 45000.f, .5f}};
    std::ifstream effectStream;
    PackageReader effectPackage;
    EffectDocuments documents;
    EffectTextures textures;
    GameplayCrtRandom random;
    ParticleCounts particleCounts;
    EffectObjectCounts objectCounts;
    EffectPlayback playback;
    EffectPlayback::Handle effect;
    Point3 effectPosition{};
    std::unique_ptr<SceneRenderer> opaque, transparent;
    std::vector<ParticleGraphics> particles;
    float seconds{};
    FrameStats stats;

    Impl(const std::filesystem::path& gameData, RenderBackend& backend, const UiReader& read, bool deferEffect)
        : device(backend.device()), backend(backend), world(ReadUiWorld("ZJM", read, true)),
          effectStream(OpenEffects(gameData)), effectPackage(effectStream),
          documents([this](std::string_view member) { return ReadEffect(member); }),
          textures([this](std::string_view member) { return ReadEffect(member); }),
          playback([this](std::string_view name) { return ReadEffectPlan(*documents.Load(name)); },
                   textures, random, particleCounts, objectCounts),
          opaque(backend.createScene()) {
        using Camera = pal4::CollectionCameraBootstrap;
        camera.SetCollision(false);
        camera.SetParameters(0,
            {std::bit_cast<float>(Camera::kLookAtBits[0]), std::bit_cast<float>(Camera::kLookAtBits[1]),
             std::bit_cast<float>(Camera::kLookAtBits[2])},
            {std::bit_cast<float>(Camera::kFirstAngleBits), std::bit_cast<float>(Camera::kSecondAngleBits), 0.f},
            std::bit_cast<float>(Camera::kDistanceBits));
        camera.Update(0.f, world.world);
        if (!opaque) throw std::logic_error("Logo world renderer is unavailable");
        opaque->Build(world.world);
        if (world.transparent) {
            transparent = backend.createScene();
            if (!transparent) throw std::logic_error("Logo transparent renderer is unavailable");
            transparent->Build(*world.transparent);
        }

        if (!deferEffect) {
            StartEffect({16, 209, -70});
            SetEffectScale({1.2f, 1.2f, 1.2f});
        }
    }

    LogoEffectHandle StartEffect(const std::array<float,3>& position) {
        if (playback.Contains(effect)) throw std::logic_error("Logo effect is already active");
        const auto issue = playback.SupportIssue("ZJM");
        if (!issue.empty()) throw std::runtime_error("Logo ZJM effect: " + issue);
        effect = playback.Create("ZJM", -1, false);
        effectPosition = {position[0], position[1], position[2]};
        playback.SetTransform(effect, effectPosition, {0, 0, 0}, {1, 1, 1});
        if (!playback.BeginWaiting(effect)) throw std::logic_error("Logo ZJM effect failed to start");
        const auto& sequence = playback.Dialog(effect)->Sequence();
        particles.resize(sequence.ObjectCount());
        for (std::size_t index = 0; index < particles.size(); ++index) {
            if (sequence.IsDummy(index)) continue;
            const auto* particle = sequence.Particle(index);
            if (!particle) throw std::logic_error("Logo ZJM visual requires a particle renderer");
            auto& graphic = particles[index];
            graphic.scene = CreateParticleScene(*particle);
            graphic.renderer = backend.createEffect();
            if (!graphic.renderer) throw std::logic_error("Logo particle renderer is unavailable");
            graphic.renderer->Build(graphic.scene.textures);
        }
        return {effect.id, effect.system};
    }

    void SetEffectScale(const std::array<float,3>& scale) {
        playback.SetTransform(effect, effectPosition, {0, 0, 0}, {scale[0], scale[1], scale[2]});
    }

    void StopEffect() {
        if (playback.Contains(effect)) playback.Release(effect);
        particles.clear();
    }

    std::optional<std::vector<std::uint8_t>> ReadEffect(std::string_view member) {
        if (!effectPackage.Find(member)) return {};
        return effectPackage.Read(member);
    }

    void PrepareFrame() {
        auto pose = camera.RenderPose(logoAspect);
        std::string error;
        if (!device.setCamera(pose, error))
            throw std::runtime_error("Logo camera: " + error);
    }

    void Advance(float elapsed) {
        if (!std::isfinite(elapsed) || elapsed < 0.f)
            throw std::invalid_argument("Logo frame delta is invalid");
        seconds += elapsed;
        playback.Advance(elapsed);
    }

    void Render(RenderLayer layer) {
        stats = {};
        const auto* dialog = playback.Dialog(effect);
        if (!dialog) throw std::logic_error("Logo ZJM loop retired unexpectedly");

        const auto appearance = world.world_animations
            ? world.world_animations->Evaluate(world.world, seconds) : std::vector<DrawAppearance>{};
        ObserveUv(world.world, appearance);
        SceneRenderOptions options;
        options.culling = SceneCulling::clockwise;
        if (layer == RenderLayer::all) {
            opaque->Render(appearance, options);
        }

        const auto matrix = camera.Matrix(logoAspect);
        const auto eye = camera.Pose().eye;
        const auto& sequence = dialog->Sequence();
        for (std::size_t index = 0; layer != RenderLayer::clouds && index < particles.size(); ++index) {
            auto& graphic = particles[index];
            if (!graphic.renderer || !dialog->RenderAllowed(index, eye)) continue;
            ++stats.particleObjects;
            const auto& particle = *sequence.Particle(index);
            UpdateParticleScene(graphic.scene, particle, matrix);
            if (!particle.Visible()) continue;
            stats.visibleParticles += graphic.scene.draws.front().count / 6u;
            for (std::size_t i = 0; i < graphic.scene.draws.front().count; ++i) {
                const auto& vertex = graphic.scene.vertices[i];
                for (float value : vertex.position) Accumulate(stats.particleFingerprint, value);
                for (float value : vertex.color) Accumulate(stats.particleFingerprint, value);
            }
            if (particle.SourceBlend() != 5 || (particle.DestinationBlend() != 2 && particle.DestinationBlend() != 6))
                throw std::logic_error("Logo particle blend is unsupported");
            EffectRenderState state;
            state.destination = particle.DestinationBlend() == 2
                ? EffectBlendFactor::one : EffectBlendFactor::inverse_source_alpha;
            stats.particleTriangles += graphic.renderer->Render(graphic.scene.vertices, graphic.scene.draws, IdentityEffectMatrix(), state);
        }

        if (!transparent || layer == RenderLayer::particles) return;
        const auto& clouds = *world.transparent;
        auto cloudAppearance = world.transparent_animations
            ? world.transparent_animations->Evaluate(clouds, seconds) : std::vector<DrawAppearance>{};
        ObserveUv(clouds, cloudAppearance);
        if (clouds.atomic_centers.size() != clouds.draws.size())
            throw std::logic_error("Logo cloud atomic centers are missing");
        if (cloudAppearance.empty()) {
            cloudAppearance.resize(clouds.draws.size());
            for (std::size_t index = 0; index < clouds.draws.size(); ++index) {
                cloudAppearance[index].visible = true;
                std::copy_n(clouds.draws[index].color, 4, cloudAppearance[index].color.begin());
            }
        }
        for (std::size_t index = 0; index < clouds.draws.size(); ++index) {
            const auto& center = clouds.atomic_centers[index];
            const float dx = center[0] - eye[0], dy = center[1] - eye[1], dz = center[2] - eye[2];
            cloudAppearance[index].sort_distance = dx * dx + dy * dy + dz * dz;
        }
        options.alpha_cutoff = 0.f;
        // ZJM_trans's flattened cloud quads have the opposite front winding
        // to the title BSP. Keep back-face culling, using their actual winding.
        options.culling = SceneCulling::counter_clockwise;
        SceneRenderQueue cloudQueue;
        options.alpha_queue = &cloudQueue;
        transparent->Render(cloudAppearance, options);
        cloudQueue.Flush();
    }

    void ObserveUv(const Scene& scene, std::span<const DrawAppearance> appearance) {
        for (std::size_t index = 0; index < appearance.size(); ++index) {
            const auto& names = scene.draws[index].uv_animations;
            if (std::any_of(names.begin(), names.end(), [](const auto& name) { return !name.empty(); }))
                ++stats.animatedMaterials;
            if (appearance[index].uv[0] != kIdentityUv || appearance[index].uv[1] != kIdentityUv)
                ++stats.transformedMaterials;
            for (const auto& channel : appearance[index].uv)
                for (float value : channel) Accumulate(stats.uvFingerprint, value);
        }
    }
};

VulkanLogoPresentation::VulkanLogoPresentation(std::filesystem::path gameData, RenderBackend& backend,
                                               UiReader read)
    : VulkanLogoPresentation(std::move(gameData), backend, std::move(read), false) {}
VulkanLogoPresentation::VulkanLogoPresentation(std::filesystem::path gameData, RenderBackend& backend,
                                               UiReader read, bool deferEffect)
    : impl_(std::make_unique<Impl>(gameData, backend, read, deferEffect)) {}
VulkanLogoPresentation::~VulkanLogoPresentation() = default;
void VulkanLogoPresentation::PrepareFrame() { impl_->PrepareFrame(); }
void VulkanLogoPresentation::Draw(float elapsed) { Advance(elapsed); Render(); }
void VulkanLogoPresentation::Advance(float elapsed) { impl_->Advance(elapsed); }
void VulkanLogoPresentation::Render(RenderLayer layer) { impl_->Render(layer); }
LogoEffectHandle VulkanLogoPresentation::StartEffect(const std::array<float,3>& position) { return impl_->StartEffect(position); }
void VulkanLogoPresentation::SetEffectScale(const std::array<float,3>& scale) { impl_->SetEffectScale(scale); }
void VulkanLogoPresentation::StopEffect() { impl_->StopEffect(); }
bool VulkanLogoPresentation::EffectActive() const { return impl_->playback.Contains(impl_->effect); }
VulkanLogoPresentation::FrameStats VulkanLogoPresentation::LastFrameStats() const { return impl_->stats; }
}
