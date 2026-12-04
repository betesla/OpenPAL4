#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_model_binding.h"
#include "core/effects/effect_playback.h"
#include "core/objects/object_memory.h"
#include "core/scripting/native_script_event_router.h"
#include <iostream>
#include <stdexcept>

namespace pal4::portable {
void VerifyActorEffectOwnerOriginal(CombatActorEffectOwner& owner,CombatActorRegistry& registry,
    EffectPlayback& effects,pal4::NativeScriptEventRouter& router,ObjectMemory& memory,
    std::uint32_t actor,std::uint32_t image){
    const auto check=[](bool value,const char* text){if(!value)throw std::logic_error(text);};
    auto& model=registry.Monster(actor).ModelBinding().SceneModel();
    const auto position=model.View().position;const auto before=registry.BorrowCount(actor);
    unsigned seen{};std::uint32_t event_token{};
    const auto subscription=router.Subscribe(router.Key("ae_attach_effect"),2,[&](std::uint32_t token){
        const auto record=owner.AttachPayload(token);event_token=token;
        check(record.actor==actor && record.group==effects.GroupToken(),"attachment typed actor/group identity");
        check(memory.ReadDword(token)==image+716u && memory.ReadDword(token+4u)==record.id &&
              memory.ReadDword(token+8u)==record.group,"attachment shared twelve-byte record differs");
        ++seen;
    });
    EffectPlayback::Handle effect{0xffffffffu,0u};
    struct Cleanup {
        pal4::NativeScriptEventRouter& router;std::uint32_t subscription;
        EffectPlayback& effects;EffectPlayback::Handle& effect;ICombatSceneModel& model;std::array<float,3> position;
        ~Cleanup(){(void)router.Unsubscribe(subscription);effects.Release(effect,true);model.SetPosition(position);}
    } cleanup{router,subscription,effects,effect,model,position};
    const auto loaded=owner.Setup(actor,image).LoadNamedEffect(image,"HW_TH03.1","hook_ef_pos");
    effect={loaded.id,loaded.owner};
    check(effects.Contains(effect) && seen==1 && !owner.OwnsAttachPayload(event_token),"original attachment did not create or retire its actual event");
    check(registry.BorrowCount(actor)==before+1u,"attachment T1 did not retain its actual actor");
    owner.BindLiveTarget(actor,effect.id,effect.system);
    check(registry.BorrowCount(actor)==before+1u,"rebinding actual target leaked the previous actor lease");
    bool rejected=false;
    try{owner.BindLiveTarget(actor,effect.id,effect.system+1u);}catch(const std::logic_error&){rejected=true;}
    check(rejected && registry.BorrowCount(actor)==before+1u,"foreign effect target changed actor ownership");
    const auto* dialog=effects.Dialog(effect);check(dialog!=nullptr,"original attachment Dialog missing");
    check(dialog->ReadLiveTarget("T1")==std::optional<Point3>{position},"attachment target did not read current actor position");
    auto moved=position;moved[0]+=13.f;model.SetPosition(moved);
    check(dialog->ReadLiveTarget("T1")==std::optional<Point3>{moved},"attachment T1 froze actor position");
    model.SetPosition(position);
    owner.RegisterDynamic(actor,7,effect.id,effect.system);
    owner.RegisterDynamic(actor,-2,effect.id,effect.system);
    effects.Release(effect,true);
    check(registry.BorrowCount(actor)==before,"cached attachment retained actor target lease");
    // The real roster retirement that follows must traverse these actual
    // registered records through shared 52DE40, including stale weak handles.
    std::cout<<"original actor attachment: typed payload, dynamic T1, lease release and two dynamic records passed\n";
}
}
