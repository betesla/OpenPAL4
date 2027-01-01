#include "core/session/render_frame.h"
#include "core/session/story_room_view.h"
#include "core/session/view_lease.h"
#include "core/session/actor_lease.h"
#include "core/session/presented_camera.h"
#include "core/session/transient_stage.h"
#include "core/session/game_session.h"
#include "core/session/cg.h"
#include "core/scripting/script_state_name.h"
#include "core/characters/character_frame.h"
#include "core/scene/world_frame_phases.h"
#include "core/characters/monster_scene_render.h"
#include "core/base/frame_profile.h"
#include "core/session/graphics_services.h"
namespace pal4::portable {
void DrawChapterSceneModelsBody(ChapterHost& session,int width,int height,const Matrix& view_projection,
                                const std::function<void(RenderDevice&)>& readback) {
    RequireChapterGraphicsRunning(session);
    if(storyRoomDraw && storyRoomDraw(session,width,height,readback))return;
    if(!ChapterWorldReady(session))return;
    if(!session.prepare_scene_target || !session.game_camera || !session.scene_renderer || !session.arena)
        throw std::logic_error("chapter render backend requires platform target and game camera");
    session.monster_draws=session.monster_triangles=0;session.monster_render_result={};
    if(session.monster_scene_runtime){
        auto& monsters=*session.monster_scene_runtime;
        if(monsters.Closed() || monsters.Failed() || !monsters.ActorsBound() ||
           monsters.ActorCount()!=session.arena->catalog.monsters.size() ||
           (!monsters.ActorCount() && !session.arena->monsters_verified_empty))
            throw std::logic_error("chapter monster render owner does not match the active arena");
        if(monsters.ActorCount() && (!session.monster_graphics ||
            !session.monster_graphics->UsesInstances(monsters.Monsters()) ||
            &session.monster_graphics->Device()!=&session.scene_renderer->Backend().device()))
            throw std::logic_error("chapter monster render requires its real graphics owner and current device");
    }else if(!session.arena->monsters_verified_empty || !session.arena->catalog.monsters.empty())
        throw std::logic_error("populated chapter monster render owner is not bound");
    {profile::Scope timing("scene.target");session.prepare_scene_target(width,height);}
    auto& renderer=*session.scene_renderer;
    session.shadow_frame={};
    auto shadow_stage=ChapterShadowStage::before_world;
    ChapterWorldFramePhases phases(session,view_projection,1);
    const ChapterShadowCollections shadows{
        [&](std::uint32_t camera){phases.PlayerCameraPass(camera);},
        [&](std::uint32_t camera){phases.NpcCameraPass(camera);}};
    auto* stage=ChapterStage(session);
    const auto& view=stage?stage->camera:*session.game_camera;
    const auto* lease=stage?nullptr:AppliedView(session);
    const auto eye=lease?lease->camera.eye:view.Pose().eye;
    session.object_draws=session.object_triangles=0;
    // Prepare visibility and borrowed callbacks before Camera begin. Actual
    // Atomic matrices/materials are consumed at submission, while roots and
    // animation matrices remain owned by their original game events.
    {
    profile::Scope timing("scene.prepare_objects");
    phases.PrepareActors();
    }
    {profile::Scope timing("scene.begin_frame");
    const auto camera=lease?lease->camera:view.RenderPose(float(session.width)/session.height,0,GameCameraFit::preserve_vertical_widescreen);
    renderer.BeginFrame(camera,session.render_scene_seconds,stage?nullptr:session.effect_camera_hosts.get());
    ObservePresentedCamera(camera,stage!=nullptr);
    }
    try {
        {profile::Scope timing("scene.shadows_before");RenderChapterShadows(shadow_stage,1,renderer.SceneFogConfig(),shadows);}
        renderer.ApplySceneRenderState();
        {profile::Scope timing("scene.world");renderer.DrawWorld();}
        phases.RenderGameObjects(1);
        const auto draw_npcs=[&](std::uint32_t camera){phases.RenderNpcs(camera);};
        const auto draw_players=[&](std::uint32_t camera){phases.RenderPlayers(camera);};
        const auto draw_monsters=[&](std::uint32_t camera){phases.RenderMonsters(camera);};
        // One call-local role identifies this actual main camera. The common PC
        // dispatcher supplies Player -> NPC -> Monster order without a second
        // hand-written phase sequence or a native pointer in game interfaces.
        {profile::Scope timing("scene.characters");RenderChapterCharacters(1,{std::ref(draw_players),std::ref(draw_npcs),std::ref(draw_monsters)});}
        if(session.pal_object_owner)session.pal_object_owner->Render(1);
        {profile::Scope timing("scene.pass");renderer.DrawScenePass();}
        renderer.ClearSceneRenderState();
        shadow_stage=ChapterShadowStage::after_scene;
        phases.SetShadowStage(shadow_stage);
        {profile::Scope timing("scene.shadows_after");RenderChapterShadows(shadow_stage,1,renderer.SceneFogConfig(),shadows);}
        if(session.Graphics())session.Graphics()->ApplySceneLighting(
            lease?lease->camera:view.RenderPose(float(session.width)/session.height,0,GameCameraFit::preserve_vertical_widescreen),width,height);
        {profile::Scope timing("scene.effects");
        session.effect_preview_triangles=session.effect_playback?
            renderer.DrawEffects(*session.effect_playback,view_projection,eye):0;}
        if(session.damage_feedback && !(stage && stage->hidePlayers))session.damage_feedback->RenderScenePlayers(1);
        if(session.scene_cg){profile::Scope timing("scene.cg");session.scene_cg->Render();}
        if(actorPresentation.owner==&session && actorPresentation.context==session.context_generation &&
           actorPresentation.inset && !stage){
            auto draw=std::exchange(actorPresentation.inset,{});
            draw(session);
        }
        if(readback)readback(renderer.Backend().device());
        {profile::Scope timing("scene.end_frame");renderer.EndFrame();}
    }catch(...){try{renderer.ClearSceneRenderState();}catch(...){}try{renderer.EndFrame();}catch(...){}throw;}
}
void DrawChapterSceneModels(ChapterHost& session,int width,int height,const Matrix& view_projection,
                            const std::function<void(RenderDevice&)>& readback) {
    if(session.application_states){
        session.application_states->RenderScene(width,height,view_projection,readback);
        return;
    }
    DrawChapterSceneModelsBody(session,width,height,view_projection,readback);
}
Matrix PrepareChapterRenderFrame(ChapterHost& session,float step){
    profile::Scope preparation("scene.prepare_frame");
    RequireChapterGraphicsRunning(session);
        // The stage owns the view and its actors. Do not tick or re-sample
        // the parked player's wall-clock fallback or consume pending events.
        auto* stage=ChapterStage(session);
        if(!(stage && stage->hidePlayers) && ChapterWorldReady(session) && session.controller.State().actor) {
            profile::Scope pose_scope("scene.prepare_player_pose");
            const auto index=*session.controller.State().actor;const auto& selected=session.players.Slots()[index];
            if(session.player_actions && session.player_actions->Playback(index)) {
                session.player_render_clip.Reset();
                const auto* playback=session.player_actions->Playback(index);
                session.animation_seconds=playback->Time();session.clip=playback->Clip();
                if(session.scene_renderer && !session.capture_frame_traces)session.player_actions->SampleFrames(index,session.player_pose_frames);
                else session.player_actions->Sample(index,session.instance_scene.vertices,&session.player_pose_frames);
                if(session.capture_frame_traces){
                session.pose_checksum=0;
                for(std::size_t i=0;i<session.instance_scene.vertices.size();++i)for(unsigned axis=0;axis<3;++axis)
                    session.pose_checksum+=session.instance_scene.vertices[i].position[axis]*double((i%17+1)*(axis+1));
                session.action_frames<<"{\"context_generation\":"<<session.context_generation<<",\"script_state\":\""<<ScriptStateName(session.game->State())<<"\",\"action\":";
                session.player_actions->WriteReport(session.action_frames,false);session.action_frames<<",\"turn\":";session.player_turns->WriteReport(session.action_frames);session.action_frames<<"}\n"<<std::flush;
                }
            } else {
                session.animation_seconds=std::chrono::duration<float>(ChapterClock::now()-session.animation_start).count();
                if(session.scene_renderer && !session.capture_frame_traces)
                    session.player_render_clip.SampleFrames(*selected.actor,session.clip,session.animation_seconds*session.controller.State().animation_scale,session.player_pose_frames);
                else session.player_render_clip.Sample(*selected.actor,session.clip,session.animation_seconds*session.controller.State().animation_scale,session.instance_scene.vertices,AnimationTimeMode::loop,&session.player_pose_frames);
            }
        }
        if(stage)return stage->camera.Matrix(static_cast<float>(session.width)/session.height,0,GameCameraFit::preserve_vertical_widescreen);
        if(ChapterWorldReady(session) && session.player_notifications)session.player_notifications->Process();
        auto view_projection=session.camera.Matrix(static_cast<float>(session.width)/session.height);
        if(session.arena && session.game_camera) {
            {profile::Scope update_scope("scene.camera_update");session.game_camera->Update(step,session.DisplayedScene());}
            {profile::Scope matrix_scope("scene.camera_matrix");view_projection=session.game_camera->Matrix(static_cast<float>(session.width)/session.height,0,GameCameraFit::preserve_vertical_widescreen);}
            if(viewLease && viewLease->host==&session)viewLease->adjust(session,view_projection);
        }

    return view_projection;
}
}
