// Compile this target without linking a renderer or inheriting its native
// include directories. A gameplay host must be describable on a CPU-only host.
#include "core/characters/actor_renderer.h"
#include "core/effects/effect_renderer.h"
#include "core/effects/portable_shadow_camera.h"
#include "core/effects/portable_shadow_light.h"
#include "core/scene/scene_renderer.h"
#include "core/session/cg.h"
#include "core/session/game_session.h"
#include "core/session/graphics_services.h"
#include "core/effects/render_backend.h"
#include "core/characters/actor_shadow_mask.h"
#include "core/characters/actor_shadow_binding.h"
#include "core/characters/actor_resource_pose.h"
#include "core/scene/scene_object_resource.h"
#include "core/scene/scene_npc_graphics_resume.h"
#include "core/characters/player_graphics_resume.h"
#include "core/scene/scene_object_graphics_resume.h"
#include "core/characters/monster_graphics_resume.h"
#include "core/effects/world_material_filtering.h"
#include "core/session/render_frame.h"
#include "core/characters/character_frame.h"
#include "core/session/shadow_frame.h"
#include "core/session/fog_state.h"
#include "core/effects/render_fog.h"
#include "core/scene/world_fog_state.h"
#include "core/scene/game_arena_player_selection.h"
#include "core/characters/monster_scene_graphics.h"
#include "core/characters/monster_scene_render.h"
#include "core/characters/actor_pose_report.h"
#include "core/characters/movement_secondary_helpers.h"
#include "core/scene/scene_movement.h"
#include "core/base/local_float_frame.h"
#include "core/tasks/task_state_views.h"
#include "core/scene/machine_frame.h"
#include "core/scene/machine_reward_runtime.h"
#include "core/scene/machine_action_runtime.h"
#include "core/scene/machine_task_owner.h"
#include "core/base/frame_profile.h"
#include "core/scene/scene_machine.h"

#if defined(GL_ES_VERSION_2_0) || defined(GL_ES_VERSION_3_0) || defined(GL_VERSION_1_0) || \
    defined(EGL_VERSION_1_0) || defined(SDL_MAJOR_VERSION) || defined(__glad_h_)
#error "Portable rendering/gameplay headers imported a native graphics API"
#endif

// These deliberately conflicting aliases also reject concrete compatibility
// renderer types, whose headers do not themselves import GL API headers.
namespace pal4::portable {
using GlesRenderer = void;
using GlesOverlay = void;
using SceneMultisample = void;
}
// GPU query ownership belongs to a graphics adapter, never this game-facing
// profiling namespace. Conflicting declarations detect accidental reexports.
namespace pal4::portable::profile {
using GpuTimer = void;
using GpuScope = void;
}

static_assert(sizeof(pal4::portable::ChapterHost)>0);
static_assert(sizeof(pal4::portable::RenderCameraNumericState)>0);
static_assert(sizeof(pal4::portable::ShadowCameraRuntimeState)>0);
static_assert(sizeof(pal4::portable::ShadowLightRuntimeState)>0);
static_assert(sizeof(pal4::portable::ShadowActorRuntimeState)>0);
static_assert(sizeof(pal4::portable::ActorShadowMaskRuntimeState)>0);
static_assert(sizeof(pal4::portable::RenderTexturePixels)>0);
static_assert(sizeof(pal4::portable::ActorShadowBindingRuntimeState)>0);
static_assert(sizeof(pal4::portable::SceneObjectGraphicsRuntimeState)>0);
static_assert(sizeof(pal4::portable::SceneNpcGraphicsResume)>0);
int main() { return 0; }
