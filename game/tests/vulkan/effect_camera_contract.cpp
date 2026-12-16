#include "gpu_test_readback.h"
#include "../../render/vulkan/sdl_vulkan_host.h"
#include "../../render/vulkan/vulkan_backend.h"
#include "../../render/vulkan/vulkan_render_device.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/combat_manager_over_events.h"
#include "core/combat/combat_prepare_playback_services.h"
#include "core/combat/system_owner.h"
#include "core/scripting/native_script_event_router.h"
#include "core/effects/effect_clump.h"
#include "core/effects/effect_group_renderer.h"
#include "core/effects/effect_rump_shadow.h"
#include "core/effects/portable_effect_camera_object.h"
#include "core/effects/effect_document.h"
#include "core/effects/effect_dynamic_strip.h"
#include "core/effects/effect_nested.h"
#include "core/effects/effect_queue_order.h"
#include "core/effects/effect_particle.h"
#include "core/effects/effect_playback.h"
#include "core/effects/native_effect_sound.h"
#include "core/effects/world_uv_animation.h"
#include "core/scene/arena_source.h"
#include "core/scene/gob_effect_instance.h"
#include "core/session/gameplay_crt_random.h"
#include "core/resources/package.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <optional>
#include <stdexcept>

using namespace pal4::portable;
using namespace pal4::vulkan;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}

// Exercise the original combat_over route instead of spawning CA47 by name.
void CheckVictoryCamera(EffectPlayback& playback,GameplayCrtRandom& random,
                        IEffectCameraObjectRenderFactory& factory,RenderDevice& device){
    struct Settings final : ICombatPrepareSettings {
        bool Available() const noexcept override {return true;}
        std::uint32_t ReadWord(std::uint32_t) override {throw std::logic_error("victory read opening settings");}
        std::optional<std::string> ResolveEffectName(std::uint32_t) override {return {};}
    } settings;
    ChapterCombatSystemOwner system;
    pal4::NativeScriptEventRouter router;
    CombatActorManagerIdentity manager(system,playback);
    struct Drain {EffectPlayback& effects;~Drain(){effects.Clear();}} drain{playback};
    CombatPreparePlaybackServices services(manager.Token(),playback,random,settings);
    CombatManagerOverEvents over(system,manager,services,router);
    auto& memory=system.Memory();
    const auto payload=memory.Allocate(4u);
    const auto dispatch=[&](unsigned result,bool quick){
        system.Frame().inactive=quick;
        memory.WriteDword(payload,result);
        Check(router.Dispatch("combat_over",payload)==1u,"missing combat_over camera listener");
    };
    dispatch(0,false);dispatch(2,false);dispatch(1,true);
    Check(!playback.ActiveCount(),"non-victory or quick battle started a camera");
    dispatch(1,false);
    (void)memory.Free(payload);
    Check(playback.ActiveCount()==1 && playback.ActiveCount("CA47")==1,"victory did not start CA47");
    unsigned movements=0;
    for(unsigned tick=0;tick<240 && playback.ActiveCount();++tick){
        const auto before=device.observedCamera().value();
        playback.SetSceneCamera(before);
        playback.Advance(1.f/60.f);
        factory.ApplyPendingCameraOverrides(device);
        if(device.observedCamera().value().eye!=before.eye)++movements;
    }
    std::cout<<"combat_over CA47 moving frames="<<movements<<'\n';
    Check(movements>1,"CA47 track did not animate the camera");
    over.Close();
    Check(!router.SubscriptionCount() && !memory.ReadDword(manager.Token()+320u) &&
          !memory.ReadDword(manager.Token()+324u),"victory listener survived teardown");
}

unsigned VisibleTm06ClumpShadows(const EffectDialog& dialog) {
    unsigned mask{};
    const auto& sequence=dialog.Sequence();
    for(std::size_t i=0;i<sequence.ObjectCount();++i){
        if(const auto* nested=sequence.Nested(i))
            if(const auto* child=nested->Child()) mask|=VisibleTm06ClumpShadows(*child);
        const auto* shadow=sequence.Shadow(i);
        if(!shadow)continue;
        for(std::size_t j=0;j<shadow->ChildCount();++j){
            if(!dialog.ShadowQueued(i,j))continue;
            const auto* copy=shadow->ClumpChild(j);
            if(!copy||!copy->Visible())continue;
            Check(copy!=sequence.Clump(i) && !copy->Model().mesh.draws.empty(),
                  "H_TM06.2 shadow does not have its own real clump");
            Check(std::ranges::all_of(copy->Transform(),[](float v){return std::isfinite(v);}),
                  "H_TM06.2 shadow matrix is not finite");
            const auto name=sequence.ObjectName(i);
            if(name=="mx") mask|=1u;
            if(name=="mx1") mask|=2u;
            if(name=="mx2") mask|=4u;
        }
    }
    return mask;
}

