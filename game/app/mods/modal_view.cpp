#include "ui/game/ui_i18n.h"
#include "app/mods/modal_view.h"
#include "app/mods/wardrobe_geometry.h"
#include "core/characters/original_actor.h"
#include "core/base/data_sha256.h"
#include "app/mods/owned_mount.h"
#include <bit>
#include "app/mods/modal_view_live.h"
#include "app/mods/actor_snapshot.h"
#include "app/mods/dialogue_observation.h"
#include "core/session/assembly_lease.h"
#include "app/mods/live_state.h"
#include "p0_bridge.h"
#include "dev_provider.h"
#include "core/resources/mounted_resource.h"
#include "core/effects/rw_binary.h"
#include "core/characters/actor_dff_source.h"
#include "core/scene/scene_npcs.h"
#include "core/combat/combat_model_binding.h"
#include "ui/game/draw_overlay_view.h"
#include "core/mods/view_spec.h"
#include "core/mods/camera_director.h"
#include "core/mods/camera_input.h"
#include "core/mods/camera_presentation.h"
#include "app/sdl/mod_recorder.h"
#include "core/mods/scene_control.h"
#include "core/mods/party.h"
#include "core/mods/view_layers.h"
#include "core/mods/view_travel.h"
#include "core/effects/render_backend.h"
#include "core/effects/scene_render_queue.h"
#include "core/session/cg.h"
#include "core/session/game_session.h"
#include "core/session/presented_camera.h"
#include "core/session/transient_stage.h"
#include "core/session/view_lease.h"
#include "ui/game/dialog.h"
#include <SDL.h>
#include <SDL_mixer.h>
#include "media/audio/scene_audio_channel.h"
#include <algorithm>
#include <cstdlib>
#include <numbers>
#include <set>
#include <utility>

