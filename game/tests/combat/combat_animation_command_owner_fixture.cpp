#include "core/characters/actor_playback.h"
#include "core/combat/combat_animation_command_owner.h"
#include "core/effects/effect_playback.h"
#include "core/objects/object_memory.h"

#include <stdexcept>
#include <string>

namespace pal4::portable {
namespace {
void Check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
}

// Called with a live Physical child and its current original animation selected.
// The fixture owns the command owner, effect group, and task throughout this call.
void TestCombatAnimationCommandOwner(CombatAnimationCommandOwner& commands,
                                     ObjectMemory& memory,EffectPlayback& effects,
                                     ActorPlayback& playback,std::uint32_t task){
    unsigned index=5;
    std::string command;
    for(unsigned i=0;i<5;++i){
        for(const auto* prefix:{"EF","ef"}){
            auto candidate=std::string(prefix)+std::to_string(i);
            const auto entry=playback.MessageParameters(candidate);
            if(!entry)continue;
            const auto* resource=AnimationStringTable::FindString(*entry,"ef");
            if(resource && !resource->empty()){index=i;command=std::move(candidate);break;}
        }
        if(index!=5)break;
    }
    Check(index!=5,"current original AMD has no nonempty EF0..EF4 command");
    const auto slot=task+96+24*index;
    Check(!commands.SlotActive(slot),"Physical effect slot was already active");
    commands.Process(task,command);
    Check(commands.SlotActive(slot),"original AMD effect did not start");
    const EffectPlayback::Handle first{memory.ReadDword(slot),memory.ReadDword(slot+4)};
    Check(effects.Contains(first) && effects.AttachedCast(first)==task,"effect task association missing");
    commands.SyncAttachments();
    commands.Process(task,command);
    const EffectPlayback::Handle second{memory.ReadDword(slot),memory.ReadDword(slot+4)};
    Check(commands.SlotActive(slot) && effects.Contains(second) &&
          (first.id!=second.id || first.system!=second.system),"same-slot effect was not replaced");
    commands.Process(task,"EFS"+std::to_string(index));
    Check(!commands.SlotActive(slot),"EFS did not stop the effect slot");
    commands.Process(task,command);
    Check(commands.SlotActive(slot),"original AMD effect did not restart");
    unsigned frames=0;
    while(commands.SlotActive(slot) && frames++<3600){commands.SyncAttachments();effects.Advance(1.f/60.f);}
    Check(!commands.SlotActive(slot),"original AMD effect did not naturally finish");
}

void TestGenericCombatMessageOwner(ObjectMemory& memory,CombatActorRegistry& actors,
                                   EffectPlayback& effects,std::uint32_t actor){
    const auto task=memory.Allocate(216u);constexpr std::uint32_t base=0x80000000u,stride=0x1000u;
    memory.WriteDword(task+60u,base+actor*stride);
    for(unsigned i=0;i<5;++i)memory.WriteDword(task+96u+24u*i,0xffffffffu);
    float scale=1.f;
    try {
        CombatAnimationCommandOwner owner(memory,actors,effects,scale,task,CombatAnimationTaskKind::message);
        const auto handle=effects.CreateAt("HW_TH03.1",{0,0,0},1,false);
        Check(effects.Contains(handle),"generic message original effect missing");
        memory.WriteDword(task+96u,handle.id);memory.WriteDword(task+100u,handle.system);
        Check(owner.SlotActive(task+96u),"generic message effect slot inactive");
        owner.ReleaseSlot(task+96u);
        Check(!owner.SlotActive(task+96u),"generic message slot did not release");
        owner.ReleaseTask(task);
    } catch(...) {(void)memory.Free(task);throw;}
    (void)memory.Free(task);
}
} // namespace pal4::portable