struct MutedEffectSound final : pal4::INativeEffectSound {
    std::uint32_t Play(std::string_view,bool,bool,const std::array<float,3>&,float,float) override{return 0;}
    bool Exists(std::uint32_t) override{return false;}
    bool Playing(std::uint32_t) override{return false;}
    bool Stop(std::uint32_t) override{return false;}
    bool SetPosition(std::uint32_t,const std::array<float,3>&) override{return false;}
};

void InspectH102(const EffectSequence& sequence,bool& aimed,bool& drawable){
    const auto finite=[](float value){return std::isfinite(value);};
    for(std::size_t i=0;i<sequence.ObjectCount();++i){
        if(const auto* nested=sequence.Nested(i)){
            Check(std::ranges::all_of(nested->Transform(),finite),"H_102 produced a non-finite child transform");
            const auto name=sequence.ObjectName(i);
            if(name=="rq2" || name=="rq")
                aimed|=(nested->State().words[32]&0xffu)!=0u && nested->Rotation()!=Point3{};
            if(const auto* child=nested->Child())InspectH102(child->Sequence(),aimed,drawable);
        }
        if(const auto* particle=sequence.Particle(i);particle && particle->Visible()){
            const auto vertices=particle->Snapshot();
            for(const auto& vertex:vertices)
                Check(std::ranges::all_of(vertex.position,finite),"H_102 produced a non-finite particle vertex");
            drawable|=!vertices.empty();
        }
    }
}

using TrackPositions=std::array<Point3,2>;
std::optional<TrackPositions> FindBossTracks(const EffectSequence& sequence){
    Check(sequence.ObjectCount()==1 && sequence.ObjectName(0)=="rq","H_B12 effect hierarchy changed");
    const auto* nested=sequence.Nested(0);
    Check(nested!=nullptr,"H_B12 has no nested effect");
    if(!nested->Child())return std::nullopt;
    const auto& child=nested->Child()->Sequence();
    Check(child.ObjectCount()==16 && child.ObjectName(12)=="tdtd" && child.ObjectName(13)=="tdtd",
          "H_B12 track strip indices changed");
    const auto* first=child.DynamicStrip(12);
    const auto* second=child.DynamicStrip(13);
    Check(first && second && first!=second,"H_B12 did not create both original track strips");
    return TrackPositions{first->Position(),second->Position()};
}

