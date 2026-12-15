#ifdef PAL4_MONSTER_CHECKPOINT_HOST
#include "../../../tools/portable/librw_host_probe/native_host_fixture.h"
#else
#include "render/librw/librw_backend.h"
#endif
#include "core/objects/game_camera.h"
#include "core/characters/monster_scene_graphics.h"
#include "core/characters/monster_blend.h"
#include "core/characters/monster_scene_lifecycle.h"
#include "core/characters/monster_script_visibility.h"
#include "core/scene/scene_collision.h"
#include "monster_render_fixture.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <rw.h>

using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct BlendContractBackend final:MonsterBlendBackend {
    std::vector<std::string> calls;unsigned color=0xffffffffu;bool in_scene=true;
    unsigned Find(std::string_view n)override{return n=="m12-07-01"?1u:0u;}
    std::string_view Name(unsigned)override{return "m12-07-01";}
    unsigned FindInfo(std::string_view)override{return 2;}
    void Leave(unsigned)override{calls.emplace_back("leave");in_scene=false;}
    void Enter(unsigned)override{calls.emplace_back("enter");in_scene=true;}
    void SetActive(unsigned)override{calls.emplace_back("active");}
    bool Select(unsigned,std::string_view n,float blend)override{Check(blend==0.5f,"monster blend duration");calls.emplace_back(n);return n=="Z01";}
    void Replace(unsigned,unsigned info)override{Check(info==2,"monster blend info");calls.emplace_back("replace");}
    void SetColor(unsigned,unsigned c)override{color=c;}
};
void MonsterBlendWaitContract(){
    BlendContractBackend f;MonsterBlends b(f);const ScriptToken t{1,2};
    Check(!b.Start(t,"missing",1,true,true).suspend,"missing actor must not suspend");
    Check(b.Start(t,"m12-07-01",1,true,true).suspend,"fade-in wait missing");
    Check(f.calls==std::vector<std::string>({"leave","active","enter","C01","Z01","replace"})&&f.color==0x00ffffffu&&f.in_scene,"fade-in setup");
    Check(b.Advance(.5f).empty()&&f.color==0x7fffffffu,"fade-in intermediate alpha");
    const auto done=b.Advance(.5f);Check(done.size()==1&&done[0]==t&&f.color==0xffffffffu&&f.in_scene,"fade-in completion");
    Check(!b.Start(t,"m12-07-01",1,false,false).suspend,"nonblocking fade-out");
    Check(b.Advance(1).empty()&&!f.in_scene&&f.color==0xffffffffu,"fade-out completion");
    Check(b.Start(t,"m12-07-01",1,true,true).suspend&&b.Cancel(t)&&f.in_scene&&f.color==0xffffffffu,"fade cancellation");
}

std::size_t ObjectCount(const SceneCollision& collision){
    std::ostringstream output;collision.WriteReport(output);
    const auto report=output.str();const auto key=report.find("\"objects\":");
    Check(key!=std::string::npos,"scene collision report omitted its live object count");
    const auto begin=key+10;const auto end=report.find_first_not_of("0123456789",begin);
    Check(begin<report.size()&&(end==std::string::npos||end>begin),
          "scene collision report has an invalid object count");
    return static_cast<std::size_t>(std::stoull(report.substr(begin,end-begin)));
}

bool HasClip(const Actor& actor,std::string_view name){
    return std::any_of(actor.clips.begin(),actor.clips.end(),[&](const auto& clip){return clip.name==name;});
}

bool CollisionBindingActive(MonsterSceneActor& actor){
    constexpr std::size_t offset=0x564/4;
    const auto& words=actor.State().words;
    return words[offset+24]==0x444320&&words[offset+25]==0x444330&&
        words[offset+26]==0x7e1840&&words[offset+27]==0x444390;
}

MonsterSceneActor& ActorFor(MonsterSceneRuntime& runtime,SceneMonsterHandle handle){
    for(std::size_t i=0;i<runtime.ActorCount();++i)
        if(runtime.Actor(i).Handle()==handle)return runtime.Actor(i);
    throw std::logic_error("M01 target has no actor owner");
}

