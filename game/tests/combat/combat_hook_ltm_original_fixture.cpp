#include "core/characters/actor_playback.h"
#include "core/characters/actor_root_events.h"
#include "core/scene/arena_source.h"
#include "core/effects/render_backend.h"
#include "core/effects/scene_render_queue.h"
#include "core/objects/base_object_lifecycle.h"
#include "../../core/combat/combat_hook_transform.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace pal4::portable {
namespace {
Matrix Numeric(const ActorMatrixState& value){
    Matrix matrix{};unsigned i{};for(unsigned c:{0u,4u,8u,12u})for(unsigned r=0;r<3;++r)matrix[c+r]=std::bit_cast<float>(value.components[i++]);
    matrix[15]=1.f;return matrix;
}
float Error(const Matrix& a,const Matrix& b){float value{};for(unsigned i=0;i<16;++i)value=std::max(value,std::fabs(a[i]-b[i]));return value;}
}
// Diagnostic oracle: compares actual librw indexed Frame LTMs with both
// composition orders at original animation times and world transforms.
void TestCombatHookOriginalLtm(RenderBackend& backend,ArenaSource& source){
    auto actor=source.ReadOriginalActorResource("gamedata\\PALActor\\101\\","101",{},true);
    PrepareActorInstanceRoot(actor);
    auto renderer=backend.createActor();if(!renderer)throw std::logic_error("hook oracle requires an actual renderer");
    renderer->Build(actor);auto root=renderer->OriginalRootConsumer();
    ActorPlayback playback(actor,"101",[&](std::string_view member){
        const auto split=member.find_last_of("/\\");if(split==member.npos)throw std::invalid_argument("hook oracle animation member");
        return source.ReadObjectMember("gamedata\\PALActor\\"+std::string(member.substr(0,split))+"\\",member.substr(split+1));
    },{},false,{},renderer->OriginalAnimationConsumer());
    if(!playback.SelectCaseInsensitive("Z01"))throw std::logic_error("hook oracle requires original 101 Z01");
    const auto hook=FindActorHookFrame(actor,"hook_LHWeapon");
    if(!hook)throw std::logic_error("hook oracle requires original left-hand hook");
    auto weapon=source.ReadOriginalActorResource("gamedata\\PALWeapon\\WTA\\","WTA",{},true);
    PrepareActorInstanceRoot(weapon);
    auto hand=backend.createActor();if(!hand)throw std::logic_error("hook oracle requires actual weapon renderer");
    hand->Build(weapon);
    const auto grip=FindActorHookFrame(weapon,"hook_hand");
    if(!grip)throw std::logic_error("weapon oracle requires original grip frame");
    const auto sourceGrip=Numeric(hand->CaptureRuntimeState().native.indexed_frames.at(*grip).modelling);
    const auto checkLeftOrientation=[&](float angleSign){
        const auto rootFrame=Numeric(hand->CaptureRuntimeState().native.indexed_frames.at(0).modelling);
        const auto gripAfterMount=MultiplyActorMatrices(rootFrame,sourceGrip);
        const Matrix expected{1,0,0,0,0,0,angleSign,0,0,-angleSign,0,0,0,0,0,1};
        if(Error(gripAfterMount,expected)>0.01f)throw std::logic_error("Combat sword direction differs from the original animation mode");
    };
    auto alternate=renderer->AttachCombatHand(*hand,"hook_LHWeapon",1u);
    checkLeftOrientation(-1.f);
    alternate->Close();
    auto attachment=renderer->AttachCombatHand(*hand,"hook_LHWeapon",0u);
    if(!attachment)throw std::logic_error("hook oracle requires actual parent-frame binding");
    checkLeftOrientation(1.f);
    for(unsigned index=0;index<3;++index){
        const std::array<float,3> position=index==0?std::array<float,3>{0,0,0}:std::array<float,3>{8,0,156};
        const std::array<float,3> rotation=index<2?std::array<float,3>{0,0,0}:std::array<float,3>{0,73,0};
        const auto world=RebuildActorRootFrame(root,position,rotation,{1,1,1});
        playback.Seek(index==0?0.f:std::min(playback.Duration()*.5f,0.5f));
        (void)root({ActorRootOperation::update_objects});
        std::vector<Matrix> pose;playback.SampleFrames(pose);
        const auto state=renderer->CaptureRuntimeState();
        if(*hook>=pose.size() || *hook>=state.native.indexed_frames.size())throw std::logic_error("hook oracle frame range");
        const auto actual=Numeric(state.native.indexed_frames[*hook].ltm);
        attachment->Synchronize();
        const auto weapon_state=hand->CaptureRuntimeState();
        if(weapon_state.native.indexed_frames.empty())throw std::logic_error("weapon oracle has no Frame root");
        const auto weapon_local=Numeric(weapon_state.native.indexed_frames[0].modelling);
        const auto weapon_actual=Numeric(weapon_state.native.indexed_frames[0].ltm);
        const auto weapon_expected=MultiplyActorMatrices(actual,weapon_local);
        const auto world_first=MultiplyActorMatrices(world,pose[*hook]);
        const auto hook_first=MultiplyActorMatrices(pose[*hook],world);
        const auto actual_helper=CombatHookWorldTransform(actor,pose,world,*hook);
        std::cout<<"hook-ltm sample="<<index<<" frame="<<*hook<<" native="<<actual[12]<<','<<actual[13]<<','<<actual[14]
                 <<" world_first_error="<<Error(actual,world_first)<<" hook_first_error="<<Error(actual,hook_first)<<'\n';
        if(Error(actual,world_first)>0.01f)throw std::logic_error("actual hook Frame LTM differs from world-first sampled composition");
        if(Error(actual,actual_helper)>0.01f)throw std::logic_error("Combat hook helper differs from actual Frame LTM");
        if(Error(weapon_actual,weapon_expected)>0.01f)throw std::logic_error("attached weapon Frame LTM differs from native parent and local transform");
    }
    // The actor can animate in place without a root transform event.
    attachment->Synchronize();
    const auto beforeSeek=renderer->CaptureRuntimeState();
    const auto beforeHook=Numeric(beforeSeek.native.indexed_frames.at(*hook).ltm);
    playback.Seek(std::min(playback.Duration()*.87f,0.75f));
    const auto sampled=renderer->CaptureRuntimeState();
    const auto animatedHook=Numeric(sampled.native.indexed_frames.at(*hook).ltm);
    if(Error(beforeHook,animatedHook)<0.01f)throw std::logic_error("weapon fixture did not move the hand hook");
    attachment->Synchronize();
    const auto animatedWeapon=hand->CaptureRuntimeState();
    const auto& weaponRoot=animatedWeapon.native.indexed_frames.at(0);
    const auto expectedWeapon=MultiplyActorMatrices(animatedHook,Numeric(weaponRoot.modelling));
    if(Error(Numeric(weaponRoot.ltm),expectedWeapon)>0.01f ||
       Error(Numeric(animatedWeapon.instance),expectedWeapon)>0.01f)
        throw std::logic_error("weapon did not follow animation-only hand motion");
    hand->SetMaterialColor(0x80ffffffu);hand->RefreshAlphaBindings();
    RenderCamera camera;camera.eye={0,100,-500};std::string error;
    auto& device=backend.device();
    if(!device.setCamera(camera,error) || !device.beginFrame({0,0,0,255},error))throw std::runtime_error(error);
    bool frame_active=true;
    try{
        SceneRenderQueue queue;attachment->Synchronize();ActorRenderOptions options;options.alpha_queue=&queue;
        hand->Render({},options);
        if(queue.Empty())throw std::logic_error("original WTA alpha draw did not enter the actual queue");
        bool blocked{};try{attachment->Close();}catch(const std::logic_error&){blocked=true;}
        if(!blocked)throw std::logic_error("Combat hand retired while its frame queue was active");
        queue.Flush();
        if(!device.endFrame(error))throw std::runtime_error(error);
        frame_active=false;
        if(!device.discardCompletedFrame(error))throw std::runtime_error(error);
    }catch(...){
        if(frame_active){std::string cleanup;if(device.endFrame(cleanup))(void)device.discardCompletedFrame(cleanup);}
        throw;
    }
    attachment->Close();
    bool closed{};try{attachment->Synchronize();}catch(const std::logic_error&){closed=true;}
    if(!closed)throw std::logic_error("retired Combat hand binding remained active");
    struct Services final:SceneHandServices {
        int added{},removed{},created{},stopped{},transforms{};
        void AddToWorld()override{++added;}
        void RemoveFromWorld()override{++removed;}
        std::array<std::uint32_t,2> CreateEffect(std::string_view)override{++created;return {std::uint32_t(created),1};}
        bool EffectNeedsUpdate(std::array<std::uint32_t,2> h)override{return h[1]!=0;}
        std::array<std::uint32_t,2> StopEffect(std::array<std::uint32_t,2>)override{++stopped;return {0xffffffffu,0};}
        void PauseEffect(std::array<std::uint32_t,2>)override{}
        void SetEffectTransform(const Matrix&)override{++transforms;}
    } services;
    BaseObjectState state;state.Write(0x14u,1u);
    const auto handHook=FindActorHookFrame(weapon,"hook_hand");
    const auto before=hand->CaptureRuntimeState();
    if(!handHook || *handHook>=before.native.indexed_frames.size())throw std::logic_error("scene hand source hook unavailable");
    const auto sourceHand=Numeric(before.native.indexed_frames[*handHook].modelling);
    if(FindActorHookFrame(actor,"hook_RHWeapon"))throw std::logic_error("101 unexpectedly has a right-hand hook");
    bool missingRejected{};
    try{(void)renderer->AttachSceneHand(*hand,state,{2.f,3.f,4.f},"",false,services);}
    catch(const std::runtime_error&){missingRejected=true;}
    if(!missingRejected)throw std::logic_error("scene hand accepted missing body hook");
    auto rightActor=source.ReadOriginalActorResource("gamedata\\PALActor\\103\\","103",{},true);
    PrepareActorInstanceRoot(rightActor);
    if(!FindActorHookFrame(rightActor,"hook_RHWeapon"))throw std::logic_error("103 right-hand hook unavailable");
    auto rightRenderer=backend.createActor();if(!rightRenderer)throw std::logic_error("right-hand oracle requires renderer");
    rightRenderer->Build(rightActor);auto rightRoot=rightRenderer->OriginalRootConsumer();
    ActorPlayback rightPlayback(rightActor,"103",[&](std::string_view member){
        const auto split=member.find_last_of("/\\");if(split==member.npos)throw std::invalid_argument("right-hand oracle animation member");
        return source.ReadObjectMember("gamedata\\PALActor\\"+std::string(member.substr(0,split))+"\\",member.substr(split+1));
    },{},false,{},rightRenderer->OriginalAnimationConsumer());
    if(!rightPlayback.SelectCaseInsensitive("Z01"))throw std::logic_error("right-hand oracle requires original 103 Z01");
    for(bool left:{true,false}){
        auto& owner=left?*renderer:*rightRenderer;
        auto& ownerActor=left?actor:rightActor;
        auto& ownerPlayback=left?playback:rightPlayback;
        auto& ownerRoot=left?root:rightRoot;
        auto scene=owner.AttachSceneHand(*hand,state,{2.f,3.f,4.f},"",left,services);
        const auto offset=left?0x51cu:0x518u;
        if(!state.Read(offset))throw std::logic_error("scene hand did not own the weapon slot");
        const auto stateAfter=hand->CaptureRuntimeState();
        const auto model=Numeric(stateAfter.native.indexed_frames.at(0).modelling);
        const float sign=left?1.f:-1.f;
        const std::array<std::array<float,3>,3> expected{{{sign*2,0,0},{0,0,3},{0,-sign*4,0}}};
        for(unsigned basis=0;basis<3;++basis)for(unsigned axis=0;axis<3;++axis){
            float value{};for(unsigned k=0;k<3;++k)value+=sourceHand[basis*4+k]*model[k*4+axis];
            if(std::fabs(value-expected[basis][axis])>0.001f)throw std::logic_error("scene hand matrix differs from original SDK basis");
        }
        for(unsigned axis=0;axis<3;++axis){
            float value=model[12+axis];for(unsigned k=0;k<3;++k)value+=sourceHand[12+k]*model[k*4+axis];
            if(std::fabs(value)>0.001f)throw std::logic_error("scene hand origin differs from original SDK");
        }
        for(unsigned sample=0;sample<3;++sample){
            ownerPlayback.Seek(std::min(ownerPlayback.Duration()*(float(sample)*.25f),0.5f));
            (void)ownerRoot({ActorRootOperation::update_objects});scene->Synchronize();
            if(const char* prefix=std::getenv("PAL4_SCENE_HAND_ORACLE_PREFIX")){
                const auto hookIndex=FindActorHookFrame(ownerActor,left?"hook_LHWeapon":"hook_RHWeapon");
                if(!hookIndex)throw std::logic_error("scene hand body hook unavailable");
                const auto parentState=owner.CaptureRuntimeState();
                const auto childState=hand->CaptureRuntimeState();
                const auto body=Numeric(parentState.native.indexed_frames.at(*hookIndex).ltm);
                const auto actualModel=Numeric(childState.native.indexed_frames.at(0).modelling);
                const auto actualLtm=Numeric(childState.native.indexed_frames.at(0).ltm);
                const auto path=std::string(prefix)+(left?"_left_":"_right_")+std::to_string(sample);
                std::ofstream input(path+".input",std::ios::binary),output(path+".actual",std::ios::binary);
                const std::uint32_t side=left?0u:1u;
                input.write(reinterpret_cast<const char*>(&side),sizeof(side));
                auto writeMatrix=[](std::ofstream& stream,const Matrix& matrix){for(unsigned col:{0u,4u,8u,12u})stream.write(reinterpret_cast<const char*>(matrix.data()+col),3*sizeof(float));};
                writeMatrix(input,sourceHand);writeMatrix(input,body);
                const float scales[]{2.f,3.f,4.f};input.write(reinterpret_cast<const char*>(scales),sizeof(scales));
                writeMatrix(output,actualModel);writeMatrix(output,actualLtm);
                std::ofstream flags(path+".flags",std::ios::binary);
                const std::uint32_t values[]{before.native.indexed_frames[*handHook].modelling.flags,
                    parentState.native.indexed_frames.at(*hookIndex).ltm.flags};
                flags.write(reinterpret_cast<const char*>(values),sizeof(values));
                if(!input || !output || !flags)throw std::runtime_error("scene hand oracle export failed");
            }
        }
        scene->Close();
        if(state.Read(offset))throw std::logic_error("scene hand retained the weapon slot");
    }
    if(services.added!=2 || services.removed!=2 || services.created!=2 || services.stopped!=2 || services.transforms!=8)
        throw std::logic_error("scene hand lifecycle differs from original setup/cleanup");
    {
        auto worldScene=backend.createScene();worldScene->Build(source.ReadOriginalWorld("Q01","Q01"));
        auto world=backend.createSceneWorld(*worldScene,{});
        if(!world)throw std::logic_error("scene hand requires real BSP world binding");
        struct WorldServices final:SceneHandServices {
            SceneWorldRenderer& world;ActorRenderer& child;SceneWorldActorHandle handle{};
            WorldServices(SceneWorldRenderer& w,ActorRenderer& c):world(w),child(c){}
            void AddToWorld()override{ActorRenderer* actor=&child;const auto handles=world.AttachActors(std::span<ActorRenderer* const>(&actor,1));handle=handles.at(0);}
            void RemoveFromWorld()override{world.DetachActors(std::span<const SceneWorldActorHandle>(&handle,1));handle={};}
            std::array<std::uint32_t,2> CreateEffect(std::string_view)override{return {0xffffffffu,0};}
            bool EffectNeedsUpdate(std::array<std::uint32_t,2>)override{return false;}
            std::array<std::uint32_t,2> StopEffect(std::array<std::uint32_t,2> h)override{return h;}
            void PauseEffect(std::array<std::uint32_t,2>)override{}
            void SetEffectTransform(const Matrix&)override{}
        } worldServices(*world,*hand);
        BaseObjectState worldState;worldState.Write(0x14u,1u);
        auto scene=renderer->AttachSceneHand(*hand,worldState,{1,1,1},"",true,worldServices);
        for(unsigned frame=0;frame<3;++frame){
            if(frame==2){playback.Seek(std::min(playback.Duration()*.25f,0.5f));(void)root({ActorRootOperation::update_objects});}
            scene->Synchronize();world->Synchronize();
            if(!device.setCamera(camera,error) || !device.beginFrame({0,0,0,255},error))throw std::runtime_error(error);
            bool begun=true;
            try{
                const SceneWorldActor view{worldServices.handle,false,{},{}};
                world->Render({},SceneRenderOptions{}, {},std::span<const SceneWorldActor>(&view,1));
                SceneRenderQueue queue;ActorRenderOptions options;options.alpha_queue=&queue;hand->Render({},options);queue.Flush();
                if(frame==0){
                    bool rejected=false;try{scene->Close();}catch(const std::logic_error&){rejected=true;}
                    if(!rejected)throw std::logic_error("attached scene hand retired during active frame");
                }
                if(!device.endFrame(error))throw std::runtime_error(error);
                begun=false;
                if(!device.discardCompletedFrame(error))throw std::runtime_error(error);
            }catch(...){if(begun){std::string cleanup;if(device.endFrame(cleanup))(void)device.discardCompletedFrame(cleanup);}throw;}
        }
        scene->Close();
        if(worldServices.handle.value || worldState.Read(0x51cu))throw std::logic_error("scene hand world membership did not retire");
    }
}
}
