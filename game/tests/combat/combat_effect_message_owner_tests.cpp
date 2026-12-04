#include "core/combat/combat_animation_command_owner.h"
#include "core/effects/effect_playback.h"
#include "core/effects/effect_document.h"
#include "media/audio/effect_audio.h"
#include "core/effects/effect_range_random.h"
#include "core/resources/game_path.h"
#include "core/objects/object_memory.h"
#include "core/resources/package.h"
#include "media/audio/sound.h"
#include "core/scripting/native_script_event_router.h"

#include <bit>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace pal4;
using namespace pal4::portable;
namespace {
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Random final:ParticleRandom{unsigned state=1;unsigned Time()override{return 1;}void Seed(unsigned n)override{state=n;}int Next15()override{state=state*214013+2531011;return (state>>16)&32767;}};
struct Next final:IScriptContextServices{ScriptResponse Invoke(const ScriptRequest&)override{throw std::logic_error("unexpected script call");}};
}
int main(int argc,char** argv){try{
    Check(argc==2,"usage: combat-effect-message original-gamedata");
    const std::filesystem::path root=argv[1];std::ifstream stream(ResolveOriginalPath(root/"effect.cpk"),std::ios::binary);PackageReader package(stream);
    EffectMemberReader read=[&](auto name)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(name))return {};return package.Read(name);};
    EffectDocuments documents(read);EffectTextures textures(read);Random random;EffectRangeRandom ranges(1);ParticleCounts particles;EffectObjectCounts objects;Next next;
    SoundServices sounds(next,11,[&](auto name){return ReadOriginalSound(root,name);});EffectAudio audio(sounds);
    ObjectMemory memory;NativeScriptEventRouter router;
    EffectPlayback playback([&](auto name){return ReadEffectPlan(*documents.Load(name));},textures,random,particles,objects,&audio,&ranges);
    CombatEffectMessageOwner messages(memory,playback,router);
    unsigned calls{};std::uint32_t expired{};CombatEffectHandle observed{};
    const auto subscription=router.Subscribe(router.Key("effect_message"),2,[&](std::uint32_t payload){
        Check(messages.OwnsEffectEvent(payload),"effect payload provenance missing");
        observed=messages.ReadEffectEvent(payload);expired=payload;
        Check(memory.ReadDword(payload+8)==1 && memory.ReadDword(payload+16)==3,"effect message payload shape");
        const auto text=memory.ReadDword(payload+12);
        Check(memory.ReadByte(text)=='A' && memory.ReadByte(text+1)=='T' && memory.ReadByte(text+2)=='K',"original message text changed");
        Check(messages.ReadEffectText(payload)=="ATK","effect message text accessor differs");
        ++calls;
    });
    auto h=playback.CreateAt("HW_TH03.1",{14,24,34},1,false);
    Check(playback.Contains(h),"original effect did not start");RenderCamera camera;camera.eye={0,0,-200};playback.SetSceneCamera(camera);
    for(unsigned i=0;i<1200 && playback.ActiveCount();++i)playback.Advance(1.f/60);
    Check(calls==1 && observed.object==h.id && observed.generation==h.system,"original effect event handle differs");
    Check(!messages.OwnsEffectEvent(expired),"effect event remained live after dispatch");
    bool rejected{};try{(void)messages.ReadEffectEvent(expired);}catch(const std::exception&){rejected=true;}Check(rejected,"expired effect event was readable");
    rejected=false;try{(void)messages.ReadEffectText(expired);}catch(const std::exception&){rejected=true;}Check(rejected,"expired effect message text was readable");
    Check(router.Unsubscribe(subscription),"effect subscription was not owned");playback.Clear();
    Check(particles.instances==0 && objects.cylinders==0,"effect resources leaked");
    std::cout<<"original nested effect message routed through shared Combat payload memory\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