void RenderActualMonster(RenderBackend& backend,MonsterSceneGraphics& graphics,
                         SceneMonsterInstances& instances,SceneMonsterHandle handle){
    auto mesh=instances.Model(handle).mesh;
    instances.Playback(handle).Sample(mesh.vertices);
    auto low=mesh.vertices.front().position,high=low;
    for(const auto& vertex:mesh.vertices)for(unsigned axis=0;axis<3;++axis){
        low[axis]=std::min(low[axis],vertex.position[axis]);
        high[axis]=std::max(high[axis],vertex.position[axis]);
    }
    std::array<float,3> center{};float squared_diagonal{};
    for(unsigned axis=0;axis<3;++axis){
        center[axis]=(low[axis]+high[axis])*.5f;
        const auto extent=high[axis]-low[axis];squared_diagonal+=extent*extent;
    }
    const auto model=instances.InstanceTransform(handle);
    for(unsigned axis=0;axis<3;++axis)center[axis]+=model[12+axis];
    GameCameraSystem camera({1,10000,.5f});camera.SetCollision(false);
    camera.SetParameters(0,center,{174,26,0},std::max(10.f,std::sqrt(squared_diagonal)*1.5f));
    camera.Update(0,mesh);
    std::string error;auto& device=backend.device();
    Check(device.setCamera(camera.RenderPose(4.f/3),error),error.c_str());
    Check(device.beginFrame({26,38,43,255},error),error.c_str());
    Check(graphics.Draw(handle,camera.Matrix(4.f/3),camera.Pose().eye)>0,
          "re-entered M01 actor emitted no rendered triangles");
    std::vector<std::uint8_t> pixels;Check(device.captureRgba(pixels,error),error.c_str());
    Check(device.endFrame(error)&&device.present(error),error.c_str());
}