void CheckOriginalQ10Uv(const std::filesystem::path& game_data){
    ArenaSource source(game_data);
    const auto world=source.ReadOriginalWorld("Q10","Q10");
    const auto sky=source.ReadOriginalEnvironment("Q10","Q10","sky");
    Check(!world.uv_dictionary && world.uv_bindings && std::ranges::any_of(world.uv_bindings->materials,
        [](const auto& slots){return std::ranges::find(slots,"tyfault")!=slots.end();}),
        "Q10 fixture lost the original unbacked BSP material slot");
    Check(bool(sky.uv_dictionary),"Q10 fixture has no original sky sidecar");
    const std::array layers{WorldUvLayer{"sky",&sky}};
    WorldUvAnimations animation(world,layers,[](std::string_view){return std::nullopt;});
    const auto before=animation.Capture();
    Check(animation.ReadyForRender() && animation.Appearance("").empty() && !before[0] && before[5],
          "Q10 should render with a static BSP and an animated sky schema");
    animation.Advance(.1f);
    const auto after=animation.Capture();
    Check(!after[0] && after[5] && animation.Appearance("sky").size()==sky.draws.size(),
          "Q10 sky appearance did not match the original sky geometry");
    bool advanced=false;
    for(std::size_t i=0;i<before[5]->materials.size();++i){
        const auto& material=before[5]->materials[i];
        const auto slot=std::ranges::find(material.slots,"Material #1717");
        if(slot!=material.slots.end()){
            const auto index=static_cast<std::size_t>(slot-material.slots.begin());
            advanced|=material.times[index]!=after[5]->materials[i].times[index];
        }
    }
    Check(advanced,"Q10 sky did not advance its original Material #1717 animation");
    std::cout<<"Q10 original static BSP UV slot and live sky UVA passed\n";
}
}
int main(int argc,char** argv) try {
    const bool recovery=argc==5 && std::string_view(argv[4])=="--effect-recovery";
    const bool q10=argc==5 && std::string_view(argv[4])=="--q10-world-uv";
    const bool camera_message=argc==5 && std::string_view(argv[4])=="--htm06-camera-message";
    const bool cylinder_shadow=argc==5 && std::string_view(argv[4])=="--hb18-cylinder-shadow";
    const bool nested_slow=argc==5 && std::string_view(argv[4])=="--hth06-nested-slow";
    Check(argc==4 || recovery || q10 || camera_message || cylinder_shadow || nested_slow,
        "usage: effect-camera-contract VERT_SPV FRAG_SPV GAME_DATA "
        "[--effect-recovery|--q10-world-uv|--htm06-camera-message|--hb18-cylinder-shadow|--hth06-nested-slow]");
    SDL_SetMainReady();Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());
    struct SdlScope {~SdlScope(){SDL_Quit();}} sdl;
    const std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("PAL4 Vulkan effect camera",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,
            320,240,SDL_WINDOW_VULKAN|SDL_WINDOW_HIDDEN),SDL_DestroyWindow);
    Check(bool(window),SDL_GetError());
    auto host=CreateSdlHost(window.get());auto backend=CreateVulkanBackend(*host,argv[1],argv[2]);
    auto& device=backend->device();RenderCamera camera;camera.nearPlane=1.f;camera.farPlane=10000.f;
    std::string error;Check(device.setCamera(camera,error),error.c_str());
    if(q10){CheckOriginalQ10Uv(argv[3]);return 0;}
    std::ifstream file(std::filesystem::path(argv[3])/"effect.cpk",std::ios::binary);
    Check(bool(file),"original effect.cpk missing");PackageReader package(file);
    const EffectMemberReader read=[&](std::string_view name){return package.ReadIfPresent(name);};
    EffectDocuments documents(read);EffectTextures textures(read);GameplayCrtRandom random;random.Seed(1u);
    ParticleCounts particles;EffectObjectCounts objects;MutedEffectSound sound;
    EffectPlayback playback([&](std::string_view name){return ReadEffectPlan(*documents.Load(name));},textures,random,particles,objects,&sound);
    std::uint32_t cameras{};auto factory=backend->createEffectCameraHosts(playback.GroupToken(),cameras);
    Check(bool(factory),"Vulkan effect camera factory missing");playback.BindCameraHosts(*factory);
    if(recovery){
        playback.BindArenaMessages();
        playback.BindScaleReceiver(&playback,[](std::int32_t,float){});
        playback.SetSceneCamera(camera);
        CheckVictoryCamera(playback,random,*factory,device);
        factory->ApplyPendingCameraOverrides(device);
        Check(factory->CanRetire(),"victory camera retained after clear");
        Check(device.setCamera(camera,error),error.c_str());
        playback.SetSceneCamera(camera);
        for(const auto* name:{"CA49","H_B14_X01_J","H_190","H_191","H_460_X01.1","H_519_X01.1",
                              "H_B12_X01_4","H_B12_X03_2","H_TH04_2","H_TY06_3.1",
                              "H_XS003","H_B07_X02_1","H_215","H_216","H_217","H_218"}){
            const auto issue=playback.SupportIssue(name);
            Check(issue.empty(),issue.c_str());
            const auto handle=playback.CreateAt(name,{0,1,1},1,false);
            Check(playback.Contains(handle),"effect did not start");
            for(unsigned tick=0;tick<240 && playback.Contains(handle);++tick){
                const auto before=device.observedCamera().value();
                playback.SetSceneCamera(before);
                playback.Advance(1.f/60.f);
                factory->ApplyPendingCameraOverrides(device);
                if(std::string_view(name)=="H_TY06_3.1" && tick>=6 && tick<=55){
                    // The child starts its own absolute camera after the parent's
                    // inherited one. Its smooth descent must not receive the
                    // earlier 10-unit wobble in addition to the base pose.
                    const auto dy=before.eye[1]-device.observedCamera().value().eye[1];
                    Check(dy>0.f && dy<1.f,"nested base camera retained the earlier wobble");
                }
                if(tick==180 && (std::string_view(name)=="CA49" || std::string_view(name)=="H_B14_X01_J")){
                    // New base camera is in slot 0, the outgoing slot starts
                    // earlier and still reports running for several ticks.
                    const auto x=device.observedCamera().value().eye[0];
                    Check(std::string_view(name)=="CA49" ? x>400.f : x < -200.f,
                          "camera cut was delayed by object index order");
                }
                if(tick==59 && std::string_view(name)=="H_B07_X02_1"){
                    const auto eye=device.observedCamera().value().eye;
                    // PAL4.exe at 954 ms: (-82.57,140.88,415.91) relative
                    // to the fixture origin. One second is a little further.
                    Check(eye[0]>-86 && eye[0]<-74 && eye[1]>138 && eye[1]<145 &&
                          eye[2]>413 && eye[2]<420,"camera revolution became a linear approach");
                }
            }
            playback.Clear();
            factory->ApplyPendingCameraOverrides(device);
            Check(factory->CanRetire(),"effect camera retained after clear");
            Check(device.setCamera(camera,error),error.c_str());
            playback.SetSceneCamera(camera);
        }
        // At 2295 ms Start and Stop share a tick. Test both observed
        // sibling orders: only an earlier Stop belongs in the snapshot.
        for(bool stop_first:{false,true}){
            auto initial=camera;
            initial.eye={7,48,-250};
            Check(device.setCamera(initial,error),error.c_str());
            playback.SetSceneCamera(initial);
            const auto handoff=playback.CreateAt("H_B14_X02",{7,49,1},1,false);
            ScopedEffectQueueOrder::Earlier schedule;
            const auto append=[&](auto&& self,const EffectDialog& parent,
                                  std::vector<std::size_t> path)->void{
                const auto& seq=parent.Sequence();
                for(std::size_t i=0;i<seq.ObjectCount();++i){
                    auto slot=i;
                    if(path.empty() && stop_first && (i==0 || i==3))slot=3-i;
                    if(const auto* branch=seq.Nested(slot)){
                        path.push_back(slot);
                        schedule.order.push_back(path);
                        if(branch->Child())self(self,*branch->Child(),path);
                        path.pop_back();
                    }
                }
            };
            append(append,*playback.Dialog(handoff),{});
            const ScopedEffectQueueOrder queue(schedule);
            auto saved=initial.eye;
            for(unsigned frame=1;frame<=216;++frame){
                Check(playback.Contains(handoff),"camera hand-off effect retired early");
                playback.Advance(.017f);
                factory->ApplyPendingCameraOverrides(device);
                const auto pose=device.observedCamera().value();
                playback.SetSceneCamera(pose);
                if(frame==135)Check(pose.eye[2]==-249,"incoming camera offset lost at hand-off");
                if(frame==134 && !stop_first)saved=pose.eye;
                if(frame>=208)Check(pose.eye==saved,"camera did not restore the hand-off snapshot");
            }
            playback.Clear();
            factory->ApplyPendingCameraOverrides(device);
            Check(factory->CanRetire(),"hand-off retained a camera");
        }
        // The second H_102 camera starts on a tick that also wobbles the
        // first. Its saved transform must precede that tick's pending deltas.
        auto initial=camera;
        initial.eye={5000,1000,-250};
        Check(device.setCamera(initial,error),error.c_str());
        playback.SetSceneCamera(initial);
        const auto fire=playback.CreateAt("H_102",{5000,1001,1},1,false);
        Check(playback.Contains(fire),"H_102 camera replay failed to start");
        std::optional<RenderCamera> saved;
        for(unsigned tick=0;tick<190;++tick){
            const auto before=device.observedCamera().value();
            playback.SetSceneCamera(before);
            playback.Advance(0.017f);
            factory->ApplyPendingCameraOverrides(device);
            const auto after=device.observedCamera().value();
            if(before.eye[2]==-246.f && after.eye[2]==-245.f) saved=before;
        }
        Check(saved && saved->eye==device.observedCamera().value().eye,
              "H_102 restored a camera with a pending wobble");
        playback.Clear();
        factory->ApplyPendingCameraOverrides(device);
        Check(factory->CanRetire(),"nested H_102 camera did not retire");
        std::cout<<"Original effect recovery and retirement passed\n";
        return 0;
    }
    if(nested_slow){
        playback.BindArenaMessages();
        playback.SetSceneCamera(camera);
        float frame_scale=1.f;std::vector<float> scales;
        playback.BindScaleReceiver(&frame_scale,[&](std::int32_t,float value){frame_scale=value;scales.push_back(value);});
        const auto issue=playback.SupportIssue("H_TH06");Check(issue.empty(),issue.c_str());
        auto effect=playback.CreateUnpausedAt("H_TH06",{19,31,47},1);
        Check(playback.Contains(effect) && playback.BeginWaiting(effect),"H_TH06 effect did not start");
        for(unsigned frame=0;frame<900 && playback.Contains(effect) && scales.size()<5;++frame){
            playback.Advance(1.f/60);
            factory->ApplyPendingCameraOverrides(device);
        }
        const std::array<float,5> expected{0.2f,1.f,0.05f,0.9f,1.f};
        Check(scales.size()==expected.size(),"H_TH06 nested camera slow-motion dispatch count differs");
        for(std::size_t i=0;i<expected.size();++i)
            Check(std::abs(scales[i]-expected[i])<0.0001f,"H_TH06 nested camera slow-motion order differs");
        Check(frame_scale==1.f,"H_TH06 did not restore live combat frame scale");
        playback.Clear();factory->ApplyPendingCameraOverrides(device);
        playback.UnbindScaleReceiver(&frame_scale);
        Check(cameras==0 && particles.instances==0 && objects.cylinders==0 && factory->CanRetire(),"H_TH06 effect owners leaked");
        std::cout<<"Original H_TH06 nested slow-motion receiver passed\n";return 0;
    }
    if(cylinder_shadow){
        playback.BindArenaMessages();
        playback.SetSceneCamera(camera);
        EffectGroupRenderer shadow_renderer(*backend);
        for(const auto* resource:{"H_B18_X02","H_B18_X01_1"}){
            const auto issue=playback.SupportIssue(resource);Check(issue.empty(),issue.c_str());
            auto effect=playback.CreateUnpausedAt(resource,{19,31,47},1);
            Check(playback.Contains(effect) && playback.BeginWaiting(effect),"H_B18 effect did not start");
            bool visible_cylinder=false;
            bool shadow_drawn=false;
            unsigned triple_pool_mask=0;
            for(unsigned frame=0;frame<900 && playback.Contains(effect);++frame){
                playback.Advance(1.f/60);
                factory->ApplyPendingCameraOverrides(device);
                if(const auto* dialog=playback.Dialog(effect)){
                    std::function<void(const EffectDialog&)> inspect=[&](const EffectDialog& current){
                        const auto& sequence=current.Sequence();
                        for(std::size_t i=0;i<sequence.ObjectCount();++i){
                            if(const auto* nested=sequence.Nested(i))if(const auto* child=nested->Child())inspect(*child);
                            if(!sequence.Cylinder(i))continue;
                            // Original rq ObjectList has three distinct yzt.3
                            // instances at 16, 17 and 18, not three tasks on one object.
                            const bool is_yzt=sequence.ObjectName(i)=="yzt.3" && i>=16 && i<=18;
                            const unsigned instance=is_yzt?static_cast<unsigned>(i-16):0;
                            for(std::size_t pool=0;pool<sequence.ShadowCount(i);++pool){
                                const auto* shadow=sequence.ShadowAt(i,pool);
                                for(std::size_t child=0;child<shadow->ChildCount();++child){
                                    if(!current.ShadowQueued(i,pool*1024u+child))continue;
                                    const auto visual=shadow->Child(child);
                                    if(visual.visible && !visual.mesh.draws.empty()){
                                        visible_cylinder=true;
                                        if(is_yzt && instance<3)triple_pool_mask|=1u<<instance;
                                    }
                                }
                            }
                        }
                    };
                    inspect(*dialog);
                    if(visible_cylinder && !shadow_drawn){
                        shadow_renderer.Prepare(playback,CurrentViewProjection(device),camera.eye);
                        Check(device.beginFrame({17,34,51,255},error),error.c_str());
                        Check(shadow_renderer.Draw()>0,"H_B18 shadow frame submitted no Vulkan geometry");
                        Check(device.endFrame(error),error.c_str());
                        Check(device.present(error),error.c_str());
                        shadow_drawn=true;
                    }
                }
            }
            Check(visible_cylinder && shadow_drawn,"H_B18 original cylinder shadow never became drawable");
            if(std::string_view(resource)=="H_B18_X01_1" && triple_pool_mask!=7u)
                throw std::runtime_error("H_B18_X01_1 cylinder shadow instance mask="+std::to_string(triple_pool_mask)+" (expected 7)");
            if(std::string_view(resource)=="H_B18_X01_1"){
                const auto plan=ReadEffectPlan(*documents.Load(resource));
                const auto persistent=std::ranges::any_of(plan.task_parameters,[](const auto& task){
                    const auto* duration=task.FindAttribute("Attr_Task_Expect_Time");
                    return task.name=="PlayEffectTask" && duration && duration->ToFloat(0.f)==-1.f;
                });
                Check(persistent && playback.Contains(effect),"H_B18_X01_1 persistent owner task changed");
                // Match CombatAnimationCommandOwner::ReleaseTask's non-forced release.
                playback.Release(effect,false);
                Check(!playback.Contains(effect),"H_B18_X01_1 owner release failed");
            }else{
                Check(!playback.Contains(effect),"H_B18_X02 did not retire naturally");
            }
            playback.Clear();factory->ApplyPendingCameraOverrides(device);
            Check(cameras==0 && particles.instances==0 && objects.cylinders==0 && factory->CanRetire(),"H_B18 effect owners leaked");
        }
        // Exercise the actual nested Dialog teardown with a non-identity root.
        // Stop follows the same EffectHandle::UpdateContent path as a scene
        // effect hidden by its owning GOB.
        for(const auto* resource:{"H_B18_X02","H_B18_X01_1"}){
            auto effect=playback.CreateUnpausedAt(resource,{19,31,47},1);
            Check(playback.Contains(effect) && playback.BeginWaiting(effect),"nested detach effect did not start");
            for(unsigned frame=0;frame<285 && playback.Contains(effect);++frame){
                playback.Advance(1.f/60);
                factory->ApplyPendingCameraOverrides(device);
            }
            Check(playback.Contains(effect),"nested detach resource retired too early");
            playback.Stop(effect);
            Check(!playback.Contains(effect),"nested detach effect remained active");
            for(unsigned frame=0;frame<600 && playback.PendingCount();++frame){
                playback.Advance(1.f/60);
                factory->ApplyPendingCameraOverrides(device);
            }
            Check(!playback.PendingCount(),"nested detach pending effects did not retire");
            playback.Clear();factory->ApplyPendingCameraOverrides(device);
            Check(cameras==0 && particles.instances==0 && objects.cylinders==0 && factory->CanRetire(),"nested detach owners leaked");
        }
        // Q06H func2028: original GOB parameters and the shared visibility path.
        const auto gob=[&](std::string name,Point3 position){
            return std::make_unique<GobEffectInstance>(GobEffectParameters{std::move(name),1,0,1},InstanceMatrix(position,0.f),playback);
        };
        auto j003=gob("H_112",{1388.82f,163.476f,685.413f});
        auto j004=gob("H_112",{1341.9f,162.476f,680.484f});
        auto j005=gob("H_112",{1252.77f,158.476f,726.764f});
        auto j006=gob("H_131",{1350.19f,130.976f,828.862f});
        j006->SetVisible(true);
        for(auto* object:{j005.get(),j004.get(),j003.get()}){
            object->SetVisible(true);
            Check(object->Visible() && playback.Contains(object->Handle()),"Q06H GOB effect failed to show");
            for(unsigned frame=0;frame<6;++frame)playback.Advance(1.f/60);
        }
        for(unsigned frame=0;frame<186;++frame)playback.Advance(1.f/60);
        // Reproduce an attached active GOB whose Dialog task container has
        // already stopped: native StopPlayback(false) leaves its parent frame.
        auto* stopped=const_cast<EffectDialog*>(playback.Dialog(j005->Handle()));
        Check(stopped && stopped->RuntimeWord(172u)!=0u,"Q06H test Dialog root missing");
        (void)stopped->Stop(false);
        Check(!stopped->HasTasks() && playback.Contains(j005->Handle()),"Q06H test did not preserve the active no-task owner");
        const auto world_before=stopped->WorldTransform();
        for(auto* object:{j005.get(),j003.get(),j004.get(),j006.get()}){
            object->SetVisible(false);
            Check(!object->Visible() && !playback.Contains(object->Handle()),"Q06H GOB effect failed to hide");
            if(object==j005.get())Check(stopped->WorldTransform()==world_before,"Q06H detached GOB did not preserve its world transform");
        }
        for(unsigned frame=0;frame<600 && playback.PendingCount();++frame)playback.Advance(1.f/60);
        Check(!playback.PendingCount(),"Q06H hidden GOB effects did not retire");
        playback.Clear();factory->ApplyPendingCameraOverrides(device);
        Check(cameras==0 && particles.instances==0 && objects.cylinders==0 && factory->CanRetire(),"Q06H GOB effect owners leaked");
        std::cout<<"Original H_B18 cylinder shadows and Q06H GOB effect retirement passed\n";return 0;
    }
    if(camera_message){
        const auto plan=ReadEffectPlan(*documents.Load("H_TM06.1"));
        Check(plan.task_ids.size()>7 && plan.task_parameters.size()>7 && plan.task_ids[7]==2 &&
              plan.object_ids.size()>2 && plan.object_ids[2]=="JT" &&
              plan.task_parameters[7].name=="MessageTask","original H_TM06.1 camera task binding changed");
        EffectPlayback::Handle attack{},target{};
        EffectGroupRenderer renderer(*backend);
        unsigned frame{},impact_frame{},cast_messages{},target_messages{},shadow_mask{};
        bool shadow_frame_drawn=false;
        playback.BindMessageListener(&playback,[&](auto handle,std::string_view name){
            Check(name=="ATK","original H_TM06 attack message changed");
            if(handle.id==attack.id && handle.system==attack.system){
                Check(++cast_messages==1,"JT delivered a duplicate caster impact");
                impact_frame=frame;
                // 5521's caster ATK starts TARGET_EF on the opponent; its
                // own ATKs are impacts, not additional target-effect casts.
                target=playback.CreateUnpausedAt("H_TM06.2",{19,31,47},1);
                Check(playback.Contains(target) && playback.BeginWaiting(target),
                      "caster ATK did not start the genuine H_TM06.2 target effect");
            }else{
                Check(handle.id==target.id && handle.system==target.system,
                      "target message did not reach the original effect owner");
                ++target_messages;
            }
        });
        for(const auto* resource:{"H_TM06.1","H_TM06.2"}){
            const auto issue=playback.SupportIssue(resource);Check(issue.empty(),issue.c_str());
        }
        playback.SetSceneCamera(camera);
        attack=playback.CreateUnpausedAt("H_TM06.1",{19,31,47},1);
        Check(playback.Contains(attack) && cameras>0 && playback.BeginWaiting(attack),"H_TM06.1 camera did not start");
        for(frame=1;frame<=900 && (playback.Contains(attack)||playback.Contains(target));++frame){
            playback.Advance(1.f/60);
            factory->ApplyPendingCameraOverrides(device);
            if(const auto* dialog=playback.Dialog(target)){
                const auto visible=VisibleTm06ClumpShadows(*dialog);
                if((visible & ~shadow_mask)!=0){
                    const auto view=CurrentViewProjection(device);
                    renderer.Prepare(playback,view,camera.eye);
                    Check(device.beginFrame({17,34,51,255},error),error.c_str());
                    Check(renderer.Draw()>0,"H_TM06.2 did not submit actual Vulkan geometry");
                    Check(device.endFrame(error),error.c_str());
                    Check(device.present(error),error.c_str());
                    shadow_frame_drawn=true;
                }
                shadow_mask|=visible;
            }
        }
        Check(cast_messages==1 && impact_frame>=161 && impact_frame<=164,
              "camera did not deliver original ATK at 2.7 seconds exactly once");
        Check(target_messages==2 && shadow_mask==7u && shadow_frame_drawn,
              "H_TM06.2 did not deliver both impacts and exercise all three real ClumpObject shadows");
        Check(!playback.Contains(attack) && !playback.Contains(target) && playback.PendingCount()==0,
              "original 5521 caster/target effects did not finish and retire");
        playback.Clear();factory->ApplyPendingCameraOverrides(device);playback.UnbindMessageListener(&playback);
        Check(cameras==0 && particles.instances==0 && objects.cylinders==0 && factory->CanRetire(),"H_TM06 owners did not retire");
        std::cout<<"Original 5521 JT ATK, H_TM06.2 impacts, ClumpObject shadows and retirement passed\n";return 0;
    }
    playback.BindArenaMessages();
    const auto issue=playback.SupportIssue("H_082");Check(issue.empty(),issue.c_str());
    auto effect=playback.Create("H_082",1,false);Check(playback.Contains(effect) && cameras>0,"original H_082 did not create camera owners");
    playback.Advance(0.016f);factory->ApplyPendingCameraOverrides(device);
    GpuTestReadback readback(*host);readback.Allocate();
    Check(device.beginFrame({17,34,51,255},error),error.c_str());
    Check(device.endFrame(error),error.c_str());readback.Record();Check(device.present(error),error.c_str());host->WaitIdle();
    Check(!readback.ReadRgb().empty(),"Vulkan camera frame readback missing");
    playback.Release(effect,true);playback.Clear();factory->ApplyPendingCameraOverrides(device);
    Check(cameras==0 && particles.instances==0 && objects.cylinders==0 && factory->CanRetire(),"effect camera owners did not retire");

    const auto aim_issue=playback.SupportIssue("H_102");Check(aim_issue.empty(),aim_issue.c_str());
    playback.SetSceneCamera(camera);
    auto aim=playback.CreateUnpausedAt("H_102",{19,31,47},1);
    Check(playback.Contains(aim) && playback.BeginWaiting(aim),"H_102 did not start");
    bool aimed=false,drawable=false;
    for(unsigned frame=0;frame<600 && playback.Contains(aim) && !(aimed && drawable);++frame){
        playback.Advance(1.f/60);
        factory->ApplyPendingCameraOverrides(device);
        if(const auto* dialog=playback.Dialog(aim))InspectH102(dialog->Sequence(),aimed,drawable);
    }
    Check(aimed && drawable,"H_102 did not aim its nested effects and emit particles");
    playback.Clear();factory->ApplyPendingCameraOverrides(device);
    Check(cameras==0 && particles.instances==0 && objects.cylinders==0 && factory->CanRetire(),"H_102 did not retire");

    const auto track_issue=playback.SupportIssue("H_B12_X01_2.1");Check(track_issue.empty(),track_issue.c_str());
    auto track=playback.CreateUnpausedAt("H_B12_X01_2.1",{19,31,47},1);
    Check(playback.Contains(track) && playback.BeginWaiting(track),"H_B12_X01_2.1 did not start");
    std::optional<TrackPositions> start;
    std::array<bool,2> moved{};
    const auto finite=[](float value){return std::isfinite(value);};
    for(unsigned frame=0;frame<600 && playback.Contains(track) && !(moved[0] && moved[1]);++frame){
        const auto* dialog=playback.Dialog(track);
        if(const auto positions=FindBossTracks(dialog->Sequence())){
            if(!start)start=positions;
            for(unsigned i=0;i<positions->size();++i){
                const auto& p=(*positions)[i];
                Check(std::ranges::all_of(p,finite),"DynamicStrip track position is non-finite");
                moved[i]|=p!=(*start)[i];
            }
        }
        playback.Advance(1.f/60);
    }
    Check(moved[0] && moved[1],"H_B12_X01_2.1 did not move both original track strips");
    playback.Clear();factory->ApplyPendingCameraOverrides(device);
    Check(cameras==0 && particles.instances==0 && objects.cylinders==0 && factory->CanRetire(),"Track effect did not retire");
    std::cout<<"Original H_082 camera ownership, H_102 nested aiming and H_B12_X01_2.1 track strips passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
