#include "core/characters/controller.h"
#include "core/characters/controller_invincibility.h"
#include "core/characters/pal_actor_control_frame.h"
#include "core/resources/package.h"
#include "core/effects/effect_document.h"
#include "core/session/gameplay_crt_random.h"
#include <bit>
#include <iostream>
#include <fstream>
#include <limits>
#include <random>
#include <stdexcept>
using namespace pal4;using namespace pal4::portable;
namespace {
void Check(bool v){if(!v)throw std::runtime_error("controller invincibility contract");}
struct Random final:ParticleRandom {std::mt19937 e;unsigned Time() override{return 1;}void Seed(unsigned n) override{e.seed(n);}int Next15() override{return static_cast<int>(e()&32767);}};
EffectPlan Fixture(){EffectPlan p;p.camera_start=1;p.object_ids={"cylinder"};BinaryXmlNode cylinder;
    cylinder.name="CylinderObject";cylinder.attributes={{"Attr_Class_Name",3,cylinder.name},{"Attr_Cylinder_Texture",3,std::string("test.png")},
        {"Attr_Cylinder_BorderNumb",1,std::int32_t(8)},{"Attr_Cylinder_Asterialize",1,std::int32_t(0)}};
    p.templates.emplace("cylinder",cylinder);p.task_ids={0,0};
    for(const auto* name:{"ShowobjTask","HideobjTask"}){BinaryXmlNode task;task.name=name;task.attributes={{"Attr_Class_Name",3,task.name},
        {"Attr_Task_Wait_Mode",1,std::int32_t(1)},{"Attr_Task_Wait_Time",2,0.f},{"Attr_Task_Expect_Time",2,.1f}};p.task_parameters.push_back(task);}return p;}
std::vector<std::uint8_t> Png(){const std::string hex="89504e470d0a1a0a0000000d49484452000000010000000108060000001f15c4890000000d49444154789c63f8ffffff7f0009fb03fd2a86e38a0000000049454e44ae426082";
    std::vector<std::uint8_t> bytes;for(std::size_t i=0;i<hex.size();i+=2)bytes.push_back(static_cast<std::uint8_t>(std::stoul(hex.substr(i,2),nullptr,16)));return bytes;}
Actor Dummy(){const Matrix m{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};Actor a;a.frames.push_back({-1,m});a.palettes.push_back({0,m});a.mesh.vertices.resize(3);a.influences.resize(3,{{0,0,0,0},{1,0,0,0}});return a;}
struct Services final:IControllerResetServices {
    std::uint32_t PetIdentity() const override{return 123;}
    bool PetEnabled(std::uint32_t pet) const override{if(pet!=123)throw std::logic_error("foreign pet");return false;}
    ControllerInvincibility& effect;Point3 position{};
    explicit Services(ControllerInvincibility& e):effect(e){}
    void SetDefaultCursor() override{} void ClearPlatformInput() override{} void HideInteractionUi() override{}
    void SetMonsterPursuitStopped(bool) override{} void UpdateFlashEffect(std::uint32_t,std::uint32_t) override{}
    bool FlashEffectActive() const override{return false;} void StopFlashEffect() override{}
    bool InvincibilityEffectActive(std::uint32_t* h) override{return effect.NeedsUpdate(h);}
    void StopInvincibilityEffect(std::uint32_t* h) override{effect.Update(h);}
    void RefreshInvincibility(float seconds) override{effect.Enable(seconds,position);}
};
struct Frame final:IPalActorControlFrameRuntime {
    ControllerInvincibility& effect;Point3 position{};
    explicit Frame(ControllerInvincibility& e):effect(e){}
    std::uint32_t ArenaMode() override{return 1;} std::uint32_t ActiveCamera() override{return 1;}
    bool DialogNeedsUpdate(std::uint32_t* h) override{return effect.NeedsUpdate(h);}
    void UpdateDialog(std::uint32_t* h) override{effect.Update(h);}
    void UpdateEffectProperties(std::uint32_t* h,std::uint32_t actor,bool&) override{effect.UpdatePosition(h,actor,position);}
    bool HandleCameraInput(PalActorControlState&,float,std::uint32_t,std::uint32_t) override{return false;}
};
void OriginalInvincibility(const char* path) {
    std::ifstream input(path,std::ios::binary);PackageReader package(input);
    auto read=[&](std::string_view name){return package.ReadIfPresent(name);};
    Check(package.Find("script\\INVINCIBLE.eft").has_value());
    EffectDocuments documents(read);EffectTextures textures(read);
    GameplayCrtRandom random([]{return 1u;});ParticleCounts particles;EffectObjectCounts objects;
    EffectPlayback playback([&](std::string_view name){return ReadEffectPlan(*documents.Load(name));},
                            textures,random,particles,objects);
    ActorController controller;controller.Initialize(800,600,Dummy);controller.SelectActor(0,1);
    ControllerInvincibility effect(controller,playback);Services services(effect);
    controller.ResetAndSync(true,services);effect.Enable(1,{1,2,3});
    const auto& state=controller.OriginalState();EffectPlayback::Handle handle{state.words[186],state.words[187]};
    Check(playback.Contains(handle));
    for(unsigned i=0;i<3;++i){
        effect.Advance(.25f,state.words[1],{4.f+i,5,6});playback.Advance(.25f);
        Check(playback.Contains(handle) && playback.Dialog(handle)->WorldTransform()[12]==4.f+i);
    }
    effect.Advance(.25f,state.words[1],{9,5,6});
    Check(!playback.Contains(handle) && !state.words[184] && !state.words[185]);
    playback.Clear();Check(!particles.instances && !objects.cylinders);
    std::cout<<"original INVINCIBLE CPK frame, expiry and cleanup passed\n";
}
}
int main(int argc,char** argv){try{
    if(argc==2){OriginalInvincibility(argv[1]);return 0;}
    if(argc!=1)throw std::invalid_argument("expected no arguments or original effect.cpk");
    EffectTextures textures([](std::string_view name)->std::optional<std::vector<std::uint8_t>>{if(name.ends_with(".dds"))return {};return Png();});
    Random random;ParticleCounts particles;EffectObjectCounts objects;
    EffectPlayback playback([](std::string_view name){Check(name=="INVINCIBLE");return Fixture();},textures,random,particles,objects);
    ActorController controller;controller.Initialize(1280,720,Dummy);controller.SelectActor(0,1);
    ControllerInvincibility effect(controller,playback);Services services(effect);Frame frame(effect);
    controller.ResetAndSync(true,services);effect.Enable(1,{1,2,3});
    const auto& state=controller.OriginalState();EffectPlayback::Handle first{state.words[186],state.words[187]};
    Check(playback.Contains(first));Check(playback.Dialog(first)->WorldTransform()[12]==1);
    services.position={4,5,6};controller.ResetAndSync(true,services);
    EffectPlayback::Handle second{state.words[186],state.words[187]};Check(!playback.Contains(first) && playback.Contains(second));
    frame.position={7,8,9};controller.AdvanceOriginalFrame(.25f,frame);
    Check(playback.Dialog(second)->WorldTransform()[12]==7 && std::bit_cast<float>(state.words[185])==.75f);
    controller.AdvanceOriginalFrame(.75f,frame);Check(!playback.Contains(second) && state.words[184]==0);
    // The production prefix consumes the same timer and actual playback handle
    // without executing a second input/movement frame.
    effect.Enable(1,{2,3,4});
    EffectPlayback::Handle prefix{state.words[186],state.words[187]};
    effect.Advance(.25f,state.words[1],{10,11,12});
    Check(playback.Contains(prefix) && playback.Dialog(prefix)->WorldTransform()[12]==10 &&
          std::bit_cast<float>(state.words[185])==.75f);
    const auto unchanged=state.words;
    for(float bad:{-1.f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){
        bool rejected=false;try{effect.Advance(bad,state.words[1],{10,11,12});}
        catch(const std::invalid_argument&){rejected=true;}
        Check(rejected && state.words==unchanged && playback.Contains(prefix));
    }
    bool rejected=false;try{effect.Advance(.25f,state.words[1]+1,{10,11,12});}
    catch(const std::invalid_argument&){rejected=true;}
    Check(rejected && state.words==unchanged);
    effect.Advance(.75f,state.words[1],{20,21,22});
    Check(!playback.Contains(prefix) && state.words[184]==0 && state.words[185]==0 &&
          state.words[186]==0xffffffffu && !state.words[187]);
    const auto expired=state.words;effect.Advance(.25f,state.words[1],{20,21,22});
    Check(state.words==expired);
    effect.Enable(5,{0,0,0});
    const EffectPlayback::Handle outgoing{state.words[186],state.words[187]};
    effect.Advance(.25f,state.words[1],{0,0,0});
    // The arena retires its visual, not the controller's countdown.
    effect.Clear();
    playback.Clear();
    Check(!playback.Contains(outgoing) && state.words[187]==0 && state.words[186]==0xffffffffu);
    effect.Advance(.25f,state.words[1],{1,2,3});
    Check(state.words[184] && std::bit_cast<float>(state.words[185])==4.5f && playback.ActiveCount()==0);
    effect.Advance(4.5f,state.words[1],{1,2,3});
    Check(!state.words[184] && !state.words[185] && playback.ActiveCount()==0);
    effect.Enable(2,{0,0,0});controller.ResetAndSync(false,services);Check(state.words[184]==0 && playback.ActiveCount()==0);
    playback.Clear();std::cout<<"controller invincibility playback checks passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
