#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_action_events.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/combat_attack_actions.h"
#include "core/combat/combat_ending_level_effect.h"
#include "core/combat/combat_fend_off_services.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_reaction_owner.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_task_queue.h"
#include "core/combat/combat_win_actions.h"
#include "core/effects/effect_playback.h"
#include "core/scripting/native_script_event_router.h"
#include "core/base/random_number_generator.h"
#include <algorithm>
#include <cctype>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>

namespace pal4::portable {
EffectPlayback::Handle TestOriginalCombatResultActions(CombatStartOwner& start,ChapterCombatSystemOwner& system,
    CombatSkillSystemOwner& skills,CombatAttackActions& attacks,CombatReactionOwner& reaction,
    CombatFendOffServices& fend,CombatActorActionEvents& events,CombatActorStartMotion& motion,
    CombatActorEffectOwner& effects_owner,EffectPlayback& effects,NativeScriptEventRouter& router,
    RandomNumberGenerator& random,const std::function<void(float)>& advance){
    auto check=[](bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);};
    auto* stage=start.StageEntry();check(stage && !stage->PlayerStage().empty() && bool(advance),"result contract requires staged original Player and frame");
    auto& actors=start.Registry();auto& queue=attacks.TaskQueue();const auto actor=stage->PlayerStage().front();
    check(queue.Count()==0u && actors.Player(actor).FacetState()!=7u,"result contract requires idle queue and Player outside state 7");
    const auto base_leases=actors.BorrowCount(actor);
    CombatWinActions win(system,actors,skills,reaction,attacks.MessageActions(),fend,queue,events,
        [&](auto id){return motion.FormationPosition(id);},
        [&](auto id){actors.Player(id).Cache().RestoreRequestedModel(router,[&]{(void)skills.SkillSystemAddress();});});
    struct QueueCleanup{CombatTaskQueue& q;~QueueCleanup(){try{q.Clear();}catch(...){std::terminate();}}} cleanup{queue};
    unsigned state_events{};const auto subscription=router.Subscribe(router.Key("ae_state_changed"),1u,[&](std::uint32_t token){
        if(events.OwnsCurrentPayload(token) && events.Actor(token)==actor && actors.Player(actor).FacetState()==7u)++state_events;
    });
    struct Subscription{NativeScriptEventRouter& r;std::uint32_t token;~Subscription(){(void)r.Unsubscribe(token);}} sub{router,subscription};
    auto run=[&](std::uint32_t task,std::string expected,const RandomNumberGenerator& expected_rng){
        struct Pending{CombatWinActions& win;CombatTaskQueue& queue;std::uint32_t task;~Pending(){if(task && win.Owns(task) && !queue.Contains(task))win.Cancel(task);}} pending{win,queue,task};
        check(task && win.Identity(task)==actor && queue.Register(task)==task,"result action registration failed");
        check(random.Index()==expected_rng.Index(),"result action random sample count differs");
        for(unsigned i=0;i<RandomNumberGenerator::kStateCount;++i)check(random.StateAt(i)==expected_rng.StateAt(i),"result action random state differs");
        bool observed{};unsigned frames{};
        while(queue.Count() && frames<1200u){advance(1.f/60.f);++frames;auto action=std::string(actors.Player(actor).Playback().Action());
            std::transform(action.begin(),action.end(),action.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
            observed|=action==expected;}
        check(!queue.Count() && !win.Owns(task) && observed,"result action did not play and retire naturally");
        check(actors.BorrowCount(actor)==base_leases,"result action retained Player lease");
        std::cout<<"original result actor="<<actor<<" action="<<expected<<" frames="<<frames<<" retired leases="<<base_leases<<'\n';
    };
    auto expected_rng=random;const auto selected=expected_rng.Next()%1000u<500u?"z14":"z15";
    run(win.Create(actor),selected,expected_rng);
    const auto level_rng=random;run(win.CreateLevelUp(actor),"z16",level_rng);
    const auto duplicate=win.CreateLevelUp(actor);if(duplicate)win.Discard(duplicate);
    check(actors.Player(actor).FacetState()==7u && state_events==1u && !duplicate,"LevelUp state event or duplicate guard differs");
    CombatEndingLevelEffect level_effect(effects_owner,[&](auto id){return motion.ActorImage(id);});
    unsigned finished{};std::uint32_t effect_id{};int listener{};
    effects.BindFinishListener(&listener,[&](auto handle,std::int32_t){if(handle.id==effect_id && handle.system==effects.GroupToken())++finished;});
    struct FinishSubscription{EffectPlayback& effects;const void* owner;~FinishSubscription(){effects.UnbindFinishListener(owner);}} finish{effects,&listener};
    const auto token=level_effect.Spawn(actor,"EFF17","hook_ef_pos");
    const auto handle=level_effect.Handle(token);effect_id=handle.id;
    check(effects.Contains(handle),"EFF17 handle is not active");level_effect.Reset(token);
    check(effects.Contains(handle),"ResetThunk stopped EFF17");
    constexpr unsigned frames=180u;for(unsigned i=0;i<frames;++i)advance(1.f/60.f);
    check(!finished && effects.Contains(handle),"persistent EFF17 stopped before CombatEnd");
    std::cout<<"original EFF17 remains active after "<<frames<<" frames; CombatEnd owns retirement\n";
    win.Close();
    return handle;
}
}
