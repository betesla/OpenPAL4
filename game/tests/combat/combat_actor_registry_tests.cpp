#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_action_controller.h"
#include "core/combat/combat_command_selection.h"
#include "core/combat/combat_joint_event_owner.h"
#include "ui/game/control_page_view.h"
#include "core/objects/object_memory.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/characters/original_player_data.h"
#include "core/scripting/native_script_event_router.h"
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Events final:ICombatLiveStatEvents {
    void MirrorCurrentStat4(std::int32_t) override{throw std::logic_error("unexpected stat event");}
    void HealthStateChanged(std::int32_t,std::int32_t) override{throw std::logic_error("unexpected health event");}
    void BecameAlive() override{throw std::logic_error("unexpected revival");}
    void CurrentStatChanged(std::uint32_t,std::int32_t,std::int32_t) override{throw std::logic_error("unexpected stat write");}
};
struct ManualAttack final:ICombatAttackSelection {
    std::uint32_t AttackMode(std::uint32_t) override{return 0;}
    std::optional<std::uint32_t> FirstOpposingActor(std::uint32_t) override{return std::nullopt;}
};
}
int main(int argc,char** argv){try{
    if(argc!=2)throw std::invalid_argument("expected original gamedata directory");
    const std::filesystem::path path(argv[1]);
    const auto database=ReadOriginalDatabasePackage(path);
    const auto combat_data=ReadOriginalCombatData(database);
    const auto player_data=ReadOriginalPlayerData(database);
    auto source=std::make_shared<ArenaSource>(path);
    PlayerRoster players;players.Prepare(player_data.roles,player_data.upgrades,[&](std::string_view model){
        return source->ReadOriginalActorResource("gamedata\\PALActor\\"+std::string(model)+"\\",model,{},true);
    });
    Events events;const auto& slot=players.Slots()[0];
    CombatPlayerModel player(slot,{},slot.role.Text("RA_MODEL"),events);
    CombatMonsterModel first(combat_data,2500,1),second(combat_data,2501,2);
    CombatActorRegistry registry;
    const auto player_id=registry.Register(player),first_id=registry.Register(first),second_id=registry.Register(second);
    Check(registry.Size()==3 && player_id && first_id>player_id && second_id>first_id,"Combat registry identities alias");
    Check(registry.Kind(player_id)==CombatActorKind::player && registry.Kind(first_id)==CombatActorKind::monster,"Combat registry kind differs");
    Check(&registry.Player(player_id)==&player && &registry.Monster(first_id)==&first && &registry.Monster(second_id)==&second,"Combat registry does not resolve actual model");
    Check(registry.Find(player)==player_id && registry.Find(first)==first_id,"Combat registry reverse lookup differs");
    auto lease=registry.Retain(first_id);auto moved=std::move(lease);
    bool held=false;try{registry.Unregister(first_id);}catch(const std::logic_error&){held=true;}
    Check(held && registry.Contains(first_id),"leased actor retired");
    auto second_lease=registry.Retain(first_id);moved.Reset();held=false;
    try{registry.Unregister(first_id);}catch(const std::logic_error&){held=true;}
    Check(held,"second actor lease was lost");second_lease.Reset();
    bool rejected=false;try{(void)registry.Register(first);}catch(const std::logic_error&){rejected=true;}
    Check(rejected && registry.Size()==3,"duplicate Combat model registration accepted");
    rejected=false;try{(void)registry.Monster(player_id);}catch(const std::invalid_argument&){rejected=true;}
    Check(rejected,"Player identity resolved as Monster");
    rejected=false;try{(void)registry.Player(first_id);}catch(const std::invalid_argument&){rejected=true;}
    Check(rejected,"Monster identity resolved as Player");
    pal4::NativeScriptEventRouter router;unsigned calls{};
    {
        ObjectMemory memory;
        ManualAttack attack;
        CombatCommandSelection commands(memory,registry,router,attack);
        CombatJointEventOwner joint(memory,registry,router);
        bool shown=false,enabled=false,target=false,allowed=false;
        unsigned tutorials=0,confirmed=0;
        const auto selecting=router.Subscribe(router.Key("start_select_target"),3u,[&](auto record){
            Check(commands.ReadWord(record,12u)==4u,"Action sent the wrong command");
            target=true;
        });
        CombatActionController action(router,registry,joint,commands,{
            [&](bool value){shown=value;},[&](bool value){enabled=value;},
            [&](unsigned index){Check(index==9u,"Action used the wrong tutorial");++tutorials;},
            [&](auto id){return id==player_id && allowed;},
            [&](auto key){if(!target || key!=28u)return false;target=false;++confirmed;return true;}});
        (void)joint.EmitUiControl(player_id);
        Check(shown && !enabled && action.CurrentActor()==player_id &&
              registry.BorrowCount(player_id)==1,"Action did not own the current Player");
        ControlPointerEvent click{ControlPointerEvent::Kind::activate,"BtnAttack"};
        Check(!action.Pointer(click) && !action.Key(2u),"Action ignored attack availability");
        allowed=true;
        (void)joint.EmitUiControl(player_id);
        Check(enabled && tutorials==2,"Action did not refresh attack permission");
        click.control="BtnDefend";
        Check(!action.Pointer(click),"Action accepted an unbound command");
        click.control="BtnAttack";
        Check(action.Pointer(click) && target && !shown && !action.CurrentActor() &&
              registry.BorrowCount(player_id)==0,"Action attack did not release UI control");
        Check(action.Key(28u) && confirmed==1,"Action handed off target confirmation incorrectly");
        (void)joint.EmitUiControl(player_id);
        Check(action.Key(2u) && target && !shown && !action.CurrentActor(),
              "Original numeric 1 did not start attack target selection");
        Check(!action.Key(2u) && target,"Action shortcut retriggered during target selection");
        Check(action.Key(28u) && confirmed==2,"Attack shortcut skipped target confirmation");
        (void)joint.EmitUiControl(player_id);
        (void)router.Dispatch("combat_start",0);
        Check(!shown && !action.CurrentActor(),"combat_start did not close Action UI");
        action.Close();
        (void)joint.EmitUiControl(player_id);
        Check(tutorials==4 && !shown && memory.AllocationCount()==0,"Closed Action retained live input");
        (void)router.Unsubscribe(selecting);
        std::uint32_t committed{},resource{};
        std::string_view selected,selector;
        const auto commit=router.Subscribe(router.Key("re_select_command_target"),2u,[&](auto record){
            committed=commands.ReadWord(record,12u);
            resource=commands.ReadWord(record,8u);
        });
        commands.BindResourceCommand(pal4::CombatActionKind::Property,
            [](auto id){return id==3024u;},[](auto){return 3u;},[](auto){return 1u;});
        CombatActionController full(router,registry,joint,commands,{
            [&](bool value){shown=value;},[](bool){},[](unsigned){},[](auto){return true;},[](auto){return false;},
            [&](auto name,auto actor){Check(actor==player_id,"Selector lost player identity");selector=name;return true;},
            [](auto,auto){return true;},
            [&](auto name,bool,bool focused){if(focused)selected=name;}});
        (void)joint.EmitUiControl(player_id);
        Check(full.Key(200u) && selected=="BtnMagic","Original up link did not focus Magic");
        Check(full.Key(28u) && selector=="BtnMagic","Enter did not open the focused selector");
        Check(full.Key(3u) && selector=="BtnArticle","Numeric 2 did not select Item");
        commands.DispatchItem(player_id,3024u);
        Check(committed==2u && resource==3024u && !shown,"Item did not commit the original typed payload");
        (void)joint.EmitUiControl(player_id);
        Check(full.Key(6u) && committed==5u && !shown,"Numeric 5 did not commit Defend");
        (void)joint.EmitUiControl(player_id);
        Check(full.Key(7u) && committed==3u && !shown,"Numeric 6 did not commit Flee");
        full.Close();
        (void)router.Unsubscribe(commit);
        commands.UnbindResourceCommand(pal4::CombatActionKind::Property);
        Check(memory.AllocationCount()==0,"Combat command record leaked");
    }
    const auto subscription=router.Subscribe(router.Key("me_join_stage"),2,[&](std::uint32_t actor){
        Check(&registry.Monster(actor)==&first,"event resolved another Combat owner");++calls;
    });
    Check(router.SubscriptionMatches(subscription,"me_join_stage",2) &&
          !router.SubscriptionMatches(subscription,"me_join_scene",2) &&
          !router.SubscriptionMatches(subscription,"me_join_stage",3) &&
          !router.SubscriptionMatches(0,"me_join_stage",2),"router binding metadata differs");
    Check(router.Dispatch("me_join_stage",first_id)==1 && calls==1,"real router lost registered actor");
    registry.Unregister(first_id);
    Check(!registry.Contains(first_id) && !registry.Find(first),"retired Combat identity remained live");
    rejected=false;try{(void)router.Dispatch("me_join_stage",first_id);}catch(const std::out_of_range&){rejected=true;}
    Check(rejected && calls==1,"stale event reached a retired model");
    Check(router.Unsubscribe(subscription),"Combat subscriber did not retire");
    Check(!router.SubscriptionMatches(subscription,"me_join_stage",2),"retired subscription metadata remained live");
    const auto next=registry.Register(first);
    Check(next>second_id && !registry.Contains(first_id) && &registry.Monster(next)==&first,"Combat identity reused after retirement");
    registry.Unregister(next);registry.Unregister(second_id);registry.Unregister(player_id);
    Check(!registry.Size() && !registry.Contains(0),"Combat registry did not empty");
    rejected=false;try{registry.Unregister(first_id);}catch(const std::out_of_range&){rejected=true;}
    Check(rejected,"unknown Combat retirement accepted");
    std::cout<<"original Player/Monster models and live Combat event identities passed\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
