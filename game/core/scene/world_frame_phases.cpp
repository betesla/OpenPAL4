#include "core/scene/world_frame_phases.h"
#include "core/extensions/locomotion/channel.h"

#include "core/session/game_session.h"
#include "core/session/transient_stage.h"
#include "core/session/view_lease.h"
#include "core/session/actor_lease.h"
#include "core/session/assembly_lease.h"
#include "core/session/room_lease.h"
#include "core/scene/game_scene_renderer.h"
#include "core/characters/monster_scene_render.h"

#include <stdexcept>

namespace pal4::portable {
namespace {
ActorAtomicAppearance PrepareDistance(AtomicDistanceInstance& distance) {
    distance.BeginAtomicFrame();
    return [&distance](const ActorAtomicContext& context) { return distance.EvaluateAtomic(context); };
}
}
ChapterWorldFramePhases::ChapterWorldFramePhases(
    ChapterHost& host, const Matrix& view_projection, std::uint32_t camera)
    : host_(host), view_projection_(view_projection),
      eye_(host.game_camera ? host.game_camera->Pose().eye : std::array<float, 3>{}), camera_(camera) {
    if (!camera || !host.scene_renderer || !host.game_camera || !host.arena)
        throw std::invalid_argument("chapter frame phases require active scene owners");
    if (auto* stage=ChapterStage(host)) eye_=stage->camera.Pose().eye;
    else if(const auto* lease=AppliedView(host))eye_=lease->camera.eye;
}
void ChapterWorldFramePhases::CheckCamera(std::uint32_t camera) const {
    if (camera != camera_) throw std::logic_error("foreign chapter frame camera");
}
void ChapterWorldFramePhases::SetShadowStage(ChapterShadowStage stage) { shadow_stage_ = stage; }
void ChapterWorldFramePhases::PrepareActors() {
    auto& s = host_; auto& renderer = *s.scene_renderer;
    if(s.player_gob_attachment)s.player_gob_attachment->PrepareFrame();
    if(s.npc_gob_attachment)s.npc_gob_attachment->PrepareFrame();
    // States() publishes every object's machine fields. Borrow the span
    // once per phase, not twice per object; never keep it across callbacks
    // between preparation and rendering.
    const auto objects = s.scene_objects ? s.scene_objects->States() : std::span<const SceneObjectState>{};
    for (std::size_t i = 0; i < objects.size(); ++i) {
        const auto& state = objects[i];
        if (!state.actor || !renderer.ObjectResourceBound(*state.actor)) continue;
        ActorAtomicAppearance appearance;
        if (const auto& distance = s.object_distance.at(i)) appearance = PrepareDistance(*distance);
        renderer.PrepareObject(*state.actor, !s.scene_objects->AttachmentBorrowed(i), {}, std::move(appearance));
    }
    s.players.VisitActive([&](std::uint32_t slot) {
        const auto& player = s.players.Slots()[slot];
        if (s.players.Resource(slot)) renderer.PrepareBoundPlayer(slot);
        else if (s.player_actions && s.player_actions->UsesPoseConsumer(slot))
            renderer.PrepareAnimatedPlayer(slot, InstanceMatrix(player.position, player.rotation));
    });
    s.npc_draws = s.npc_triangles = 0;
    if (s.scene_npcs) for (std::size_t i = 0; i < s.scene_npcs->States().size(); ++i) {
        const auto& state = s.scene_npcs->States()[i];
        if (state.name.empty()) continue;
        if (renderer.ObjectResourceBound(state.actor)) {
            ActorAtomicAppearance appearance;
            const bool visible=s.scene_npcs->Drawable(i) && !HiddenForView(s,s.context_generation,true,i);
            if (visible) appearance = PrepareDistance(*s.npc_distance.at(i));
            renderer.PrepareObject(state.actor, visible, {}, std::move(appearance));
        } else if (s.scene_npcs->Drawable(i) && s.scene_npcs->UsesPoseConsumer(i))
            renderer.PrepareAnimatedNpc(state.actor, InstanceMatrix(state.position, state.rotation));
    }
}
void ChapterWorldFramePhases::RenderGameObjects(std::uint32_t camera) {
    CheckCamera(camera);
    auto& s = host_; auto& renderer = *s.scene_renderer;
    if(s.chapter_jump)s.chapter_jump->DrawPreview();
    const auto objects = s.scene_objects ? s.scene_objects->States() : std::span<const SceneObjectState>{};
    for (const auto& state : objects)
        if (state.actor && renderer.ObjectResourceBound(*state.actor)) {
            const auto count = renderer.PreparedObjectTriangles(*state.actor);
            s.object_draws += count != 0; s.object_triangles += count;
        }
    if (s.scene_npcs) for (const auto& state : s.scene_npcs->States())
        if (state.world_attached && renderer.ObjectResourceBound(state.actor)) {
            const auto count = renderer.PreparedObjectTriangles(state.actor);
            s.npc_draws += count != 0; s.npc_triangles += count;
        }
    s.environment_draws = s.environment_triangles = s.sky_triangles = 0;
    for (const auto& layer : s.arena->environment) {
        s.environment_draws += static_cast<unsigned>(layer.mesh.draws.size());
        s.environment_triangles += static_cast<unsigned>(layer.mesh.vertices.size()/3);
        if (layer.kind == "sky") s.sky_triangles += static_cast<unsigned>(layer.mesh.vertices.size()/3);
    }
    for (std::size_t i = 0; i < objects.size(); ++i) {
        const auto& state = objects[i];
        if (state.actor && renderer.ObjectResourceBound(*state.actor)) continue;
        if (!state.actor || (state.type != 0 && state.type != 5 && state.type != 6 && state.type != 7) ||
            !s.scene_objects->Drawable(i)) continue;
        s.scene_objects->SampleFrames(i, frames_);
        auto model = InstanceMatrix(state.position, state.rotation);
        for (unsigned column = 0; column < 3; ++column)
            for (unsigned row = 0; row < 3; ++row) model[column*4+row] *= state.scale;
        const auto count = renderer.DrawActor(*state.actor, frames_, model, {},
                                               PrepareDistance(*s.object_distance.at(i)));
        s.object_draws += count != 0; s.object_triangles += count;
    }
}
void ChapterWorldFramePhases::PlayerCameraPass(std::uint32_t camera) {
    CheckCamera(camera);
    auto& session = host_;
    if (shadow_stage_ == ChapterShadowStage::before_world) ++session.shadow_frame.before_world;
    else ++session.shadow_frame.after_scene;
    if (auto* stage=ChapterStage(session); stage && stage->hidePlayers) return;
    session.players.VisitActive([&](std::uint32_t slot) {
        if(assemblyLease && assemblyLease->host==&session && assemblyLease->replace==slot)return;
        if(HiddenForView(session,session.context_generation,false,slot))return;
        ++session.shadow_frame.player_visits;
        const auto resource = session.players.Resource(slot);
        if (!resource) throw std::logic_error("active player shadow pass requires actual resource owner");
        if (!resource->HasShadowResources()) return;
        ShadowProjectionStats stats;
        (void)resource->RenderActorShadow(session.shadow_ground, stats);
        session.shadow_frame.projection.triangles += stats.triangles;
        session.shadow_frame.projection.batches += stats.batches;
        session.shadow_frame.projection.vertices += stats.vertices;
        session.shadow_frame.projected_actors += stats.vertices != 0;
    });
}
void ChapterWorldFramePhases::NpcCameraPass(std::uint32_t camera) {
    CheckCamera(camera);
    auto& session = host_;
    if (!session.scene_npcs) {
        if (!session.arena->catalog.npcs.empty()) throw std::logic_error("populated NPC shadow collection unavailable");
        return;
    }
    if (session.scene_npcs->GraphicsBindingCount() != session.scene_npcs->LiveCount())
        throw std::logic_error("NPC shadow collection requires actual resource owners");
    session.scene_npcs->VisitActive([&](std::size_t index) {
        if(HiddenForView(session,session.context_generation,true,index))return;
        ++session.shadow_frame.npc_visits;
        if (!session.scene_npcs->HasShadowResources(index)) return;
        ShadowProjectionStats stats;
        (void)session.scene_npcs->RenderShadow(index, session.shadow_ground, stats);
        session.shadow_frame.projection.triangles += stats.triangles;
        session.shadow_frame.projection.batches += stats.batches;
        session.shadow_frame.projection.vertices += stats.vertices;
        session.shadow_frame.projected_actors += stats.vertices != 0;
    });
}
void ChapterWorldFramePhases::RenderPlayers(std::uint32_t camera) {
    CheckCamera(camera);
    if (auto* stage=ChapterStage(host_); stage && stage->hidePlayers) return;
    auto& s = host_; auto& renderer = *s.scene_renderer;
    s.players.VisitActive([&](std::uint32_t slot) {
        if(assemblyLease && assemblyLease->host==&s && assemblyLease->replace==slot){
            assemblyLease->draw(slot);return;
        }
        if(HiddenForView(s,s.context_generation,false,slot))return;
        if (s.player_scene) s.player_scene->ValidateDraw(slot);
        const locomotor::Slot poseSlot(slot);
        const auto& player = s.players.Slots()[slot];
        const bool dressed=playerSkinLease && playerSkinLease->host==&s && !ChapterStage(s)
            && !AppliedView(s) && playerSkinLease->submit(slot);
        auto appearance = PrepareDistance(*s.player_distance[slot]);
        if(const auto* lease=AppliedView(s);lease && lease->slot==slot && !ChapterStage(s))
            appearance=lease->filter(std::move(appearance));
        if (dressed) {
            // The visual proxy submitted the same sampled palette.
        } else if (s.player_actions && s.player_actions->UsesPoseConsumer(slot))
            renderer.DrawAnimatedPlayer(slot, {}, std::move(appearance));
        else {
            if (!s.controller.State().actor || *s.controller.State().actor != slot)
                throw std::logic_error("active secondary player requires actual animation resource");
            renderer.DrawPlayer(slot, s.player_pose_frames,
                InstanceMatrix(player.position, player.rotation), {}, std::move(appearance));
        }
        if(assemblyLease && assemblyLease->host==&s && !ChapterStage(s))assemblyLease->draw(slot);
        if(s.player_gob_attachment)s.player_gob_attachment->Draw(slot);
    });
    if(roomLease && roomLease->owner==&s && roomLease->context==s.context_generation && !ChapterStage(s))
        roomLease->draw();
}
void ChapterWorldFramePhases::RenderNpcs(std::uint32_t camera) {
    CheckCamera(camera);
    auto& s = host_; auto& renderer = *s.scene_renderer;
    if (s.scene_npcs) s.scene_npcs->VisitActive([&](std::size_t i) {
        if(HiddenForView(s,s.context_generation,true,i))return;
        if (!s.scene_npcs->Drawable(i)) return;
        const auto& state = s.scene_npcs->States()[i];
        if(s.npc_gob_attachment)s.npc_gob_attachment->Draw(i);
        if (renderer.ObjectResourceBound(state.actor)) {
            if (state.world_attached) return;
            const auto count = renderer.DrawPreparedNpc(state.actor);
            s.npc_draws += count != 0; s.npc_triangles += count; return;
        }
        s.scene_npcs->SampleFrames(i, frames_);
        const auto model = InstanceMatrix(state.position, state.rotation);
        auto appearance = PrepareDistance(*s.npc_distance.at(i));
        const auto count = s.scene_npcs->UsesPoseConsumer(i)
            ? renderer.DrawAnimatedNpc(state.actor, {}, std::move(appearance))
            : renderer.DrawActor(state.actor, frames_, model, {}, std::move(appearance));
        s.npc_draws += count != 0; s.npc_triangles += count;
    });
}
void ChapterWorldFramePhases::RenderMonsters(std::uint32_t camera) {
    CheckCamera(camera);
    auto& s = host_; auto& renderer = *s.scene_renderer;
    if (!s.monster_scene_runtime || !s.monster_scene_runtime->ActorCount()) return;
    MonsterSceneRenderServices services(*s.monster_scene_runtime, *s.monster_graphics,
        camera, view_projection_, eye_,
        {&renderer.FrameQueue(SceneQueueRole::geometry), {}});
    s.monster_render_result = services.Render();
    s.monster_draws = services.DrawCalls(); s.monster_triangles = services.Triangles();
}
} // namespace pal4::portable
