#include "core/session/graphics_handoff.h"
#include "core/session/transient_stage.h"
#include "core/session/game_session.h"
#include "core/session/cg.h"
#include <stdexcept>
#include <bit>
namespace pal4::portable {
struct ChapterGraphicsHandoff::Data {
    ChapterRuntimeState chapter;
    std::optional<MonsterGraphicsRuntimeState> monsters;
    ChapterClock::time_point paused_at;
    SceneObjects* objects{};SceneNpcs* npcs{};PlayerActions* players{};
    MonsterSceneGraphics* monster_owner{};WorldUvAnimations* uv{};const ArenaResources* arena{};const void* script{};
    bool objects_bound{},objects_retired{},players_retired{},npcs_retired{},ready{},retired{},complete{},resuming{};
    bool Matches(const ChapterHost& host)const noexcept{
        return objects==host.scene_objects.get()&&npcs==host.scene_npcs.get()&&players==host.player_actions.get()&&
            monster_owner==host.monster_graphics.get()&&uv==host.scene_uv.get()&&arena==host.arena.get()&&script==host.game.get();
    }
};
ChapterGraphicsHandoff::ChapterGraphicsHandoff():data_(std::make_shared<Data>()){}
ChapterGraphicsHandoff::~ChapterGraphicsHandoff()=default;
bool ChapterGraphicsSuspended(const ChapterHost& host)noexcept{return host.graphics_abandoned||bool(host.graphics_handoff);}
void RequireChapterGraphicsRunning(const ChapterHost& host){if(ChapterGraphicsSuspended(host))throw std::logic_error("chapter simulation/rendering is frozen for graphics retirement");}
void SuspendChapterGraphics(ChapterHost& host){
    if(host.scene_cg && !host.scene_cg->CanSuspendGraphics())throw std::logic_error("active Scene CG prevents graphics suspension");
    if(host.effect_camera_hosts&&!host.effect_camera_hosts->CanRetire())throw std::logic_error("live or cached effect camera objects prevent graphics suspension until their device resources can be migrated");
    if(host.player_gob_attachment && host.player_gob_attachment->Active())throw std::logic_error("attached GOB prevents graphics suspension");
    if(host.npc_gob_attachment && host.npc_gob_attachment->Active())throw std::logic_error("attached NPC GOB prevents graphics suspension");
    if(host.graphics_abandoned)throw std::logic_error("abandoned chapter has no recoverable graphics checkpoint");
    if(!host.graphics_handoff){
        if(!host.arena||!host.scene_renderer||!host.scene_objects)throw std::logic_error("chapter handoff requires actual loaded game owners");
        auto next=std::make_unique<ChapterGraphicsHandoff>();auto& saved=*next->data_;
        std::vector<ActorRenderer*> external;
        if(host.monster_graphics){saved.monsters=host.monster_graphics->CaptureRuntimeState();external=host.monster_graphics->Renderers();}
        saved.complete=host.players.ResourceCount()!=0;
        if(saved.complete){
            if(!host.player_actions||!host.scene_npcs||!host.player_actions->CanSuspendResourceGraphics()||!host.scene_npcs->CanSuspendGraphicsWithShadows()||!host.scene_objects->CanSuspendGraphics()||
                (host.monster_scene_runtime&&!host.monster_scene_runtime->Monsters().CanSuspendGraphics()))throw std::logic_error("chapter owners cannot retire complete graphics at this boundary");
        }
        // The logical pet flag survives; the next world tick rebinds the actor.
        RetireChapterStage(host);
        if(host.pet_owner)host.pet_owner->Detach();
        if(saved.complete) saved.chapter=host.scene_renderer->CaptureRuntimeStateWithShadows(external);
        else saved.chapter=host.scene_renderer->CaptureRuntimeState(external);
        saved.objects=host.scene_objects.get();saved.npcs=host.scene_npcs.get();saved.players=host.player_actions.get();
        saved.monster_owner=host.monster_graphics.get();saved.uv=host.scene_uv.get();saved.arena=host.arena.get();saved.script=host.game.get();
        saved.objects_bound=host.scene_objects->GraphicsBindingCount()!=0;saved.ready=host.ready;saved.paused_at=ChapterClock::now();
        host.graphics_handoff=std::move(next);host.ready=false;
    }
    auto& saved=*host.graphics_handoff->data_;
    if(saved.resuming||!saved.Matches(host))throw std::logic_error("chapter graphics source changed or resume is active");
    if(saved.retired)return;
    if(host.scene_npcs&&!saved.npcs_retired){if(saved.complete)host.scene_npcs->SuspendGraphicsWithShadows();else host.scene_npcs->SuspendGraphics();saved.npcs_retired=true;}
    if(host.player_actions&&!saved.players_retired){if(saved.complete)host.player_actions->SuspendResourceGraphics();else host.player_actions->SuspendGraphics();saved.players_retired=true;}
    if(saved.objects_bound&&!saved.objects_retired){host.scene_objects->SuspendGraphics();saved.objects_retired=true;}
    if(host.monster_graphics)host.monster_graphics->RetireGraphics();
    if(host.scene_uv)host.scene_uv->Suspend();
    if(host.scene_cg)host.scene_cg->SuspendGraphics();
    if(host.effect_camera_hosts)host.effect_camera_hosts->Bind({});
    host.scene_renderer.reset();host.prepare_scene_target={};saved.retired=true;
}
void ResumeChapterGraphics(ChapterHost& host,RenderBackend& backend,std::function<void(int,int)> target){
    if(!host.graphics_handoff||host.graphics_abandoned||host.scene_renderer||!target)throw std::logic_error("chapter resume requires retired owners and a new target factory");
    const auto checkpoint=host.graphics_handoff->data_;auto& saved=*checkpoint;
    if(!saved.retired||saved.resuming||!saved.Matches(host))throw std::logic_error("chapter graphics source changed, resume is active or retirement is incomplete");
    saved.resuming=true;struct Guard{bool& busy;~Guard(){busy=false;}} guard{saved.resuming};
    std::unique_ptr<IEffectCameraObjectRenderFactory> camera_hosts;
    if(host.effect_camera_hosts){camera_hosts=backend.createEffectCameraHosts(host.effect_playback->GroupToken(),host.effect_camera_object_count);if(!camera_hosts)throw std::logic_error("resumed backend lacks effect camera hosts");}
    if(saved.complete){
        auto renderer=std::make_unique<ChapterSceneRenderer>(backend);std::unique_ptr<MonsterGraphicsResume> monsters;bool uv_resumed{};
        std::optional<RenderFrameRuntimeState> original;
        try{
            const auto& camera=saved.chapter.FrameState().camera;target(camera.width,camera.height);
            if(!host.graphics_handoff||host.graphics_handoff->data_!=checkpoint||!saved.Matches(host))throw std::logic_error("chapter source was retired during target preparation");
            original=backend.CaptureFrameRuntimeState({},{});
            std::vector<ActorRenderer*> external;
            if(saved.monsters){monsters=host.monster_graphics->PrepareRuntimeState(*saved.monsters,backend);external=monsters->Renderers();}
            renderer->RestoreResourceRuntimeState(saved.chapter,external);
            if(host.scene_uv){host.scene_uv->Resume();uv_resumed=true;}
            renderer->ResumeSceneGraphicsWithShadows(*host.scene_objects,*host.scene_npcs,*host.player_actions,saved.chapter.FrameState(),monsters.get());
        }catch(...){
            if(uv_resumed&&saved.Matches(host))host.scene_uv->Suspend();
            renderer.reset();monsters.reset();
            if(original){
                std::string error;
                if(original->camera.ambient){std::array<float,4> color;for(unsigned i=0;i<4;++i)color[i]=std::bit_cast<float>((*original->camera.ambient)[i]);if(!backend.device().setAmbientLight(color,error))throw std::runtime_error(error);}
                else if(!backend.device().clearAmbientLight(error))throw std::runtime_error(error);
                backend.RestoreFrameRuntimeState(*original,{},{});
            }
            throw;
        }
        if(host.effect_camera_hosts)host.effect_camera_hosts->Bind(std::move(camera_hosts));
        host.scene_renderer=std::move(renderer);host.prepare_scene_target=std::move(target);
        const auto now=ChapterClock::now();const auto paused=now-saved.paused_at;
        host.animation_start+=paused;host.report+=paused;host.movement_frame=now;host.ready=saved.ready;host.graphics_handoff.reset();return;
    }
    auto renderer=std::make_unique<ChapterSceneRenderer>(backend);bool players_resumed{},npcs_resumed{},objects_resumed{};
    try{
        const auto& camera=saved.chapter.FrameState().camera;target(camera.width,camera.height);
        if(!host.graphics_handoff||host.graphics_handoff->data_!=checkpoint||!saved.Matches(host))throw std::logic_error("chapter source was retired during target preparation");
        std::vector<ActorRenderer*> external;
        if(saved.monsters){if(!host.monster_graphics)throw std::logic_error("actual monster owner was replaced during retirement");host.monster_graphics->RestoreRuntimeState(*saved.monsters,backend);external=host.monster_graphics->Renderers();}
        renderer->RestoreRuntimeState(saved.chapter,external);
        if(saved.players_retired){
            if(!host.player_actions)throw std::logic_error("actual player action owner was replaced during retirement");
            host.player_actions->ResumeGraphics([candidate=renderer.get()](std::uint32_t slot,const Actor& actor){return candidate->PlayerAnimationConsumer(slot,actor);});
            players_resumed=true;
        }
        if(saved.npcs_retired){
            if(!host.scene_npcs)throw std::logic_error("actual NPC owner was replaced during retirement");
            if(host.scene_npcs->GraphicsBindingCount())host.scene_npcs->ResumeWorldGraphics(renderer->NpcResourceRestoreFactory());
            else host.scene_npcs->ResumeGraphics([candidate=renderer.get()](std::size_t index,const Actor& actor){return candidate->NpcAnimationConsumer(index,actor);});
            npcs_resumed=true;
        }
        if(saved.objects_bound){host.scene_objects->ResumeGraphics(renderer->ObjectResourceRestoreFactory());objects_resumed=true;}
        if(host.scene_uv)host.scene_uv->Resume();
    }catch(...){if(saved.Matches(host)){if(objects_resumed)host.scene_objects->SuspendGraphics();if(npcs_resumed)host.scene_npcs->SuspendGraphics();if(players_resumed)host.player_actions->SuspendGraphics();if(host.monster_graphics)host.monster_graphics->RetireGraphics();}renderer.reset();throw;}
    // All potentially failing resource work finished before publishing or
    // unfreezing simulation. The CPU game/audio owners have not been recreated.
    if(host.effect_camera_hosts)host.effect_camera_hosts->Bind(std::move(camera_hosts));
    host.scene_renderer=std::move(renderer);host.prepare_scene_target=std::move(target);
    const auto now=ChapterClock::now();const auto paused=now-saved.paused_at;
    host.animation_start+=paused;host.report+=paused;host.movement_frame=now;host.ready=saved.ready;
    host.graphics_handoff.reset();
}
void AbandonChapterGraphics(ChapterHost& host){
    if(host.effect_camera_hosts&&!host.effect_camera_hosts->CanRetire())throw std::logic_error("live or cached effect camera objects prevent graphics abandonment until their device resources can be migrated");
    if(host.player_gob_attachment && host.player_gob_attachment->Active())throw std::logic_error("attached GOB prevents graphics abandonment");
    if(host.npc_gob_attachment && host.npc_gob_attachment->Active())throw std::logic_error("attached NPC GOB prevents graphics abandonment");
    if(host.players.ResourceCount())throw std::logic_error("canonical player resource abandonment requires coordinated shadow/root retirement");
    if(host.player_actions&&!host.player_actions->CanSuspendGraphics())throw std::logic_error("active player operation prevents graphics abandonment");
    if(host.scene_npcs&&!host.scene_npcs->CanAbandonGraphics())throw std::logic_error("active NPC operation or unnotified loss prevents graphics abandonment");
    if(host.monster_scene_runtime&&!host.monster_scene_runtime->Monsters().CanSuspendGraphics())throw std::logic_error("active monster operation prevents graphics abandonment");
    if(host.scene_objects&&host.scene_objects->GraphicsBindingCount())host.scene_objects->AbandonGraphics();
    if(host.player_actions)host.player_actions->SuspendGraphics();
    if(host.scene_npcs)host.scene_npcs->AbandonGraphics();
    if(host.monster_graphics)host.monster_graphics->Abandon();
    if(host.scene_uv)host.scene_uv->Suspend();
    if(host.scene_cg)host.scene_cg->AbandonGraphics();
    if(host.effect_camera_hosts)host.effect_camera_hosts->Bind({});
    RetireChapterStage(host);
    if(host.pet_owner)host.pet_owner->Detach();
    host.scene_renderer.reset();host.prepare_scene_target={};host.graphics_handoff.reset();host.graphics_abandoned=true;host.ready=false;
}
}