void OriginalM01Reentry(const std::filesystem::path& game_data){
    std::string error;
#ifdef PAL4_MONSTER_CHECKPOINT_HOST
    pal4::graphics::test::Host context(true,30);
    auto backend=pal4::graphics::CreateLibrwHostBackend(
        pal4::graphics::test::Descriptor(context),error);
#else
    auto backend=pal4::graphics::CreateOffscreenLibrwBackend(error);
#endif
    Check(bool(backend),error.c_str());
    Check(backend->device().setAmbientLight({1,1,1,1},error),error.c_str());
    auto prepared=std::make_unique<MonsterRenderResources>(*backend);
    MonsterPoseConsumerFactory pose_factory=[&](SceneMonsterHandle handle,const Actor& actor){
        return prepared->CreateAnimationConsumer(handle,actor);
    };
    MonsterRootConsumerFactory root_factory=[&](SceneMonsterHandle handle,const Actor& actor){
        return prepared->CreateRootConsumer(handle,actor);
    };
    test::WithMonsterRenderFixture(game_data,"M01",8,
        [&](MonsterSceneRuntime& scene,SceneMonsterInstances& instances,DistanceOptimization& distance){
            MonsterSceneGraphics graphics(instances,distance);
            graphics.Upload(*backend,*prepared);
            Check(graphics.Uploaded()&&graphics.Renderers().size()==8,
                  "M01 graphics did not publish the eight actual actor renderers");

            SceneCollision collision;
            MonsterSceneLifecycle lifecycle(scene,graphics,collision);
            const auto target=instances.Find("m01-01-01");
            Check(target.has_value(),"M01/1 original target monster is missing");
            auto& actor=ActorFor(scene,*target);
            Check(scene.FindActor("m01-01-01")==&actor&&scene.FindActor("M01-01-01")==nullptr&&
                  scene.FindActor("missing-monster")==nullptr,
                  "runtime name lookup did not resolve the exact live MST actor");
            const auto source=actor.Behavior().SourceToken();
            Check(source!=0&&actor.State().words[0x654/4]==source,
                  "MST component source is not owned by the original actor");
            const auto child=actor.Behavior().BehaviorChildToken();
            Check(actor.State().words[0x6d0/4]==child,
                  "initial behavior child does not match its retained component");
            const auto helper_count=scene.World().Stats().helpers;

            const auto idle=HasClip(instances.Model(*target),"C01")?std::string_view("C01"):
                std::string_view("Z01");
            Check(HasClip(instances.Model(*target),idle),"M01 target has no original idle AMF clip");
            std::string initial_action;
            for(const auto& clip:instances.Model(*target).clips){
                if(clip.name!="C01"&&clip.name!="Z01"){initial_action=clip.name;break;}
            }
            if(initial_action.empty())initial_action=std::string(idle);
            Check(actor.SelectAnimation(initial_action),"original target AMF selection failed");
            instances.AdvanceAnimation(*target,.125f);
            Check(actor.AnimationName()==initial_action&&instances.Playback(*target).Duration()>0,
                  "selected original monster AMF did not advance through its playback owner");

            const auto initial_collision_count=ObjectCount(collision);
            Check(initial_collision_count>0&&lifecycle.Registered(*target)&&
                  graphics.Registered(*target)&&CollisionBindingActive(actor),
                  "initial M01 scene, graphics, collision and motion owners are not active");

            Check(SetMonsterScriptHide(scene,lifecycle,"m01-01-01",false),
                  "shared monster hide did not leave the original actor");
            const auto hidden_collision_count=ObjectCount(collision);
            Check(hidden_collision_count<initial_collision_count&&
                  actor.State().words[0x1f0/4]==0&&!lifecycle.Registered(*target)&&
                  !graphics.Registered(*target)&&!CollisionBindingActive(actor),
                  "hide left original graphics, collision, motion or activity registrations");
            Check(SetMonsterScriptHide(scene,lifecycle,"m01-01-01",false),
                  "repeated monster hide did not preserve leave ownership");
            Check(ObjectCount(collision)==hidden_collision_count&&!graphics.Registered(*target),
                  "repeated hide duplicated or restored scene registrations");

            Check(SetMonsterScriptHide(scene,lifecycle,"m01-01-01",true),
                  "shared monster show did not re-enter the original actor");
            Check(actor.State().words[0x1f0/4]==1&&lifecycle.Registered(*target)&&
                  graphics.Registered(*target)&&CollisionBindingActive(actor),
                  "show failed to restore actual graphics, collision and motion owners");
            Check(ObjectCount(collision)==initial_collision_count,
                  "show did not restore the original collision shapes");
            Check(actor.State().words[0x654/4]==source&&actor.State().words[0x6d0/4]==child&&
                  actor.Behavior().TaskCount()==0&&actor.Behavior().Ready()&&
                  scene.World().Stats().helpers==helper_count,
                  "show replaced the retained MST source or lost its actual behavior owner");
            Check(actor.AnimationName()==idle&&instances.Playback(*target).Duration()>0&&
                  actor.RestartAnimationFlag()==1,
                  "show failed to select and restart the actual idle AMF playback");

            Check(SetMonsterScriptHide(scene,lifecycle,"m01-01-01",true),
                  "repeated monster show did not reapply the original entry callbacks");
            Check(ObjectCount(collision)==initial_collision_count&&lifecycle.Registered(*target)&&
                  graphics.Registered(*target)&&CollisionBindingActive(actor),
                  "repeated show duplicated or lost actual registrations");
            Check(SetMonsterScriptVisible(scene,lifecycle,"m01-01-01",false) &&
                  !GetMonsterScriptVisible(scene,"m01-01-01") &&
                  ObjectCount(collision)==hidden_collision_count && !graphics.Registered(*target),
                  "SetVisible(false) did not remove the real monster");
            for(unsigned repeat=0;repeat<2;++repeat){
                Check(SetMonsterScriptVisible(scene,lifecycle,"m01-01-01",true) &&
                      GetMonsterScriptVisible(scene,"m01-01-01") &&
                      lifecycle.Registered(*target) && graphics.Registered(*target) &&
                      ObjectCount(collision)==initial_collision_count &&
                      actor.State().words[0x654/4]==source && actor.AnimationName()==idle,
                      "SetVisible(true) did not restore the real monster exactly once");
            }
            Check(!GetMonsterScriptVisible(scene,"missing-monster"),"missing actor is visible");
            RenderActualMonster(*backend,graphics,instances,*target);

            Check(SetMonsterScriptHide(scene,lifecycle,"m01-01-01",false),
                  "second hide did not release the re-entered actor");
            constexpr std::uint32_t prior_restart=0x13579bdfu;
            actor.SetRestartAnimationFlag(prior_restart);
            constexpr auto partial_callback=0x564u/4u+24u;
            const auto prior_callback=actor.State().words[partial_callback];
            Check(prior_callback==0,"hidden actor retained collision callbacks before fault injection");
            actor.State().words[partial_callback]=0x444320u;
            bool entry_rejected=false;
            try{(void)SetMonsterScriptHide(scene,lifecycle,"m01-01-01",true);}
            catch(const std::logic_error&){entry_rejected=true;}
            Check(entry_rejected,"partial collision image did not interrupt shared script entry");
            actor.State().words[partial_callback]=prior_callback;
            Check(actor.RestartAnimationFlag()==prior_restart&&
                  ObjectCount(collision)==hidden_collision_count&&!lifecycle.Registered(*target)&&
                  !graphics.Registered(*target)&&!CollisionBindingActive(actor)&&
                  scene.World().Stats().helpers==helper_count,
                  "partial entry failure did not restore the exact restart word and registrations");
            Check(actor.State().words[0x1f0/4]==1,
                  "partial failure changed the shared script's activity ordering");
            Check(SetMonsterScriptHide(scene,lifecycle,"m01-01-01",true),
                  "actor could not retry entry after partial registration rollback");
            Check(actor.State().words[0x1f0/4]==1&&lifecycle.Registered(*target)&&
                  graphics.Registered(*target)&&CollisionBindingActive(actor)&&
                  ObjectCount(collision)==initial_collision_count&&actor.RestartAnimationFlag()==1&&
                  actor.AnimationName()==idle&&instances.Playback(*target).Duration()>0&&
                  actor.Behavior().Ready()&&scene.World().Stats().helpers==helper_count,
                  "retry did not restore the actual renderer, collision, motion and restart owners");
            RenderActualMonster(*backend,graphics,instances,*target);
            Check(SetMonsterScriptHide(scene,lifecycle,"m01-01-01",false),
                  "actor could not leave cleanly after a partial entry failure");
            Check(ObjectCount(collision)==hidden_collision_count&&!graphics.Registered(*target),
                  "post-failure cleanup leaked a scene registration");
            Check(lifecycle.LeaveScript("missing-monster")==0,
                  "name-based scene leave did not preserve the native manager miss result");
            Check(lifecycle.LeaveScript("m01-01-01")==1&&actor.State().words[0x1f0/4]==0&&
                  !lifecycle.Registered(*target)&&actor.State().words[0x654/4]==source,
                  "name-based scene leave did not use the live manager owner and shared leave chain");
            Check(lifecycle.LeaveScript("m01-01-01")==1&&!lifecycle.Registered(*target),
                  "repeated name-based scene leave changed registration ownership");
        },std::move(pose_factory),std::move(root_factory));
    prepared.reset();
    backend.reset();
    Check(rw::Engine::state==rw::Engine::Dead,
          "M01 re-entry test retained the production render engine");
}
}

int main(int argc,char** argv){
    try{
        MonsterBlendWaitContract();
        if(argc!=2)throw std::invalid_argument("expected <original-gamedata>");
        OriginalM01Reentry(argv[1]);
        std::cout<<"original M01 monster hide/show re-entry and rollback passed\n";
        return 0;
    }catch(const std::exception& error){
        std::cerr<<error.what()<<'\n';return 1;
    }
}
