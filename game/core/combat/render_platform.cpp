#include "core/combat/render_platform.h"
#include "core/mods/battle_port.h"
#include "core/combat/combat_actor_effect_owner.h"

#include "core/effects/effect_playback.h"

#include <stdexcept>
#include <utility>

namespace pal4::portable {

namespace {
template <typename... T>
bool AllBound(const T&... callbacks) {
    return (... && static_cast<bool>(callbacks));
}
}

void ValidateChapterCombatRenderHooks(const ChapterCombatRenderHooks& hooks) {
    if (!AllBound(hooks.elapsed,
                  hooks.apply_camera_effect, hooks.render_game_objects,
                  hooks.render_ui, hooks.render_console, hooks.render_debug,
                  hooks.sync_effect_attachments, hooks.update_timed_events,
                  hooks.update_actor_data, hooks.dispatch_system_update,
                  hooks.update_console_animation,
                  hooks.update_world_and_input, hooks.update_game_objects,
                  hooks.close_combat_ui, hooks.end_combat,
                  hooks.random_number, hooks.create_quick_end_iterator,
                  hooks.candidate_count, hooks.candidate_actor,
                  hooks.run_candidate_action, hooks.release_candidate,
                  hooks.dispatch_script_event))
        throw std::invalid_argument(
            "Combat render platform requires every live application hook");
}

ChapterCombatRenderPlatform::ChapterCombatRenderPlatform(
    RenderBackend& backend, CombatCameraProvider& camera,
    CombatSystemFrameState& state, EffectPlayback& effects,
    ChapterCombatRenderHooks hooks, std::uint32_t system_token,
    std::uint32_t quick_end_seed, ICombatSceneFrameWordSource& frame_source,
    ICombatArenaFrameProcessor& arena, ICombatSceneUpdateHost& update_host)
    : state_(state), effects_(effects), hooks_(std::move(hooks)) {
    ValidateChapterCombatRenderHooks(hooks_);
    scene_ = std::make_unique<CombatSceneRender>(
        backend, camera, *this,
        [this]() -> CombatWorldScene* { return start_ ? start_->WorldScene() : nullptr; },
        [this] { return state_.phase; },
        [this](RenderDevice& device) { hooks_.apply_camera_effect(device); });
    frame_ = std::make_unique<CombatRenderFrameOwner>(
        backend, camera, *scene_,
        [this] { scene_->PrepareFrameCamera(); },
        [this]() -> const Scene* {
            auto* world = start_ ? start_->WorldScene() : nullptr;
            return world ? &world->World() : nullptr;
        },
        [this] { return hooks_.elapsed(); });
    update_ = std::make_unique<CombatSceneUpdateOwner>(
        system_token, quick_end_seed, state_, *this, update_host);
    outer_frame_ = std::make_unique<CombatSceneFrameRuntime>(
        system_token, state_, frame_source, arena);
}

ChapterCombatRenderPlatform::~ChapterCombatRenderPlatform() = default;

void ChapterCombatRenderPlatform::BindActorEffects(CombatActorEffectOwner& owner) {
    if(actor_effects_)throw std::logic_error("Combat actor effects already bound");
    actor_effects_=&owner;
}
void ChapterCombatRenderPlatform::UnbindActorEffects(CombatActorEffectOwner& owner) {
    if(actor_effects_!=&owner)throw std::logic_error("foreign Combat actor effects");
    actor_effects_=nullptr;
}

CombatSceneRender& ChapterCombatRenderPlatform::SceneRenderer() noexcept {
    return *scene_;
}

CombatRenderFrameOwner& ChapterCombatRenderPlatform::FrameRenderer() noexcept {
    return *frame_;
}

ICombatSystemFrameUpdateServices&
ChapterCombatRenderPlatform::UpdateServices() noexcept {
    return *this;
}

CombatSceneUpdateOwner& ChapterCombatRenderPlatform::SceneUpdate() noexcept {
    return *update_;
}

CombatSceneFrameRuntime& ChapterCombatRenderPlatform::SceneFrame() noexcept {
    return *outer_frame_;
}

void ChapterCombatRenderPlatform::BindStart(CombatStartOwner& start) {
    if (start_ || start.WorldScene())
        throw std::logic_error("Combat Start binding requires an idle unbound owner");
    start_ = &start;
}

void ChapterCombatRenderPlatform::UnbindStart(CombatStartOwner& start) {
    if (start_ != &start || start.WorldScene())
        throw std::logic_error("Combat Start binding still owns a world or differs");
    start_ = nullptr;
}

bool ChapterCombatRenderPlatform::Inactive() { return state_.inactive != 0; }

void ChapterCombatRenderPlatform::World(std::uint32_t frame) {
    scene_->World(frame);
}

void ChapterCombatRenderPlatform::GameObject(std::uint32_t frame) {
    hooks_.render_game_objects(frame);
}

void ChapterCombatRenderPlatform::Actors(std::uint32_t frame) {
    scene_->Actors(frame);
}

void ChapterCombatRenderPlatform::Ui(std::uint32_t frame) {
    if (mods::battlePort && mods::battlePort->visible()) return;
    hooks_.render_ui(frame);
}

void ChapterCombatRenderPlatform::Console(std::uint32_t frame) {
    if (mods::battlePort && mods::battlePort->visible()) return;
    hooks_.render_console(frame);
}

void ChapterCombatRenderPlatform::Debug(std::uint32_t frame) {
    hooks_.render_debug(frame);
}

float ChapterCombatRenderPlatform::FrameScale() const { return hooks_.frame_scale ? hooks_.frame_scale() : 1.f; }

std::uint32_t ChapterCombatRenderPlatform::RandomNumber() {
    return hooks_.random_number();
}

std::uint32_t ChapterCombatRenderPlatform::CreateQuickEndIterator(
    std::uint32_t bucket) {
    return hooks_.create_quick_end_iterator(bucket);
}

std::int32_t ChapterCombatRenderPlatform::GetCandidateCount(
    std::uint32_t iterator) {
    return hooks_.candidate_count(iterator);
}

std::uint32_t ChapterCombatRenderPlatform::GetCandidateActor(
    std::uint32_t iterator) {
    return hooks_.candidate_actor(iterator);
}

void ChapterCombatRenderPlatform::RunCandidateAction(std::uint32_t actor) {
    hooks_.run_candidate_action(actor);
}

void ChapterCombatRenderPlatform::ReleaseCandidate(std::uint32_t iterator,
                                                    std::uint32_t flag) {
    hooks_.release_candidate(iterator, flag);
}

void ChapterCombatRenderPlatform::DispatchScriptEvent(std::string_view name,
                                                       std::uint32_t payload) {
    hooks_.dispatch_script_event(name, payload);
}

void ChapterCombatRenderPlatform::UpdateTimedEffects(float delta) {
    hooks_.update_timed_events(delta);
}

void ChapterCombatRenderPlatform::UpdateActorData(float delta) {
    hooks_.update_actor_data(delta);
}

void ChapterCombatRenderPlatform::DispatchSystemUpdate(float delta) {
    hooks_.dispatch_system_update(delta);
}

void ChapterCombatRenderPlatform::UpdateConsoleAnimation(float delta) {
    hooks_.update_console_animation(delta);
}

void ChapterCombatRenderPlatform::UpdateWorldAndInput(float delta) {
    hooks_.update_world_and_input(delta);
}

void ChapterCombatRenderPlatform::UpdateGameObject(float delta) {
    if(actor_effects_)actor_effects_->SyncAttachments();
    hooks_.sync_effect_attachments();
    hooks_.update_game_objects(delta);
}

void ChapterCombatRenderPlatform::CloseCombatUi(std::uint32_t object) {
    hooks_.close_combat_ui(object);
}

void ChapterCombatRenderPlatform::EndCombat(std::uint32_t object) {
    hooks_.end_combat(object);
}

} // namespace pal4::portable
