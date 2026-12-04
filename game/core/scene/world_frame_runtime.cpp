#include "core/scene/world_frame_runtime.h"

#include "core/session/game_session.h"
#include "core/scene/game_scene_renderer.h"
#include "core/scene/world_frame_phases.h"
#include "core/effects/world_uv_animation.h"

#include <exception>
#include <limits>
#include <stdexcept>
#include <string>

namespace pal4::portable {
namespace {
constexpr std::uint32_t kFogToken = 0xffff0000u;
constexpr std::uint32_t kPlayerManager = 0xfffe0001u;
constexpr std::uint32_t kNpcManager = 0xfffe0002u;
constexpr std::uint32_t kMonsterManager = 0xfffe0003u;
constexpr std::uint32_t kEffectManager = 0xfffe0004u;
constexpr std::uint32_t kGobManager = 0xfffe0005u;
constexpr std::uint32_t kArenaSkillManager = 0xfffe0006u;
}
ChapterWorldFrameRuntime::ChapterWorldFrameRuntime(
    ChapterHost& host, std::uint32_t arena, std::uint32_t camera,
    const Matrix& view_projection)
    : host_(host), view_projection_(view_projection), arena_(arena), camera_(camera) {
    if (!arena || !camera || arena > std::numeric_limits<std::uint32_t>::max()-504u ||
        arena + 504u == kFogToken || arena + 504u == kFogToken+8u)
        throw std::invalid_argument("invalid chapter world frame identities");
}

void ChapterWorldFrameRuntime::ValidateFrameOwners(
    std::uint32_t arena, std::uint32_t camera, const GameCameraSystem& owner) const {
    if (arena != arena_ || camera != camera_ || !host_.arena || !host_.scene_uv ||
        !host_.scene_renderer || !host_.game_camera || host_.game_camera.get() != &owner)
        throw std::logic_error("chapter world frame owners are unavailable or foreign");
}

void ChapterWorldFrameRuntime::ProcessFrame(std::uint32_t arena, std::uint32_t camera) {
    if (processing_ || !host_.game_camera)
        throw std::logic_error("chapter world frame is reentrant or has no camera");
    ValidateFrameOwners(arena, camera, *host_.game_camera);
    ChapterWorldFramePhases phases(host_, view_projection_, camera_);
    phases_ = &phases;
    processing_ = true;
    state_applied_ = world_drawn_ = scene_pass_ = false;
    try {
        GameWorldFrameProcessor::Process(arena_, camera_, *this);
        processing_ = false;
        phases_ = nullptr;
    } catch (...) {
        const auto failure = std::current_exception();
        std::exception_ptr cleanup;
        if (world_drawn_ && !scene_pass_) {
            try { host_.scene_renderer->DrawScenePass(); } catch (...) { cleanup = std::current_exception(); }
        }
        if (state_applied_) {
            try { host_.scene_renderer->ClearSceneRenderState(); } catch (...) { if (!cleanup) cleanup = std::current_exception(); }
        }
        processing_ = false;
        phases_ = nullptr;
        if (cleanup) {
            try { std::rethrow_exception(cleanup); }
            catch (...) { std::throw_with_nested(std::runtime_error("chapter world frame cleanup failed")); }
        }
        std::rethrow_exception(failure);
    }
}

std::uint32_t ChapterWorldFrameRuntime::ReadWord(std::uint32_t address) {
    if (!processing_) throw std::logic_error("world frame read outside dispatch");
    const auto& fog = host_.scene_renderer->SceneFogConfig();
    if (address == arena_+504u) return fog ? kFogToken : 0u;
    if (fog && address == kFogToken+8u) return fog->word8;
    throw std::out_of_range("foreign chapter world frame word");
}

std::uint8_t ChapterWorldFrameRuntime::ReadByte(std::uint32_t address) {
    if (!processing_) throw std::logic_error("world frame read outside dispatch");
    const auto& fog = host_.scene_renderer->SceneFogConfig();
    if (fog && address == kFogToken+1u) return fog->enabled;
    throw std::out_of_range("foreign chapter world frame byte");
}

std::uint32_t ChapterWorldFrameRuntime::Call(GameWorldFrameOperation op,
    std::uint32_t first, std::uint32_t second) {
    if (!processing_) throw std::logic_error("world frame operation outside dispatch");
    using Op = GameWorldFrameOperation;
    if (op == Op::ProcessPlayerRelatedData) {
        if (first != kPlayerManager || second != camera_ || !host_.damage_feedback)
            throw std::logic_error("chapter player animation queue owner is unavailable");
        host_.damage_feedback->RenderScenePlayers(camera_);
        return 0;
    }
    if (op == Op::GetPalObjectManager) {
        if (first != camera_ || second || !host_.pal_object_owner)
            throw std::logic_error("chapter PalObject owner is unavailable");
        return host_.pal_object_owner->Identity();
    }
    if (op == Op::RenderPalObjects) {
        if (!host_.pal_object_owner || first != host_.pal_object_owner->Identity() || second != camera_)
            throw std::invalid_argument("foreign chapter PalObject owner");
        host_.pal_object_owner->Render(camera_);
        return 0;
    }
    if (op == Op::GetPetManager) {
        if (first || second || !host_.pet_owner)
            throw std::logic_error("chapter pet owner is unavailable");
        return host_.pet_owner->Identity();
    }
    if (op == Op::ProcessPetObjects) {
        if (!host_.pet_owner || first != host_.pet_owner->Identity() || second != camera_)
            throw std::invalid_argument("foreign chapter pet owner");
        host_.pet_owner->Render(camera_);
        return 0;
    }
    if (op == Op::GetArenaSkillManager) {
        if (first != camera_ || second || !host_.arena_skill_state)
            throw std::logic_error("chapter arena skill owner is unavailable");
        return kArenaSkillManager;
    }
    if (op == Op::RenderArenaSkills) {
        if (first != kArenaSkillManager || second != camera_ || !host_.arena_skill_state)
            throw std::invalid_argument("foreign chapter arena skill owner");
        (void)host_.arena_skill_state->VisitObjects([this](auto&, std::uint32_t record) -> std::uint32_t {
            const auto actor=host_.arena_skill_state->ActorForRecord(record);
            if(actor && (!host_.scene_renderer || !host_.scene_renderer->HasDynamicWorldActor(*actor)))
                throw std::logic_error("chapter arena skill actor world owner is unavailable");
            // The registered actor is submitted by the world pass exactly once.
            return 1u;
        });
        return 0;
    }
    if (op == Op::GetGameObjectManager) {
        if (first != camera_ || second || !host_.scene_objects)
            throw std::logic_error("chapter game object manager is unavailable");
        return kGobManager;
    }
    if (op == Op::RenderGameObjects) {
        if (!phases_ || first != kGobManager || second != camera_ || !host_.scene_objects)
            throw std::invalid_argument("foreign chapter game object manager");
        phases_->RenderGameObjects(camera_);
        return 0;
    }
    if (op == Op::GetEffectManager) {
        if (first != camera_ || second || !host_.effect_playback)
            throw std::logic_error("chapter scene effect owner is unavailable");
        return kEffectManager;
    }
    if (op == Op::ProcessEffects) {
        if (first != kEffectManager || second != camera_ || !host_.effect_playback)
            throw std::invalid_argument("foreign chapter scene effect owner");
        host_.effect_preview_triangles = host_.scene_renderer->DrawEffects(
            *host_.effect_playback, view_projection_, host_.game_camera->Pose().eye);
        return 0;
    }
    if (op == Op::GetPlayerManager || op == Op::GetNpcManager || op == Op::GetMonsterManager) {
        if (first != camera_ || second) throw std::invalid_argument("foreign chapter manager camera");
        if (op == Op::GetPlayerManager) return kPlayerManager;
        if (op == Op::GetNpcManager) return kNpcManager;
        return kMonsterManager;
    }
    if (op == Op::ProcessPlayerUpdates || op == Op::UpdateAndRenderPlayers ||
        op == Op::ProcessNpcAlternative || op == Op::ProcessNpcObjects ||
        op == Op::ProcessMonsterObjects) {
        const auto expected = (op == Op::ProcessPlayerUpdates || op == Op::UpdateAndRenderPlayers)
            ? kPlayerManager : (op == Op::ProcessMonsterObjects ? kMonsterManager : kNpcManager);
        if (!phases_ || first != expected || second != camera_)
            throw std::invalid_argument("foreign chapter scene manager phase");
        if (op == Op::ProcessPlayerUpdates) phases_->PlayerCameraPass(camera_);
        else if (op == Op::UpdateAndRenderPlayers) phases_->RenderPlayers(camera_);
        else if (op == Op::ProcessNpcAlternative) phases_->NpcCameraPass(camera_);
        else if (op == Op::ProcessNpcObjects) phases_->RenderNpcs(camera_);
        else phases_->RenderMonsters(camera_);
        return 0;
    }
    if (op == Op::BeginFrame || op == Op::EndFrame) {
        if (first != arena_ || second) throw std::invalid_argument("foreign world state owner");
        if (op == Op::BeginFrame) {
            state_applied_ = true; host_.scene_renderer->ApplySceneRenderState();
        } else {
            host_.scene_renderer->ClearSceneRenderState(); state_applied_ = false;
            phases_->SetShadowStage(ChapterShadowStage::after_scene);
        }
        return 0;
    }
    if (op == Op::RenderWorld || op == Op::ProcessScenePass) {
        if (first != arena_ || second != camera_)
            throw std::invalid_argument("foreign world or camera identity");
        if (op == Op::RenderWorld) {
            if (!host_.scene_uv->ReadyForRender()) return 0;
            host_.scene_renderer->DrawWorld(); world_drawn_ = true; return 1;
        }
        host_.scene_renderer->DrawScenePass(); scene_pass_ = true; return 0;
    }
    const char* missing = "unknown";
    throw std::logic_error(std::string("chapter world frame missing ") + missing);
}
} // namespace pal4::portable
