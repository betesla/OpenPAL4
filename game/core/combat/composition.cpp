#include "core/combat/composition.h"

#include "core/combat/combat_scene_coordinator.h"
#include "core/combat/combat_scene_frame.h"
#include "core/combat/combat_scene_update.h"
#include "core/combat/combat_system_render.h"
#include "core/combat/combat_system_session.h"
#include "core/combat/combat_system_start.h"
#include "core/combat/handoff.h"
#include "core/combat/runtime.h"
#include "core/combat/scripts.h"
#include "core/combat/combat_runtime_owner.h"

#include <limits>
#include <exception>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
struct ChapterCombatComposition::Impl final {
    IChapterStateHost& state_host;
    ChapterStateRegistry states;
    std::shared_ptr<IChapterState> initial_state;
    std::shared_ptr<ChapterCombatState> combat_state;
    CombatStateOwnerGeneration generation{};
    ResolveArenaPath resolve_arena_path;
    SetCombatProperty110 set_combat_property_110;
    std::unique_ptr<ChapterCombatRuntime> requests;
    std::unique_ptr<ChapterCombatHandoff> handoff;
    std::unique_ptr<CombatRuntimeOwner> combat;
    ChapterCombatScripts* scripts{};
    bool shutdown{};

    Impl(IChapterStateHost& host,
         std::shared_ptr<IChapterState> scene_state,
         ResolveArenaPath arena_resolver,
         SetCombatProperty110 property_writer)
        : state_host(host), states(host), initial_state(std::move(scene_state)),
          resolve_arena_path(std::move(arena_resolver)),
          set_combat_property_110(std::move(property_writer)) {
        if (!initial_state || initial_state->Id() == 3u ||
            initial_state->Id() >= 13u)
            throw std::invalid_argument("Combat composition requires a registered non-Combat chapter state");
        if (!resolve_arena_path || !set_combat_property_110)
            throw std::invalid_argument("Combat composition requires real floor and property owners");

        (void)states.Register(initial_state);
        combat_state = std::make_shared<ChapterCombatState>(states, state_host);
        generation = states.Register(combat_state);

        requests = std::make_unique<ChapterCombatRuntime>(
            [this]() -> std::optional<std::int32_t> {
                const auto state = states.CurrentStateId();
                if (!state) return std::nullopt;
                if (*state > static_cast<std::uint32_t>(
                                 std::numeric_limits<std::int32_t>::max()))
                    throw std::overflow_error("chapter state ID exceeds Combat request range");
                return static_cast<std::int32_t>(*state);
            },
            [this](std::string_view arena) {
                return resolve_arena_path(arena);
            },
            [this](std::uint32_t value) {
                set_combat_property_110(value);
            },
            [this](std::uint32_t state, std::uint32_t request_handle) {
                if (!combat_state->IsRegisteredCombatOwner(generation, state))
                    throw std::logic_error("registered Combat state has no bound runtime owner");
                combat_state->ValidateRegisteredCombatOwner(generation, state);
                if (!states.Transition(state, request_handle))
                    throw std::runtime_error("registered Combat state rejected the request");
            });
        handoff = std::make_unique<ChapterCombatHandoff>(*requests);
    }

    void BindRuntime(std::uint32_t logical_system_owner,
                     std::filesystem::path game_data,
                     ICombatSystemColdRuntime& cold,
                     ICombatSystemStartServices& start,
                     ICombatSceneServices& scene,
                     ICombatSceneFrameRuntime& frame,
                     ICombatSystemFrameRenderer& renderer,
                     ICombatSceneUpdateServices& update,
                     ICombatStartSessionLifecycle* start_lifecycle) {
        if (shutdown || combat)
            throw std::logic_error("Combat runtime is already bound or composition is shut down");
        combat_state->Prepare(generation);
        try {
            auto owner = std::make_unique<CombatRuntimeOwner>(
                logical_system_owner, generation, std::move(game_data),
                *combat_state, cold, start, scene, frame, renderer, update,
                *requests, start_lifecycle);
            combat_state->Bind(generation, *owner);
            combat = std::move(owner);
        } catch (...) {
            const auto failure = std::current_exception();
            states.Shutdown();
            if (combat_state->CanRetire() && !combat_state->IsRegisteredCombatOwner(generation, 3u))
                combat_state->Unbind();
            shutdown = true;
            std::rethrow_exception(failure);
        }
    }

