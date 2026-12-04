#include "core/effects/effect_system_registry.h"
#include "core/effects/effect_system_process.h"
#include "core/effects/effect_playback.h"
#include "core/session/gameplay_crt_random.h"
#include "core/objects/object_memory.h"
#include <bit>
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;
namespace {void Check(bool value){if(!value)throw std::runtime_error("EffectSystem registry contract failed");}}
int main(){
    try{
        const auto process_a=AcquireProcessEffectSystemRegistry(),process_b=AcquireProcessEffectSystemRegistry();
        Check(process_a==process_b && process_a->Available() && process_a->Count()==0u);
        ObjectMemory memory;const auto first=memory.Allocate(400u),second=memory.Allocate(400u);
        EffectTextures textures([](auto)->std::optional<std::vector<std::uint8_t>>{return {};});
        GameplayCrtRandom random;ParticleCounts particles;EffectObjectCounts objects;
        auto loader=[](auto)->EffectPlan{throw std::logic_error("unexpected effect load");};
        EffectPlayback a(loader,textures,random,particles,objects),b(loader,textures,random,particles,objects);
        EffectSystemRegistry registry;unsigned clear_a{},clear_b{};
        Check(!registry.Enable(memory,first,a,3u,[&]{++clear_a;}));
        Check(!memory.ReadByte(first+4u) && !registry.Contains(memory,first));
        registry.Start();
        Check(registry.Enable(memory,first,a,3u,[&]{++clear_a;}));
        Check(registry.Enable(memory,second,b,4u,[&]{++clear_b;}));
        ObjectMemory shared(memory,SharedObjectMemoryTag{}),other;
        const auto same_token=other.Allocate(400u);Check(same_token==first && registry.Contains(shared,first));
        EffectPlayback c(loader,textures,random,particles,objects);unsigned clear_c{};
        Check(registry.Enable(other,same_token,c,6u,[&]{++clear_c;}));
        Check(registry.Contains(other,same_token) && registry.Count()==3u);
        registry.Disable(other,same_token,c);Check(clear_c==2u && registry.Count()==2u);(void)other.Free(same_token);
        Check(registry.Count()==2u && memory.ReadByte(first+4u)==1u && memory.ReadDword(first+48u)==3u &&
              memory.ReadDword(first+44u)==std::bit_cast<std::uint32_t>(1.f));
        bool stop_rejected{};try{registry.Stop();}catch(const std::logic_error&){stop_rejected=true;}
        Check(stop_rejected && registry.Available());
        Check(registry.Enable(memory,first,a,5u,[&]{++clear_a;}) && memory.ReadDword(first+48u)==5u);
        bool rejected{};try{registry.Disable(memory,first,b);}catch(const std::logic_error&){rejected=true;}
        Check(rejected && registry.Count()==2u);
        registry.Disable(memory,first,a);
        Check(clear_a==4u && clear_b==1u && registry.Count()==1u && !memory.ReadByte(first+4u) &&
              memory.ReadDword(first+48u)==0u && registry.Contains(memory,second));
        registry.Disable(memory,second,b);registry.Stop();
        Check(clear_b==2u && registry.Count()==0u);
        (void)memory.Free(first);(void)memory.Free(second);
        std::cout<<"EffectSystem registry lifecycle passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
