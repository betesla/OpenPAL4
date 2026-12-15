#pragma once

#include "combat_render_callback_slot.h"
#include "core/scripting/native_script_event_router.h"
#include "core/base/random_number_generator.h"
#include "core/combat/system_owner.h"
#include "core/combat/game_stats.h"
#include "core/combat/timed_events.h"
#include "core/combat/scheduling.h"
#include "core/combat/combat_player_state_events.h"
#include "core/combat/combat_player_equipment.h"
#include "core/combat/combat_camera_provider.h"
#include "core/combat/combat_formula_catalog.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/resources/original_database.h"
#include "core/combat/original_combat_data.h"
#include "core/effects/effect_document.h"
#include "core/effects/effect_texture.h"
#include "media/audio/effect_audio.h"
#include "core/effects/effect_group_renderer.h"
#include "core/resources/package.h"
#include <fstream>
#include <optional>

struct SDL_Window;
namespace pal4::portable {struct ChapterHost;class RenderBackend;}
namespace pal4::sdl_game {
// The same records and random skill system serve the field and the encounters
// for the lifetime of a chapter.
struct ChapterCombatSkillContext {
    portable::OriginalDatabaseCatalogs database;
    portable::OriginalCombatData combat;
    portable::CombatSkillSystemOwner skills;
    ChapterCombatSkillContext(portable::ChapterHost&, std::optional<std::uint32_t> seed);
};

// Persistent, toolkit-independent owners shared by the SDL and Rml factories.
// The host, backend and SDL window outlive this owner and all encounters.
struct ChapterCombatFactoryCore {
    portable::ChapterHost& host;
    portable::RenderBackend& backend;
    SDL_Window* window;
    portable::ChapterCombatSystemOwner system;
    NativeScriptEventRouter router;
    std::shared_ptr<ChapterCombatSkillContext> skill_context;
    portable::OriginalDatabaseCatalogs& database;
    portable::OriginalCombatData& combat;
    portable::CombatFormulaCatalog formulas;
    RandomNumberGenerator& random;
    portable::CombatSkillSystemOwner& skills;
    portable::ChapterCombatTimedEvents timers;
    portable::ChapterCombatGameStats stats;
    portable::CombatPlayerStateEvents player_events;
    portable::CombatCameraProvider camera;
    portable::ChapterCombatScheduling scheduling;
    portable::CombatPlayerHandModels hands;
    portable::CombatPlayerEquipment activation;
    SdlCombatRenderCallbackSlot callback_slot;
    std::ifstream effect_stream;
    portable::PackageReader effect_package;
    portable::EffectDocuments documents;
    portable::EffectTextures textures;
    portable::EffectAudio effect_audio;
    portable::EffectGroupRenderer geometry;
    ChapterCombatFactoryCore(portable::ChapterHost&,portable::RenderBackend&,SDL_Window*,
        std::optional<std::uint32_t>,bool widescreen=false,
        std::shared_ptr<ChapterCombatSkillContext> = {});
};
}