    void Shutdown() {
        if (shutdown) return;
        if (scripts)
            throw std::logic_error("Combat scripts must unbind the chapter handoff before shutdown");
        if (!combat_state->CanRetire() || (combat && combat->WorldLoaded()))
            throw std::logic_error("Combat must Leave and release all world owners before shutdown");

        states.Shutdown();
        if (combat) combat->Retire(generation);
        combat_state->Unbind();
        requests->ClearAssignedRequest();
        if (combat) combat->ReleaseTranslator();
        shutdown = true;
    }
};

ChapterCombatComposition::ChapterCombatComposition(
    IChapterStateHost& state_host,
    std::shared_ptr<IChapterState> initial_state,
    ResolveArenaPath resolve_arena_path,
    SetCombatProperty110 set_combat_property_110)
    : impl_(std::make_unique<Impl>(
          state_host, std::move(initial_state), std::move(resolve_arena_path),
          std::move(set_combat_property_110))) {}

ChapterCombatComposition::~ChapterCombatComposition() {
    if (!impl_ || impl_->shutdown) return;
    try {
        impl_->Shutdown();
    } catch (...) {
        std::terminate();
    }
}

ChapterStateRegistry& ChapterCombatComposition::States() noexcept { return impl_->states; }
CombatStateOwnerGeneration ChapterCombatComposition::CombatGeneration() const noexcept { return impl_->generation; }
ChapterCombatState& ChapterCombatComposition::CombatState() noexcept { return *impl_->combat_state; }
ChapterCombatRuntime& ChapterCombatComposition::Requests() noexcept { return *impl_->requests; }
ChapterCombatHandoff& ChapterCombatComposition::Handoff() noexcept { return *impl_->handoff; }
CombatRuntimeOwner& ChapterCombatComposition::Combat() {
    if (!impl_->combat) throw std::logic_error("Combat runtime has not been bound");
    return *impl_->combat;
}

void ChapterCombatComposition::BindRuntime(
    std::uint32_t logical_system_owner,
    std::filesystem::path game_data,
    ICombatSystemColdRuntime& cold,
    ICombatSystemStartServices& start,
    ICombatSceneServices& scene,
    ICombatSceneFrameRuntime& frame,
    ICombatSystemFrameRenderer& renderer,
    ICombatSceneUpdateServices& update,
    ICombatStartSessionLifecycle* start_lifecycle) {
    impl_->BindRuntime(logical_system_owner, std::move(game_data), cold, start,
                       scene, frame, renderer, update, start_lifecycle);
}

bool ChapterCombatComposition::IsRuntimeBound() const noexcept {
    return impl_->combat && !impl_->shutdown;
}

void ChapterCombatComposition::BindScripts(ChapterCombatScripts& scripts) {
    if (impl_->shutdown || impl_->scripts)
        throw std::logic_error("chapter Combat scripts are already bound or shut down");
    scripts.BindHandoff(*impl_->handoff);
    impl_->scripts = &scripts;
}

void ChapterCombatComposition::UnbindScripts(ChapterCombatScripts& scripts) {
    if (impl_->scripts != &scripts)
        throw std::logic_error("chapter Combat scripts do not own this handoff binding");
    scripts.UnbindHandoff();
    impl_->scripts = nullptr;
}

void ChapterCombatComposition::Shutdown() { impl_->Shutdown(); }
bool ChapterCombatComposition::IsShutdown() const noexcept { return impl_->shutdown; }
}