namespace pal4::mods {
namespace {
using namespace portable;
using Spec=nlohmann::json;
using Vec=std::array<float,3>;
constexpr float rad=std::numbers::pi_v<float>/180.f;

bool canObserve(ChapterHost& h) {
    return ChapterWorldReady(h) && h.game && h.players.Prepared() && h.scene_renderer &&
        h.game_camera && h.application_states && h.application_states->CurrentStateId()==1u &&
        !ChapterStage(h) && h.controller.Initialized() && h.controller.State().enabled &&
        h.controller.State().actor && !h.loading_visible && !h.save_point_active &&
        !h.graphics_handoff && !h.graphics_abandoned && h.scene_ui.hud_visible &&
        h.scene_ui.game_state!=10 && h.scene_ui.game_state!=2 &&
        !h.story_choice.View().visible && !h.world_map.View().visible && !h.trade.View().visible &&
        !h.quest_dialog.Visible() && !h.sliding_puzzle.visible() && !h.jigsaw_puzzle.visible() &&
        !(h.scene_cg && h.scene_cg->Active()) &&
        !(h.camera_tracks && (h.camera_tracks->Playing() || h.camera_tracks->Waiting())) &&
        (!h.game->Depth() || h.game->State()==ScriptState::finished) && !(h.dialog && h.dialog->Visible());
}

Matrix projection(const RenderCamera& c){
    const auto n=c.nearPlane,f=c.farPlane;
    Matrix m{};
    for(unsigned i=0;i<3;++i){
        m[4*i]=-c.right[i]/c.viewWindow[0];
        m[4*i+1]=c.up[i]/c.viewWindow[1];
        m[4*i+2]=c.at[i]*(f+n)/(f-n);
        m[4*i+3]=c.at[i];
        for(unsigned k=0;k<4;++k)m[12+k]-=m[4*i+k]*c.eye[i];
    }
    m[14]-=2*f*n/(f-n);
    return m;
}

bool performing(ChapterHost& h){
    if(!ChapterWorldReady(h) || !h.game || !h.players.Prepared() || !h.scene_renderer ||
       !h.game_camera || !h.application_states || h.application_states->CurrentStateId()!=1u ||
       ChapterStage(h) || !h.controller.Initialized() || !h.controller.State().actor || h.loading_visible ||
       h.graphics_handoff || h.graphics_abandoned || h.world_map.View().visible || h.trade.View().visible ||
       h.save_point_active || h.story_choice.View().visible || (h.scene_cg && h.scene_cg->Active()))return false;
    return h.players.Slots().at(*h.controller.State().actor).active &&
        ((h.dialog && h.dialog->Visible()) || (h.camera_tracks && h.camera_tracks->Playing()));
}
std::optional<unsigned> joint(const Actor& a,unsigned id){
    if(!a.dff_source || a.dff_source->bytes.empty())return {};
    portable::rw::Input in(a.dff_source->bytes);
    const auto list=portable::rw::First(in.Children(in.ReadChunk(0,in.Size())),0xe);
    const auto records=in.Children(list);
    for(unsigned i=0;i<a.frames.size() && i+1<records.size();++i)
        if(records[i+1].id==3)for(auto part:in.Children(records[i+1]))
            if(part.id==0x11e && part.end-part.begin>=8 && in.U32(part.begin+4)==id)return i;
    return {};
}
// Select an actual pose frame. Explicit rig indices win; automatic selection
// uses skin weights from named geometry, then the nearest bind-pose head joint.
struct Anchor {
    const Actor* actor{};
    std::size_t bone{};
    std::vector<std::size_t> hidden;
    void bind(const Actor& a,const Spec& config){
        const auto& bindings=a.render_bindings.value();
        std::set<std::size_t> ids=config.at("hideAtomics").get<std::set<std::size_t>>();
        if(bindings.geometry_user_data && bindings.atomic_frames)
            for(const auto& hook:config.at("hideHooks"))
                if(auto id=FindActorHookAtomic(a,hook.get<std::string>()))ids.insert(*id);
        const auto count=bindings.draws.size();
        if(!count || count!=a.mesh.draws.size())throw std::runtime_error("no draw mapping");
        const int requested=config.at("frame").get<int>();
        const auto named=config.at("schema")!=1?joint(a,1001):std::optional<unsigned>{};
        if(requested>=0)bone=static_cast<std::size_t>(requested);
        else if(named)bone=*named;
        else {
            std::vector<double> weights(a.frames.size());
            for(std::size_t i=0;i<count;++i)if(ids.contains(bindings.draws[i].atomic)){
                const auto& draw=a.mesh.draws[i];
                for(std::size_t v=0;v<draw.count;++v){
                    const auto& s=a.influences.at(draw.first+v);
                    for(unsigned j=0;j<4;++j)if(s.weights[j]>0)
                        weights.at(a.palettes.at(s.bones[j]).frame)+=s.weights[j];
                }
            }
            if(weights.empty())throw std::runtime_error("empty pose");
            bone=std::size_t(std::max_element(weights.begin(),weights.end())-weights.begin());
            if(!bone){
                std::vector<Matrix> bind;
                SampleActorClipFrames(a,nullptr,0,AnimationTimeMode::loop,bind);
                auto box=ActorBindBox(a);
                const float height=(box?box->maximum[1]:a.mesh.maximum[1])*.85f;
                float best=1.e20f;
                for(const auto& p:a.palettes)if(p.frame && p.frame<bind.size()){
                    const auto& m=bind[p.frame];
                    const float score=std::hypot(m[12],m[13]-height,m[14]);
                    if(score<best){bone=p.frame;best=score;}
                }
                if(!bone)throw std::runtime_error("no skinned anchor");
            }
        }
        if(bone>=a.frames.size())throw std::runtime_error("invalid anchor");
        hidden.clear();
        const float threshold=config.at("maskWeight").get<float>();
        for(std::size_t i=0;i<count;++i){
            const auto& draw=a.mesh.draws[i];
            bool hide=ids.contains(bindings.draws[i].atomic);
            if(!hide && threshold>0 && draw.count){
                double weight=0;
                for(std::size_t v=0;v<draw.count;++v){
                    const auto& s=a.influences.at(draw.first+v);
                    for(unsigned j=0;j<4;++j)if(s.weights[j]>0){
                        auto id=a.palettes.at(s.bones[j]).frame;
                        if(named)while(id>bone && a.frames.at(id).parent>=0)id=unsigned(a.frames.at(id).parent);
                        if(id==bone)weight+=s.weights[j];
                    }
                }
                hide=weight/draw.count>=threshold;
            }
            if(hide)hidden.push_back(i);
        }
        if(hidden.size()==count)throw std::runtime_error("mask would hide entire actor");
        actor=&a;
    }
};

void face(Scene& mesh,Vec a,Vec b,Vec c,Vec color){
    for(auto p:{a,b,c})mesh.vertices.push_back(Vertex{{p[0],p[1],p[2]},{},{},{color[0],color[1],color[2],1}});
}
void upload(SceneRenderer& renderer,Scene& mesh){
    mesh.saturation={1,1,1};
    mesh.draws.push_back({0,static_cast<std::uint32_t>(mesh.vertices.size()),-1,-1,{1,1,1,1}});
    renderer.Build(mesh);
}
#include "app/mods/exploration_leader.inc"
#include "app/mods/wardrobe_preview.inc"
#include "app/mods/modal_view_fabric.inc"
#include "app/mods/modal_view_pose.inc"
#include "app/mods/modal_view_layers.inc"
#include "app/mods/modal_view_program.inc"
#include "app/mods/modal_control_geometry.inc"
#include "app/mods/modal_control.inc"
#include "app/mods/modal_view_battle.inc"
#include "app/mods/modal_view_wind.inc"
#include "app/mods/modal_view_route.inc"

struct Journey {
    std::unique_ptr<Route> route;
    std::unique_ptr<SceneRenderer> terrain,carrier;
    std::unique_ptr<ActorRenderer> rider;
    std::optional<RenderCamera> original,last;
    RenderDevice* bound{};
    std::array<float,2> start{};
    float yaw{},orbit{},lift{};
    std::size_t frames{};
    float width{},height{},distance{};
    void init(ChapterHost& h,const Spec& spec,const ViewLayers& layers,const std::optional<TravelOutput>& output){
        auto& backend=h.scene_renderer->Backend();
        bound=&backend.device();
        original=bound->observedCamera();
        terrain=backend.createScene();
        if(spec.at("schema")!=1){
            if(!terrain)throw std::runtime_error("terrain renderer unavailable");
            route=std::make_unique<Route>();
            route->presentation=layers.travel;
            route->output=output;
            route->slots=layers.slots;
            route->poses=layers.poses;
            route->load(h,spec,*terrain,backend);
            lift=108.f;
            return;
        }
        rider=backend.createActor();
        if(!terrain || !rider)throw std::runtime_error("render factories unavailable");
        const auto slot=h.players.Leader();
        const auto& player=h.players.Slots().at(slot);
        if(!player.actor)throw std::runtime_error("traveller model unavailable");
        rider->Build(*player.actor);
        if(h.controller.State().actor==slot && h.player_pose_frames.size()==player.actor->frames.size())
            rider->SetFrames(h.player_pose_frames);
        else {
            std::vector<Matrix> pose;
            SampleActorClipFrames(*player.actor,nullptr,0,AnimationTimeMode::loop,pose);
            rider->SetFrames(pose);
        }
        width=spec.at("width").get<float>();
        height=spec.at("altitude").get<float>();
        distance=spec.at("distance").get<float>();
        lift=spec.at("lift").get<float>();
        const auto& map=h.world_map.View();
        start=map.marker;
        yaw=map.sequence=="flya"?.7854f:map.sequence=="flyb"?-.7854f:map.sequence=="flyc"?2.3562f:-2.3562f;
        const auto& grid=spec.at("terrain");
        Scene mesh;
        auto point=[&](std::size_t x,std::size_t y)->Vec{
            const float step=width/float(grid.size()-1);
            return {width*.5f-step*float(x),grid[y][x].get<float>(),width*.5f-step*float(y)};
        };
        for(std::size_t y=1;y<grid.size();++y)for(std::size_t x=1;x<grid.size();++x){
            auto a=point(x-1,y-1),b=point(x,y-1),c=point(x,y),d=point(x-1,y);
            const float t=(a[1]+b[1]+c[1]+d[1])/(4.f*height);
            Vec color=t<=0?Vec{.08f,.42f,.55f}:t>.66f?Vec{.83f,.9f,.97f}:Vec{.12f+t*.3f,.48f+t*.3f,.39f+t*.2f};
            face(mesh,a,b,c,color);
            for(auto& v:color)v*=.87f;
            face(mesh,a,c,d,color);
        }
        upload(*terrain,mesh);
        if(!spec.at("carrier").empty()){
            carrier=backend.createScene();
            if(!carrier)throw std::runtime_error("carrier unavailable");
        }
    }
    void draw(ChapterHost& h,const Spec& spec){
        const auto& map=h.world_map.View();
        auto& device=h.scene_renderer->Backend().device();
        auto [x,y]=map.marker;
        RenderCamera cam;
        if(route){
            route->update(orbit,lift,cam);
            if((route->output || (route->presentation && !route->presentation->framing.empty())) && h.width && h.height)
                cam.viewWindow[1]=cam.viewWindow[0]*float(h.height)/h.width;
        }
        else{
        if(x!=start[0] || y!=start[1])yaw=std::atan2(start[0]-x,start[1]-y);
        const Vec pos{(.5f-x)*width,height,(.5f-y)*width};
        rider->SetInstanceMatrix(InstanceMatrix(pos,yaw/rad));
        if(carrier){
            Scene mesh;
            auto local=[&](const Spec& p)->Vec{
                auto v=p.get<Vec>();
                return {pos[0]+std::cos(yaw)*v[0]+std::sin(yaw)*v[2],pos[1]+v[1],
                        pos[2]-std::sin(yaw)*v[0]+std::cos(yaw)*v[2]};
            };
            for(const auto& tri:spec.at("carrier"))
                face(mesh,local(tri[0]),local(tri[1]),local(tri[2]),tri[3].get<Vec>());
            upload(*carrier,mesh);
        }
        const float a=yaw+orbit,s=std::sin(a),c=std::cos(a);
        const float tilt=std::atan2(lift-65.f,distance);
        cam.eye={pos[0]-s*distance,pos[1]+lift,pos[2]-c*distance};
        cam.at={s*std::cos(tilt),-std::sin(tilt),c*std::cos(tilt)};
        cam.right={c,0,-s};cam.up={s*std::sin(tilt),std::cos(tilt),c*std::sin(tilt)};
        cam.farPlane=width*2+5000;
        cam.viewWindow={.86f,.645f};
        }
        std::string error;
        const auto fog=device.sceneFogState();
        if(!device.setCamera(cam,error))throw std::runtime_error(error);
        last=cam;
        if(!device.beginFrame({143,205,239,255},error))throw std::runtime_error(error);
        try {
            RenderFogRuntimeState haze{};
            if(route){
                haze.enabled=true;haze.mode=RenderFogMode::linear;
                haze.color={143,205,239,255};
                haze.parameters[0]=std::bit_cast<std::uint32_t>(route->sky*.23f);
                haze.parameters[1]=std::bit_cast<std::uint32_t>(route->sky*.95f);
            }
            if((route || fog.enabled) && !device.setSceneFogState(haze,error))throw std::runtime_error(error);
            terrain->Render();
            if(route)route->submit();
            else{
            if(carrier)carrier->Render();
            SceneRenderQueue queue;
            ActorRenderOptions options;
            options.alpha_queue=&queue;
            rider->Render({},options);
            queue.Flush();
            }
            if((route || fog.enabled) && !device.setSceneFogState(fog,error))throw std::runtime_error(error);
        }catch(...){
            if(route || fog.enabled)(void)device.setSceneFogState(fog,error);
            if(!device.endFrame(error) || !device.discardCompletedFrame(error))throw std::runtime_error(error);
            throw;
        }
        ObservePresentedCamera(cam,true);
        if(route && !route->turned && std::abs(route->tangent)>.0001f){
            h.trace<<"view/modal track submit tangent="<<route->tangent<<" fraction="<<route->travel.progress<<std::endl;
            route->turned=true;
        }
        if(++frames==1 || frames==4)
            h.trace<<"view/modal submit destination="<<*map.pending<<" marker="<<x<<","<<y
                   <<" triangles="<<terrain->stats().triangles<<" carrier="<<(route?route->mounts.size():spec.at("carrier").size())
                   <<" rider="<<h.players.Leader()<<std::endl;
    }
    void release(ChapterHost& h){
        if(!original || !last || !h.scene_renderer || h.graphics_handoff || h.graphics_abandoned)return;
        auto& device=h.scene_renderer->Backend().device();
        if(&device!=bound || device.observedCamera()!=last)return;
        std::string error;
        if(!device.setCamera(*original,error))h.trace<<"view/modal camera release "<<error<<std::endl;
    }
};
}

struct ModalView::Impl {
    WardrobePreview wardrobe;
#include "app/mods/modal_view_director.inc"
    Spec observer,modal;
    std::optional<std::uint64_t> revision;
    std::unique_ptr<Journey> flight;
    Anchor anchor;
    ViewLayers layers;
    ViewProgram director,travelProgram;
    Assembly assembly;
    ScenePilot pilot;
    bool tinted{};
    BattleLens battle;
    ViewLease lease;
    std::shared_ptr<DrawOverlayView> ui;
    SDL_Window* window{};
    bool toggleVisible{},inCombat{},aimed{},storying{},canCameraControl{};
    float eyeHeight{},heading{},pitch{},lastPitch{},targetFov{};
    Uint32 manual{};
    std::optional<SDL_FingerID> button,drag;
    bool buttonMouse{};
    bool modern()const{return observer.is_object() && observer.at("schema")!=1;}
    bool show()const{return toggleVisible && modern();}
    Route* route()const{return flight?flight->route.get():nullptr;}
#include "app/mods/modal_view_policy.inc"
    struct Control {float x,y,w;std::string text;int action;};
    std::vector<Control> controls()const{
        if(cameraRig && cameraRig->active && !cameraPanel)return {{5,5,110,portable::i18n::Tr("vkmod.camera.view"),27}};
        if(cameraRig && cameraRig->active)return {{5,5,98,portable::i18n::Tr("vkmod.camera.exit"),7},
            {106,5,98,portable::i18n::Tr("vkmod.camera.prev"),8},
            {209,5,98,portable::i18n::Tr("vkmod.camera.next"),9},
            {312,5,98,portable::i18n::Tr("vkmod.camera.auto"),10},
            {415,5,98,portable::i18n::Tr("vkmod.camera.pause"),11},
            {518,5,98,portable::i18n::Tr("vkmod.camera.mirror"),12},
            {621,5,98,portable::i18n::Tr("vkmod.camera.record"),16},
            {5,62,98,portable::i18n::Tr("vkmod.camera.start"),13},
            {108,62,98,portable::i18n::Tr("vkmod.camera.end"),14},
            {211,62,98,portable::i18n::Tr("vkmod.camera.loop"),15},
            {314,62,98,portable::i18n::Tr("vkmod.camera.hide"),27},
            {417,62,98,portable::i18n::Tr("vkmod.camera.grid"),28},
            {520,62,98,portable::i18n::Tr("vkmod.camera.ui"),29},
            {5,516,72,portable::i18n::Tr("vkmod.camera.up"),17},
            {80,516,72,portable::i18n::Tr("vkmod.camera.down"),18},
            {155,516,72,portable::i18n::Tr("vkmod.camera.left"),19},
            {230,516,72,portable::i18n::Tr("vkmod.camera.right"),20},
            {305,516,72,portable::i18n::Tr("vkmod.camera.in"),21},
            {380,516,72,portable::i18n::Tr("vkmod.camera.out"),22},
            {455,516,72,portable::i18n::Tr("vkmod.camera.focus_plus"),23},
            {530,516,72,portable::i18n::Tr("vkmod.camera.focus_minus"),24},
            {605,516,72,portable::i18n::Tr("vkmod.camera.tilt_plus"),25},
            {680,516,72,portable::i18n::Tr("vkmod.camera.tilt_minus"),26}};
        if(cameraRig && toggleVisible && !show() && !route())return {{5,5,110,portable::i18n::Tr("vkmod.camera.view"),7}};
        if(auto* r=route())return {{176,516,150,r->fast?portable::i18n::Tr("vkmod.camera.normal"):portable::i18n::Tr("vkmod.camera.boost"),1},
                   {330,516,144,portable::i18n::Tr("vkmod.camera.map"),2},
            {480,516,150,portable::i18n::Tr("vkmod.camera.skip"),3}};
        if(show()){
            std::vector<Control> buttons{{507,8,157,disabled?portable::i18n::Tr("vkmod.camera.first"):portable::i18n::Tr("vkmod.camera.third"),4},
                          {376,8,124,(inCombat || (director && storying))?portable::i18n::Tr("vkmod.camera.swap"):portable::i18n::Tr("vkmod.camera.reset"),5}};
            if(director && !inCombat && !disabled)buttons.push_back({244,8,124,portable::i18n::Tr("vkmod.camera.mini"),6});
            if(cameraRig && canCameraControl)buttons.push_back({5,8,110,portable::i18n::Tr("vkmod.camera.view"),7});
            return buttons;
        }
        return {};
    }
    struct Canvas {
        float scale{},x{},y{},width{},height{};
        explicit Canvas(DrawOverlayView& layer){
            auto size=layer.ViewportSize();width=float(size[0]);height=float(size[1]);
            scale=std::min(width/800.f,height/600.f);x=(width-scale*800)*.5f;y=(height-scale*600)*.5f;
        }
    };
    void toggle(){disabled=!disabled;aimed=false;error=false;requestBattleView=modern();if(disabled){release();battle.stop();}}
    void drawOverlay(){
        if(!ui || (!route() && !show() && !pilot.allowed && !(cameraRig && toggleVisible)))return;
        Canvas c(*ui);if(c.scale<=0)return;
        ui->Clear();
        auto draw=[&](const Control& ctrl){
            const float x=c.x+ctrl.x*c.scale,y=c.y+ctrl.y*c.scale;
            OverlayRectangle r{x,y,x+ctrl.w*c.scale,y+52*c.scale};
            ui->Text("system",ctrl.text,r,r,1.f,c.scale*1.28f);
        };
        for(auto& ctrl:controls())draw(ctrl);
        if(cameraRig && cameraRig->active && cameraGrid){
            for(float y=125;y<500;y+=24){draw({264,y,18,"|",0});draw({530,y,18,"|",0});}
            for(float x=5;x<795;x+=15){draw({x,200,18,"-",0});draw({x,400,18,"-",0});}
        }
        if(cameraRig && cameraRig->active && cameraPanel){const auto state=pal4::sdl_game::recording::Status(cameraOwner);
            draw({285,455,280,portable::i18n::Trf("vkmod.camera.phase",{state.phase}),0});
            if(cameraRig->showHelp(SDL_GetTicks()-cameraOpenedAt))
                draw({12,113,776,cameraRig->help,0});
        }
        pilot.drawLabels(*ui);
        if(auto* r=route())draw({299,43,240,portable::i18n::Trf("vkmod.camera.flight",{std::to_string(int(100*r->travel.progress))}),0});
        if(ui->Pending())ui->Render();
    }
    bool pointer(const SDL_Event& e,ChapterHost& h){
        if(!ui || !window)return false;
        const bool finger=e.type==SDL_FINGERDOWN || e.type==SDL_FINGERMOTION || e.type==SDL_FINGERUP;
        const bool mouse=(e.type==SDL_MOUSEBUTTONDOWN || e.type==SDL_MOUSEBUTTONUP) &&
                         e.button.which!=SDL_TOUCH_MOUSEID && e.button.button==SDL_BUTTON_LEFT;
        if(!finger && !mouse)return false;
        if((finger && button==e.tfinger.fingerId) || (mouse && buttonMouse)){
            if(e.type==SDL_FINGERUP || e.type==SDL_MOUSEBUTTONUP){
                button.reset();buttonMouse=false;
                if(auto* r=route())r->fast=false;
            }
            return true;
        }
        if(finger && cameraRig && cameraRig->active && (drag==e.tfinger.fingerId || cameraPinch==e.tfinger.fingerId)){
            const bool primary=drag==e.tfinger.fingerId;auto& point=primary?cameraFinger:cameraPinchPoint;
            point={e.tfinger.x,e.tfinger.y};
            if(e.type==SDL_FINGERUP){
                if(primary){if(cameraPinch){drag=cameraPinch;cameraFinger=cameraPinchPoint;cameraPinch.reset();}else drag.reset();}
                else cameraPinch.reset();cameraSpan=0;return true;
            }
            if(cameraPinch){const float span=std::hypot(cameraFinger[0]-cameraPinchPoint[0],cameraFinger[1]-cameraPinchPoint[1]);
                if(cameraSpan>.01f && span>.01f)cameraRig->adjust(0,0,0,0,CameraPinchZoom(cameraSpan,span),0,0,1.f);
                cameraSpan=span;
            }else if(e.type==SDL_FINGERMOTION)cameraRig->adjust(e.tfinger.dx*3,0,0,-e.tfinger.dy*3,0,0,0,1.f);
            return true;
        }
        if(finger && drag==e.tfinger.fingerId){
            if(e.type==SDL_FINGERUP)drag.reset();
            if(e.type==SDL_FINGERMOTION && inCombat && !disabled){
                float sensitivity=observer.at("sensitivity").get<float>()/9.f;
                battle.pan(e.tfinger.dx*182.f*sensitivity,-e.tfinger.dy*118.f*sensitivity);
            }else if(e.type==SDL_FINGERMOTION && active && modern()){
                const auto sensitivity=observer.at("sensitivity").get<float>()/9.f;
                const float dx=e.tfinger.dx*182.f*sensitivity;
                if(storying)heading-=dx*rad;else h.camera_yaw_input-=dx;
                pitch=std::clamp(pitch-e.tfinger.dy*118.f*sensitivity*rad,-89*rad,86*rad);
                manual=SDL_GetTicks();
            }
            return true;
        }
        if((e.type!=SDL_FINGERDOWN && e.type!=SDL_MOUSEBUTTONDOWN) || button || buttonMouse)return false;
        if(!show() && !route() && !(cameraRig && toggleVisible))return false;
        int width=1,height=1;
        if(mouse)SDL_GetWindowSize(window,&width,&height);
        Canvas c(*ui);
        if(width<=0 || height<=0 || c.scale<=0)return false;
        float x=((finger?e.tfinger.x:e.button.x/float(width))*c.width-c.x)/c.scale;
        float y=((finger?e.tfinger.y:e.button.y/float(height))*c.height-c.y)/c.scale;
        for(auto& ctrl:controls())if(x>=ctrl.x && x<ctrl.x+ctrl.w && y>=ctrl.y && y<ctrl.y+52){
            if(finger)button=e.tfinger.fingerId;else buttonMouse=true;
            h.trace<<"view/control action="<<ctrl.action<<std::endl;
            switch(ctrl.action){
            case 7:case 8:case 9:case 10:case 11:case 12:case 13:case 14:case 15:case 16:case 17:case 18:case 19:case 20:case 21:case 22:case 23:case 24:case 25:case 26:case 27:case 28:case 29:cameraAction(ctrl.action,h);break;
            case 1:route()->fast=true;break;
            case 2:fallback=true;stop(h);break;
            case 3:route()->travel.finish=true;break;
            case 4:toggle();break;
            case 6:pendingAction="inset";break;
            case 5:if(director)pendingAction="cycle";else if(inCombat)battle.cycle=true;else{aimed=false;manual=0;}break;
            }
            return true;
        }
        if(cameraRig && cameraRig->active && finger && y>130 && y<510){
            if(!drag){drag=e.tfinger.fingerId;cameraFinger={e.tfinger.x,e.tfinger.y};cameraSpan=0;return true;}
            if(!cameraPinch && drag!=e.tfinger.fingerId){cameraPinch=e.tfinger.fingerId;cameraPinchPoint={e.tfinger.x,e.tfinger.y};cameraSpan=std::hypot(cameraFinger[0]-cameraPinchPoint[0],cameraFinger[1]-cameraPinchPoint[1]);return true;}
        }
        if((active || (inCombat && toggleVisible)) && !disabled && modern() && !drag && finger && x>342 && x<790 && y>80 && y<380){
            drag=e.tfinger.fingerId;
            return true;
        }
        return false;
    }
    bool canView(ChapterHost& h)const{
        return canObserve(h) || (modern() && observer.at("direct").get<bool>() && performing(h));
    }
    bool maskReported{};
    bool active{},disabled{},freeCursor{},owned{},fallback{},reported{},error{};
    void stop(ChapterHost& h){
        if(travelOpen)sendHandoff(h,route() && route()->travel.arrived?
            (route()->travel.finish?"skip":"arrived"):fallback?"fallback":"cancelled");
        if(!flight)return;
        flight->release(h);
        h.trace<<"view/modal release frames="<<flight->frames<<std::endl;
        flight.reset();
    }
    void release(){
        live::view="original";
        if(viewLease==&lease)viewLease=nullptr;
        if(owned){SDL_SetRelativeMouseMode(SDL_FALSE);owned=false;}
        lease.applied=false;
    }
    ~Impl(){closeCamera();requestBattleView=false;release();actors::reset();}
    void update(ChapterHost& h,Matrix& matrix){
        lease.applied=false;
        if(!canView(h) || !h.height || !h.width)return;
        if(cameraRig && cameraRig->active){(void)cameraProjection(h,matrix);return;}
        if(pilot.air){
            lease.camera=h.game_camera->RenderPose(float(h.width)/h.height,0,GameCameraFit::preserve_vertical_widescreen);
            pilot.air->camera(h,lease.camera);
            lease.slot=pilot.slot;lease.applied=true;matrix=projection(lease.camera);
            live::view="scene/control";
            return;
        }
        const bool scripted=director && !disabled;
        if(scripted && !cameraPolicy.is_object())return;
        const auto index=scripted?cameraPolicy.at("slot").get<unsigned>():*h.controller.State().actor;
        const auto& player=h.players.Slots().at(index);
        if(!player.actor)return;
        try{
            const auto aspect=float(h.width)/h.height;
            auto camera=h.game_camera->RenderPose(aspect,0,GameCameraFit::preserve_vertical_widescreen);
            if(!observer.is_null() && !disabled){
            if(anchor.actor!=player.actor.get() || index!=lease.slot){
                anchor={};
                anchor.bind(*player.actor,observer);
                eyeHeight=0;aimed=false;
                maskReported=false;
                lease.slot=index;
                h.trace<<"view/observer bind slot="<<index<<" bone="<<anchor.bone<<" mask="
                       <<anchor.hidden.size()<<"/"<<player.actor->mesh.draws.size()<<std::endl;
            }
            // actor.cpp::Skin uses column vectors and parent * child. Reversing
            // these rotates the entire player translation about the bone.
            const auto bone=(scripted && cameraPolicy.contains("sampled"))?cameraPolicy.at("sampled").get<Matrix>():
                            MultiplyActorMatrices(InstanceMatrix(player.position,player.rotation),
                                                  h.player_pose_frames.at(anchor.bone));
            auto offset=observer.at("offset").get<Vec>();
            if(modern()){
                const auto root=player.position;
                const auto raw=center(bone);
                const bool story=performing(h);
                const float yaw=std::atan2(camera.at[0],camera.at[2]);
                const float elevation=std::asin(std::clamp(camera.at[1],-1.f,1.f));
                const auto fov=observer.at("fov").get<float>();
                if(!aimed || storying!=story){
                    heading=yaw;pitch=observer.at("pitch").get<float>()*rad;
                    targetFov=fov;eyeHeight=0;aimed=true;storying=story;
                }else if(!story){
                    heading=yaw;pitch+=elevation-lastPitch;
                }
                lastPitch=elevation;
                if(!eyeHeight)eyeHeight=std::clamp(raw[1]-root[1],5.f,200.f);
                if(scripted){
                    if(cameraPolicy.value("reset",false)){pitch=observer.at("pitch").get<float>()*rad;heading=yaw;}
                    if(cameraPolicy.contains("target")){
                        const auto d=difference(checkedVec(cameraPolicy.at("target"),1000000),raw);
                        const float blend=bounded(cameraPolicy.at("blend"),0,1);
                        if(norm(d)>1 && !WorldSegmentBlocked(h.DisplayedScene(),raw,plus(raw,d))){
                            heading+=blend*std::remainder(std::atan2(d[0],d[2])-heading,360*rad);
                            pitch=std::lerp(pitch,std::atan2(d[1],std::hypot(d[0],d[2])),blend);
                        }
                    }
                    targetFov=std::lerp(targetFov,bounded(cameraPolicy.at("fov"),30,120),bounded(cameraPolicy.at("zoom"),0,1));
                }else if(story && SDL_GetTicks()-manual>1300){
                    auto target=h.game_camera->Pose().target;
                    const auto directed=target;
                    if(h.dialog && h.dialog->Visible()){
                        const auto& portrait=h.dialog->View().portrait.member;
                        float best=1e8f;
                        auto inspect=[&](Vec position,const std::string& model){
                            if(norm(difference(position,root))<12)return;
                            position[1]+=eyeHeight*.94f;
                            float score=norm(difference(position,directed))+.16f*norm(difference(position,root));
                            if(!model.empty() && portrait.find(model)!=std::string::npos)score*=.12f;
                            if(score<best){target=position;best=score;}
                        };
                        for(const auto& member:h.players.Slots())if(member.active)inspect(member.position,member.role.Text("RA_MODEL"));
                        if(h.scene_npcs)for(const auto& npc:h.scene_npcs->States())if(npc.active && npc.world_attached)
                            inspect(npc.position,npc.resource);
                    }
                    auto d=difference(target,raw);
                    if(norm(d)>15 && !WorldSegmentBlocked(h.DisplayedScene(),raw,target)){
                        heading+=.18f*std::remainder(std::atan2(d[0],d[2])-heading,360*rad);
                        pitch=std::lerp(pitch,std::atan2(d[1],std::hypot(d[0],d[2])),.18f);
                        const float zoom=std::clamp(2*std::atan(95.f/norm(d))/rad,30.f,fov);
                        targetFov=std::lerp(targetFov,zoom,.12f);
                    }
                }else targetFov=fov;
                pitch=std::clamp(pitch,-89*rad,86*rad);
                const float s=std::sin(heading),c=std::cos(heading);
                camera.at={s*std::cos(pitch),std::sin(pitch),c*std::cos(pitch)};
                camera.up={-s*std::sin(pitch),std::cos(pitch),-c*std::sin(pitch)};
                camera.right={c,0,-s};
                float lift=offset[1],ahead=offset[2];
                auto& collars=observer.at("collars");
                if(scripted){
                    lift+=bounded(cameraPolicy.at("lift"),-40,40);
                    ahead+=bounded(cameraPolicy.at("ahead"),-40,40);
                }else if(!story && std::find(collars.begin(),collars.end(),Spec(index))!=collars.end()){
                    float u=std::clamp((-pitch/rad-45.f)/36.f,0.f,1.f);
                    float smooth=u*u*(3.f-2.f*u);
                    lift+=smooth;ahead-=(6.3f-1.4f*std::clamp((fov-90.f)/20.f,0.f,1.f))*smooth;
                }
                if(!scripted && !story)ahead+=observer.at("stable").get<float>();
                const Vec head=story?raw:plus(root,{0,eyeHeight,0});
                camera.eye=plus(head,plus(scaled(camera.right,offset[0]),{s*ahead,lift,c*ahead}));
                if(WorldSegmentBlocked(h.DisplayedScene(),head,camera.eye))camera.eye=head;
            }else for(unsigned k=0;k<3;++k){
                camera.eye[k]=bone[12+k]+offset[0]*camera.right[k]+offset[1]*camera.up[k]+offset[2]*camera.at[k];
                if(!std::isfinite(camera.eye[k]))throw std::runtime_error("invalid bone position");
            }
            const float half=std::tan((modern()?targetFov:observer.at("fov").get<float>())*.5f*rad);
            camera.viewWindow={half,half/aspect};
            camera.nearPlane=std::min(1.f,camera.nearPlane);
            }else{anchor={};lease.slot=index;}
            if(layers.active())layers.sample(h,player,camera);
            matrix=projection(camera);
            lease.camera=camera;
            lease.applied=true;
            live::view="view/observer";
        }catch(const std::exception& e){
            h.trace<<"view/observer fallback "<<e.what()<<std::endl;
            error=true;
            release();
        }
    }
    Impl(){
        lease.adjust=[this](ChapterHost& h,Matrix& m){update(h,m);};
        lease.filter=[this](ActorAtomicAppearance original)->ActorAtomicAppearance{
            // Retain immutable draw indices, not pointers to the player or a transient mask.
            auto mask=anchor.hidden;
            if(director && cameraPolicy.is_object() && cameraPolicy.value("substitute",false))mask.clear();
            return [this,indices=std::move(mask),colors=layers.colors,original=std::move(original),scratch=std::vector<DrawAppearance>{}]
                    (const ActorAtomicContext& context)mutable->std::span<const DrawAppearance>{
                auto draws=original(context);
                if(indices.empty() && colors.empty())return draws;
                scratch.assign(draws.begin(),draws.end());
                for(std::size_t i=0;i<colors.size() && i<scratch.size();++i){
                    if(colors[i]==Vec{1,1,1} || !scratch[i].visible)continue;
                    for(unsigned k=0;k<3;++k)scratch[i].color[k]*=colors[i][k];
                    scratch[i].modulate_material=true;
                    if(!tinted){lease.host->trace<<"view/layers tint submitted index="<<i<<std::endl;tinted=true;}
                }
                for(auto index:indices)if(index<scratch.size() && scratch[index].visible){
                    scratch[index].visible=false;
                    if(!maskReported){
                        lease.host->trace<<"view/observer mask submitted index="<<index<<std::endl;
                        maskReported=true;
                    }
                }
                return scratch;
            };
        };
    }
    void tick(ChapterHost& h,SDL_Window* window,bool available,bool hidden){
        freeCast();
        if(!revision || *revision!=contentRevision){
            // A generation switch must not restart a borrowed journey at t=0.
            // Return the remaining flight to the native map until it lands.
            const bool retiring=bool(flight);
            resetInput(h);cameraInput.reset();closeCamera();cameraRig.reset();cameraOwner.clear();
            release();battle.stop();stop(h);anchor={};
            observer=nullptr;modal=nullptr;
            director={};travelProgram={};assembly.retire();assembly.logged.clear();
            output.reset();travelOpen=handing=insetReported=false;pendingAction.clear();cameraPolicy=nullptr;lastObserver.clear();
            revision=contentRevision;
            disabled=error=freeCursor=false;fallback=retiring;
            auto load=[&](std::string_view key,Spec& out){
                try{if(auto source=GetContent(key)){
                    auto doc=ReadView(key,source->text);
                    if(doc.at("schema")!=1){
                        const auto settings=Spec::parse(DevRequest(R"({"op":"status"})")).at("lock").at("settings");
                        if(settings.contains(source->package)){
                            const auto& values=settings.at(source->package);
                            for(auto name:{"fov","sensitivity","pitch","rate","wind","blades"})
                                if(doc.contains(name) && values.contains(name))doc[name]=values.at(name);
                            if(doc.contains("seats"))for(int i=0;i<3;++i){
                                auto name="seat"+std::to_string(i+1);
                                if(values.contains(name))doc["seats"][i]=values.at(name);
                            }
                            ValidateView(key,doc.dump());
                        }
                    }
                    if(doc.at("schema")==3){
                        if(key=="view/observer")director.bind(*source,doc,"camera.provider");
                        else travelProgram.bind(*source,doc,"travel.sample");
                    }
                    out=std::move(doc);
                }}
                catch(const std::exception& e){h.trace<<key<<" fallback "<<e.what()<<std::endl;}
            };
            load("view/observer",observer);load("view/modal",modal);
            try{if(auto source=GetContent("camera/input")){
                auto status=Spec::parse(DevRequest(R"({"op":"status"})"));
                auto& settings=status.at("lock").at("settings");auto input=CameraInput::Parse(source->text,false);
                if(settings.contains(source->package))input.unlimited=settings.at(source->package).value(input.setting,false);
                cameraInput=std::move(input);
            }}catch(const std::exception& e){h.trace<<"camera/input rejected "<<e.what()<<std::endl;cameraInput.reset();}
            try{if(auto camera=GetContent("camera/director")){
                cameraRig=CameraDirector::Parse(camera->text);cameraOwner=camera->package;cameraObstacles=true;
                auto status=Spec::parse(DevRequest(R"({"op":"status"})"));auto& settings=status.at("lock").at("settings");
                if(settings.contains(cameraOwner)){const auto& values=settings.at(cameraOwner);
                    if(!cameraRig->speedSetting.empty())cameraRig->speed=std::clamp(values.value(cameraRig->speedSetting,4)*.25f,.25f,2.f);
                    if(!cameraRig->obstaclesSetting.empty())cameraObstacles=values.value(cameraRig->obstaclesSetting,true);
                    if(!cameraRig->helpSetting.empty())cameraRig->helpSeconds=values.at(cameraRig->helpSetting).get<unsigned>();}
            }}
            catch(const std::exception& e){h.trace<<"camera/director rejected "<<e.what()<<std::endl;cameraRig.reset();cameraOwner.clear();}
            pilot.load(h);
            wardrobe.leader.bind();
            layers.load(h);tinted=false;
            // Preview sessions can start on the native camera without unloading
            // the observer. Only opt out if a visible toggle can restore it.
            if(modern() && std::getenv("PAL4_MOD_PREVIEW_NATIVE_CAMERA"))disabled=true;
        }
        if(!h.world_map.View().flying || !h.world_map.View().visible || h.graphics_handoff || h.graphics_abandoned){
            stop(h);fallback=false;
        }
        this->window=window;
        pilot.gate(h,available);
        if(pilot.air){
            try{
                pilot.air->prepareDraw(h);
                active=toggleVisible=false;release();lease.host=&h;viewLease=&lease;return;
            }catch(const std::exception& e){
                h.trace<<"scene/control fallback "<<e.what()<<std::endl;
                pilot.stop(h,"render");pilot.failed=true;
            }
        }
        try{sampleTravel(h,available);}
        catch(const std::exception& e){
            h.trace<<"travel.sample fallback "<<e.what()<<std::endl;
            fallback=true;stop(h);handing=false;
        }
        try{assembly.sample(h,layers.slots,layers.poses,(SDL_GetTicks()-layers.epoch)*.001f);}
        catch(const std::exception& e){
            assembly.retire();
            if(assembly.logged.insert(":unavailable").second)
                h.trace<<"view/assembly fallback "<<e.what()<<std::endl;
        }
        if(cameraInput){
            if(!available || !canObserve(h))resetInput(h);
            else if(h.game_camera && !(cameraRig && cameraRig->active)){
                const auto current=h.game_camera->Pose().requested_distance;
                if(cameraInput->valid){const auto next=cameraInput->Next(current,0,false,SDL_GetTicks());
                    if(std::abs(next-current)>.001f)h.game_camera->SetExplorationDistance(next);}
            }
        }
        if(cameraRig && cameraRig->active && (!available || !canObserve(h)))closeCamera();
        if(cameraRig && cameraRig->active){cameraAdvance();anchor={};battle.stop();requestBattleView=false;active=toggleVisible=true;release();lease.host=&h;viewLease=&lease;return;}
        // The reader is acquired once at battle creation. A disabled but
        // installed camera may be enabled mid-battle, so reserve its reader
        // without sampling while disabled.
        requestBattleView=modern() && !error;
        inCombat=modern() && h.application_states && h.application_states->CurrentStateId()==3u &&
                 !h.graphics_abandoned && !h.graphics_handoff && h.players.Prepared();
        canCameraControl=available && cameraRig && canObserve(h);
        toggleVisible=available && ((!observer.is_null() && (inCombat || canView(h))) || canCameraControl);
        if(toggleVisible && director && !disabled && !error){
            try{sampleCamera(h);}
            catch(const std::exception& e){h.trace<<"camera.provider fallback "<<e.what()<<std::endl;error=true;}
        }
        if(inCombat && !disabled && !error && available){
            active=false;release();battle.begin(h,observer);return;
        }
        if(combatViewLease==&battle.loan)battle.stop();
        // A provider yield must release the camera and pointer capture.
        active=!observer.is_null() && toggleVisible && !disabled && !error && (!director || cameraPolicy.is_object());
        if(!active && layers.active() && available && !error && canObserve(h)){
            release();lease.host=&h;viewLease=&lease;return;
        }
        if(!active){
            if(reported)h.trace<<"view/observer release"<<std::endl;
            reported=false;anchor={};release();return;
        }
        const bool capture=!hidden && !freeCursor && (director || !performing(h)) && SDL_GetNumTouchDevices()==0 &&
            (SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS) &&
            !(SDL_GetModState()&KMOD_ALT) && observer.at("capture").get<bool>();
        if(!capture && owned)release();
        if(capture && !owned && !SDL_GetRelativeMouseMode())owned=SDL_SetRelativeMouseMode(SDL_TRUE)==0;
        if(!reported)h.trace<<"view/observer lease relative="<<owned<<std::endl;
        reported=true;
        lease.host=&h;lease.applied=false;viewLease=&lease;
    }
};
ModalView::ModalView():impl_(std::make_unique<Impl>()){}
ModalView::~ModalView()=default;
void ModalView::attach(std::shared_ptr<DrawOverlayView> layer){impl_->ui=std::move(layer);}
void ModalView::overlay(){impl_->drawOverlay();}
bool ModalView::controlInput(const SDL_Event& event,ChapterHost& h){
    return impl_->pilot.input(event,h,impl_->window);
}
void ModalView::control(ChapterHost& h,float elapsed,bool available){
    auto& p=*impl_;
    if(!p.pilot.program)return;
    if(!p.revision || *p.revision!=contentRevision){p.pilot.stop(h,"generation");return;}
    if(auto* view=AppliedView(h))p.pilot.presented=view->camera;
    else p.pilot.presented.reset();
    p.pilot.run(h,elapsed,available,p.cameraInput.has_value());
}
void ModalView::tick(ChapterHost& h,SDL_Window* window,bool available,bool hidden){
    actors::tick(h);
    impl_->tick(h,window,available,hidden);
    impl_->wardrobe.tick(h);
}
bool ModalView::input(const SDL_Event& event,ChapterHost& h){
    auto& p=*impl_;
    p.pilot.passive(event,h);
    if(p.pilot.program && p.pilot.allowed && event.type==SDL_FINGERDOWN &&
       !actors::action(event,p.pilot.program.bindings,int(h.width),int(h.height)).empty())
        return p.pilot.input(event,h,p.window);
    if((event.type==SDL_WINDOWEVENT && event.window.event==SDL_WINDOWEVENT_FOCUS_LOST) ||
       event.type==SDL_APP_WILLENTERBACKGROUND){
        p.resetInput(h);p.closeCamera();p.release();p.drag.reset();p.button.reset();p.buttonMouse=false;
        p.battle.manual=p.battle.glancing=false;
        if(auto* r=p.route()){r->fast=false;r->wind.focus(false);}
    }
    if((event.type==SDL_WINDOWEVENT && event.window.event==SDL_WINDOWEVENT_FOCUS_GAINED) ||
       event.type==SDL_APP_DIDENTERFOREGROUND)
        if(auto* r=p.route())r->wind.focus(true);
    if(p.cameraInput && (!p.cameraRig || !p.cameraRig->active) && canObserve(h)){
        if(event.type==SDL_MOUSEBUTTONDOWN && event.button.button==SDL_BUTTON_LEFT &&
           (SDL_GetMouseState(nullptr,nullptr)&SDL_BUTTON_RMASK) && !(SDL_GetModState()&KMOD_CTRL)){
            p.cameraLeftConsumed=true;return true;
        }
        if(event.type==SDL_MOUSEBUTTONUP && event.button.button==SDL_BUTTON_LEFT && p.cameraLeftConsumed){p.cameraLeftConsumed=false;return true;}
        if(event.type==SDL_MOUSEBUTTONUP && event.button.button==SDL_BUTTON_RIGHT && p.cameraLeftConsumed){
            if(SDL_GetMouseState(nullptr,nullptr)&SDL_BUTTON_LMASK){SDL_Event down=event;down.type=SDL_MOUSEBUTTONDOWN;down.button.button=SDL_BUTTON_LEFT;down.button.state=SDL_PRESSED;
                if(SDL_PushEvent(&down)!=1)throw std::runtime_error("camera left handoff failed");}
            p.cameraLeftConsumed=false;
        }
    }
    if(p.cameraRig && p.cameraRig->active && event.type==SDL_MOUSEMOTION && (event.motion.state&SDL_BUTTON_RMASK)){
        p.cameraRig->adjust(event.motion.xrel*.03f,0,0,-event.motion.yrel*.03f,0,0,0,1);return true;
    }
    if(p.cameraRig && p.cameraRig->active && event.type==SDL_MOUSEWHEEL){p.cameraRig->adjust(0,0,0,0,float(event.wheel.y)*.25f,0,0,1);return true;}
    if(p.cameraInput && (!p.cameraRig || !p.cameraRig->active) && canObserve(h) && h.game_camera && !(SDL_GetModState()&KMOD_CTRL)){
        const bool reset=event.type==SDL_MOUSEBUTTONDOWN && event.button.button==SDL_BUTTON_MIDDLE;
        if(reset || event.type==SDL_MOUSEWHEEL){const auto current=h.game_camera->Pose().requested_distance;
            const float ticks=reset?0.f:(event.wheel.direction==SDL_MOUSEWHEEL_FLIPPED?-event.wheel.preciseY:event.wheel.preciseY);
            const auto next=p.cameraInput->Next(current,ticks,reset,SDL_GetTicks());
            // Next can advance a previous ease while processing a fresh wheel
            // tick. Publish that advance before another event samples the pose.
            if(next!=current)h.game_camera->SetExplorationDistance(next);
            return true;
        }
    }
    if(p.cameraRig && p.cameraRig->active && (event.type==SDL_KEYDOWN || event.type==SDL_KEYUP)){
        switch(event.key.keysym.scancode){case SDL_SCANCODE_J:case SDL_SCANCODE_L:case SDL_SCANCODE_I:case SDL_SCANCODE_K:
        case SDL_SCANCODE_U:case SDL_SCANCODE_O:case SDL_SCANCODE_N:case SDL_SCANCODE_M:case SDL_SCANCODE_MINUS:
        case SDL_SCANCODE_EQUALS:case SDL_SCANCODE_LEFTBRACKET:case SDL_SCANCODE_RIGHTBRACKET:
        case SDL_SCANCODE_SEMICOLON:case SDL_SCANCODE_APOSTROPHE:return true;default:break;}
    }
    if(p.cameraRig && event.type==SDL_KEYDOWN && !event.key.repeat){
        const auto k=event.key.keysym.sym;
        if(k==SDLK_INSERT){p.cameraAction(7,h);return true;}
        if(p.cameraRig->active){
            if(k>=SDLK_1 && k<=SDLK_9){p.cameraRig->select(int(k-SDLK_1));return true;}
            if(k==SDLK_t){p.cameraAction(10,h);return true;}if(k==SDLK_p){p.cameraAction(11,h);return true;}
            if(k==SDLK_y){p.cameraAction(12,h);return true;}if(k==SDLK_z){p.cameraAction(13,h);return true;}
            if(k==SDLK_x){p.cameraAction(14,h);return true;}if(k==SDLK_c){p.cameraAction(15,h);return true;}
            if(k==SDLK_h){p.cameraAction(27,h);return true;}if(k==SDLK_g){p.cameraAction(28,h);return true;}
            if(k==SDLK_b){p.cameraAction(29,h);return true;}
            if(k==SDLK_v){p.cameraAction(16,h);return true;}if(k==SDLK_r){p.cameraRig->select(p.cameraRig->selected);return true;}
            if(k==SDLK_COMMA){p.cameraRig->speed=std::max(.25f,p.cameraRig->speed-.25f);return true;}
            if(k==SDLK_PERIOD){p.cameraRig->speed=std::min(2.f,p.cameraRig->speed+.25f);return true;}
            if(k==SDLK_ESCAPE || (k>=SDLK_F1 && k<=SDLK_F7) || k==SDLK_F9){p.closeCamera();return false;}
        }
    }
    if(p.director && p.show() && !p.disabled && p.inCombat &&
       event.type==SDL_MOUSEMOTION && event.motion.which!=SDL_TOUCH_MOUSEID &&
       (event.motion.state&SDL_BUTTON_MMASK)){
        const auto speed=p.observer.at("sensitivity").get<float>()*.01f;
        p.battle.pan(event.motion.xrel*speed,-event.motion.yrel*speed);
        return true;
    }
    if(p.director && p.show() && !p.disabled){
        auto action=actors::action(event,p.director.bindings,int(h.width),int(h.height));
        if(!action.empty()){p.pendingAction=action;return true;}
    }
    if(p.pointer(event,h))return true;
    if(p.travelProgram && p.route()){
        auto action=actors::action(event,p.travelProgram.bindings,int(h.width),int(h.height));
        if(action=="skip"){p.route()->travel.finish=true;return true;}
        if(action=="map"){p.fallback=true;p.stop(h);h.trace<<"view/modal return to original"<<std::endl;return true;}
        if(action=="fast"){p.route()->fast=!p.route()->fast;return true;}
    }
    if(p.route() && (event.type==SDL_KEYDOWN || event.type==SDL_KEYUP)){
        auto key=event.key.keysym.sym;
        if(key==SDLK_LSHIFT || key==SDLK_RSHIFT){p.route()->fast=event.type==SDL_KEYDOWN;return true;}
        if(key==SDLK_ESCAPE || key==SDLK_RETURN){
            if(event.type==SDL_KEYDOWN)p.route()->travel.finish=true;
            return true;
        }
    }
    if(event.type==SDL_KEYDOWN && !event.key.repeat){
        const auto key=event.key.keysym.sym;
        if(key==SDLK_HOME && !p.observer.is_null() && (p.inCombat || p.canView(h))){
            p.toggle();
            return true;
        }
        if(key==SDLK_PAGEDOWN && p.inCombat && !p.disabled){p.battle.cycle=true;return true;}
        if(key==SDLK_PAGEDOWN && p.active){p.aimed=false;p.manual=0;return true;}
        if(key==SDLK_END && p.active){
            p.freeCursor=!p.freeCursor;if(p.freeCursor)p.release();
            return true;
        }
        if(key==SDLK_LALT || key==SDLK_RALT)p.release();
        if(key==SDLK_BACKSPACE && p.flight){
            p.fallback=true;p.stop(h);
            h.trace<<"view/modal return to original"<<std::endl;
            return true;
        }
    }
    if(p.flight && h.world_map.View().flying){
        if(event.type==SDL_MOUSEMOTION && (event.motion.state&SDL_BUTTON_RMASK)){
            p.flight->orbit+=event.motion.xrel*.006f;
            p.flight->lift=std::clamp(p.flight->lift+event.motion.yrel,20.f,900.f);
            return true;
        }
        if(event.type==SDL_FINGERMOTION){
            p.flight->orbit+=event.tfinger.dx*4.f;
            p.flight->lift=std::clamp(p.flight->lift+event.tfinger.dy*600.f,20.f,900.f);
            return true;
        }
    }
    if(event.type==SDL_MOUSEMOTION && p.owned && p.director && performing(h)){
        const auto speed=p.observer.at("sensitivity").get<float>()*.01f*rad;
        p.heading-=event.motion.xrel*speed;
        p.pitch=std::clamp(p.pitch-event.motion.yrel*speed,-89*rad,86*rad);p.manual=SDL_GetTicks();
        return true;
    }
    if(event.type==SDL_MOUSEMOTION && p.owned && canObserve(h)){
        float speed=p.modern()?p.observer.at("sensitivity").get<float>()*.01f:.25f;
        h.camera_yaw_input-=event.motion.xrel*speed;
        if(p.modern())p.pitch-=event.motion.yrel*speed*rad;
        else h.camera_pitch_input+=event.motion.yrel*speed;
        return true;
    }
    return false;
}
bool ModalView::allowsNativeCamera(ChapterHost& h)const{
    return !impl_->cameraInput && (!impl_->cameraRig || !impl_->cameraRig->active) && canObserve(h);
}
bool ModalView::cameraInputActive(ChapterHost& h)const{
    return impl_->cameraInput && (!impl_->cameraRig || !impl_->cameraRig->active) && canObserve(h);
}
bool ModalView::cameraTouchDistance(ChapterHost& h,int steps){
    if(!steps || !cameraInputActive(h) || !h.game_camera)return false;
    const auto current=h.game_camera->Pose().requested_distance;
    const auto next=impl_->cameraInput->Next(current,float(-steps),false,SDL_GetTicks());
    if(next!=current)h.game_camera->SetExplorationDistance(next);
    return true;
}
bool ModalView::draw(ChapterHost& h){
    auto& p=*impl_;
    const auto& map=h.world_map.View();
    if(p.modal.is_null() || p.fallback || !map.visible || !map.flying || !map.pending ||
       !h.scene_renderer || !h.players.Prepared() || ChapterStage(h) || h.graphics_handoff || h.graphics_abandoned)return false;
    try{
        if(!p.flight){
            p.flight=std::make_unique<Journey>();
            p.flight->init(h,p.modal,p.layers,p.output);
        }
        if(p.route())p.route()->output=p.output;
        p.flight->draw(h,p.modal);
        live::view="view/modal";
        return true;
    }catch(const std::exception& e){
        h.trace<<"view/modal fallback "<<e.what()<<std::endl;
        p.fallback=true;p.stop(h);
        return false;
    }
}
}
