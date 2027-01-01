#include "core/combat/combat_player_writeback.h"
#include "core/combat/combat_roster.h"
#include "core/characters/player_equipment.h"
#include "core/scene/scene_player_passive_skills.h"
#include "core/scene/scene_player_skill_collection.h"
#include "core/scene/scene_player_skill_execution.h"
#include "core/characters/actor_manager_player_collection.h"
#include "core/characters/actor_manager_player_data_transfer.h"
#include "core/combat/combat_actor_status.h"
#include "core/session/game_manager_property_access.h"
#include "core/objects/game_object_property_access.h"
#include "core/characters/player_manager_slot_script_data.h"
#include "core/scripting/script_skill_collection.h"
#include <algorithm>
#include <bit>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
namespace {
constexpr std::uint32_t actor = 0x10000, player = 0x20000, dest = player + 1620;
void Require(bool ok, const char* message) { if (!ok) throw std::logic_error(message); }
PlayerProgress Progress(const PlayerActorState&,const PlayerProgress&);
}

class CombatPlayerWritebackStage final : public IActorManagerPlayerDataTransferRuntime,
                    public IScriptSkillListCleanupRuntime,
                    public IPlayerManagerSlotScriptRuntime,
                    public IGameObjectPropertyRuntime,
                    public ICombatActorStatusRuntime {
public:
    CombatPlayerWritebackStage(const CombatPlayerModel& combat, PlayerRoster& players,std::uint32_t index,
          std::span<const EquipmentInstance> inventory,const OriginalCombatData* data,CombatSkillSystemOwner* skills)
        : players(players),index(index),slot(players.slots_.at(index)), input(combat.ActorState()), state(slot.combat_source.state_),
          input_role(combat.RoleData()), role(slot.combat_source.role_),
          input_collections(combat.Collections()), collections(slot.combat_source.collections_),
          input_equipment(combat.Equipment()), equipment(slot.equipment), instances(inventory),data(data),skills(skills) {}
    ~CombatPlayerWritebackStage() override { slot.progress=Progress(state,slot.progress); }
    PlayerRoster& players;std::uint32_t index;PlayerSlot& slot;
    PlayerActorState input; PlayerActorState& state;
    PlayerRoleState input_role; PlayerRoleState& role;
    PlayerCollections input_collections; PlayerCollections& collections;
    std::array<std::uint32_t,6> input_equipment; std::array<std::uint32_t,6>& equipment;
    std::span<const EquipmentInstance> instances;
    const OriginalCombatData* data;CombatSkillSystemOwner* skills;
    std::unique_ptr<ScenePlayerSkillPropertyHost> scene_host;
    std::unique_ptr<ScenePlayerSkillExecution> scene_execution;
    std::unique_ptr<ScenePlayerSkillCollection> scene_collection;

    GameObjectPropertyState Image() const {
        GameObjectPropertyState image;
        std::copy(state.base.begin(),state.base.end(),image.words.begin()+1);
        std::copy(state.current.begin(),state.current.end(),image.words.begin()+85);
        return image;
    }
    void Store(const GameObjectPropertyState& image) {
        std::copy_n(image.words.begin()+1,84,state.base.begin());
        std::copy_n(image.words.begin()+85,84,state.current.begin());
    }
    void CopyBytes(std::uint32_t d,std::uint32_t s,std::uint32_t n) override {
        if(d==dest+4 && s==actor+4 && n==336) state.base=input.base;
        else if(d==dest+340 && s==actor+340 && n==336) state.current=input.current;
        else if(d==player+2336 && s==actor+896 && n==24) equipment=input_equipment;
        else throw std::logic_error("unexpected Player byte copy");
    }
    void CopyProperty2(std::uint32_t d,std::uint32_t s) override {
        Require(d==dest+676 && s==actor+676,"unexpected timed skill copy"); state.timed=input.timed;
    }
    void CopyProperty(std::uint32_t d,std::uint32_t s) override {
        if(d==dest+692 && s==actor+692) { state.permanent=input.permanent; return; }
        Require(d>=player+2440 && d<player+2520 && (d-(player+2440))%16==0 && s==actor+1000+(d-(player+2440)),"unexpected Player property copy");
        auto i=(d-(player+2440))/16; collections.properties[i]=input_collections.properties[i];
    }
    void CopyWord(std::uint32_t d,std::uint32_t s) override {
        Require(d>=dest+708 && d<dest+716 && s==actor+708+(d-(dest+708)),"unexpected turn value copy");
        state.turn_values[(d-(dest+708))/4]=input.turn_values[(s-(actor+708))/4];
    }
    void CopyArray(std::uint32_t d,std::uint32_t s) override {
        if(d>=player+2360 && d<player+2440 && (d-(player+2360))%16==0 && s==actor+920+(d-(player+2360))) {
            auto i=(d-(player+2360))/16; collections.indexed[i]=input_collections.indexed[i];
        } else if(d==player+2520 && s==actor+1080) collections.learned=input_collections.learned;
        else if(d==player+2536 && s==actor+1096) collections.forbidden=input_collections.forbidden;
        else throw std::logic_error("unexpected Player array copy");
    }
    std::uint32_t ReadWord(std::uint32_t address) override {
        if(address>=actor+1176 && address<actor+1208 && (address-(actor+1176))%4==0)
            return input_role.words[(address-(actor+1176))/4];
        if(address==dest+680 || address==dest+684 || address==dest+696 || address==dest+700) return 0;
        throw std::logic_error("unexpected Player word read");
    }
    void WriteWord(std::uint32_t address,std::uint32_t value) override {
        Require(address>=player+2616 && address<player+2648 && (address-(player+2616))%4==0,"unexpected Player word write");
        role.words[(address-(player+2616))/4]=value;
    }
    void AssignText(std::uint32_t d,std::uint32_t s) override {
        Require(d>=player+2552 && d<player+2616 && (d-(player+2552))%16==0 && s==actor+1112+(d-(player+2552)),"unexpected Player text copy");
        auto i=(d-(player+2552))/16; role.texts[i]=input_role.texts[i];
    }
    void AssignFinalText(std::uint32_t d,std::uint32_t s) override {
        Require(d>=player+2648 && d<player+2728 && (d-(player+2648))%16==0 && s==actor+1208+(d-(player+2648)),"unexpected Player sound copy");
        auto i=(d-(player+2648))/16; role.sounds[i]=input_role.sounds[i];
    }
    std::uint32_t ActorSlot20(std::uint32_t a) override { Require(a==dest,"invalid Player"); return GameObjectPropertyAccess::Get167(Image()); }
    std::uint32_t ActorSlot24(std::uint32_t a,std::uint32_t v) override { Require(a==dest,"invalid Player"); auto x=Image(); auto r=GameObjectPropertyAccess::Set167And83(x,v); Store(x); return r; }
    std::uint32_t ActorSlot52(std::uint32_t a,std::uint32_t i) override { Require(a==dest,"invalid Player"); return GameObjectPropertyAccess::GetIndexed136(Image(),i); }
    void ActorSlot68(std::uint32_t a,std::uint32_t i,std::uint32_t v) override { Require(a==dest,"invalid Player"); (void)SetValue(dest,i,v); }
    void ActorSlot276(std::uint32_t a) override { Require(a==dest,"invalid Player"); (void)PlayerManagerSlotScriptData::Refresh(dest,*this); }
    void CleanupObjectLists(std::uint32_t a) override {
        Require(a==dest,"invalid Scene Player skill cleanup");
        class Cleanup final : public IScriptSkillListCleanupRuntime {
        public:
            explicit Cleanup(PlayerActorState& s):state(s) {
                Require(state.timed.size()<=0x10000u/12u && state.permanent.size()<=0x10000u/8u,
                        "Scene skill cleanup token space exhausted");
                for(const auto& item:state.timed) contexts.push_back(item.context);
                for(const auto& item:state.permanent) contexts.push_back(item.context);
            }
            std::uint32_t ReadWord(std::uint32_t address) override {
                if(address==dest+680u)return timed;
                if(address==dest+684u)return timed+static_cast<std::uint32_t>(state.timed.size()*12u);
                if(address==dest+696u)return permanent;
                if(address==dest+700u)return permanent+static_cast<std::uint32_t>(state.permanent.size()*8u);
                const bool is_timed=address>=timed && address<permanent;
                const auto base=is_timed?timed:permanent;const auto width=is_timed?12u:8u;
                auto& list=is_timed?state.timed:state.permanent;
                Require(address>=base && (address-base)/width<list.size(),"invalid Scene skill read");
                const auto& item=list[(address-base)/width];const auto offset=(address-base)%width;
                if(offset==0u)return std::bit_cast<std::uint32_t>(item.skill_id);
                if(offset==4u){const auto it=std::find(contexts.begin(),contexts.end(),item.context);
                    Require(it!=contexts.end(),"unknown Scene skill context");return static_cast<std::uint32_t>(it-contexts.begin()+1);}
                if(is_timed && offset==8u)return item.elapsed;
                throw std::logic_error("invalid Scene skill field read");
            }
            void WriteWord(std::uint32_t address,std::uint32_t value) override {
                if(address==dest+684u || address==dest+700u){
                    auto& list=address==dest+684u?state.timed:state.permanent;
                    const auto base=address==dest+684u?timed:permanent;const auto width=address==dest+684u?12u:8u;
                    Require(!list.empty() && value==base+(list.size()-1u)*width,"invalid Scene skill end");list.pop_back();return;
                }
                const bool is_timed=address>=timed && address<permanent;
                const auto base=is_timed?timed:permanent;const auto width=is_timed?12u:8u;
                auto& list=is_timed?state.timed:state.permanent;
                Require(address>=base && (address-base)/width<list.size(),"invalid Scene skill write");
                auto& item=list[(address-base)/width];const auto offset=(address-base)%width;
                if(offset==0u)item.skill_id=std::bit_cast<std::int32_t>(value);
                else if(offset==4u){Require(value && value<=contexts.size(),"invalid Scene skill context");item.context=contexts[value-1u];}
                else if(is_timed && offset==8u)item.elapsed=value;
                else throw std::logic_error("invalid Scene skill field write");
            }
            std::uint32_t ResolveSkillRecord(std::uint32_t skill) override {return skill;}
            std::uint32_t InvokeVirtual(std::uint32_t object,std::uint32_t slot,std::span<const std::uint32_t> args) override {
                // Player script vtables 842F60/8430E8 use the reviewed empty 5A6010.
                Require(object==dest && slot==304u && args.size()==1u,"unexpected Scene skill removal callback");return 0;
            }
        private:
            PlayerActorState& state;std::vector<std::uint64_t> contexts;
            const std::uint32_t timed=0x30000u,permanent=0x40000u;
        } cleanup(state);
        (void)ScriptSkillCollection::CleanupObjectLists(a,cleanup);
    }
    void ProcessCollections(std::uint32_t p) override {
        Require(p==player,"invalid Player");
        if(data && skills) {
            const auto passives=CollectScenePlayerPassiveSkills(*data,*skills,equipment,instances,collections);
            if(!passives.empty()) {
                scene_host=std::make_unique<ScenePlayerSkillPropertyHost>(players,index);
                scene_execution=std::make_unique<ScenePlayerSkillExecution>(*skills,*scene_host);
                scene_collection=std::make_unique<ScenePlayerSkillCollection>(*skills,*scene_execution,*scene_host,
                    [this]{ActorSlot276(dest);},[this]{
                        image_for_vital=Image();(void)CombatActorStatus::UpdateHealthStatus(dest,*this);Store(image_for_vital);
                    });
                for(const auto skill:passives)(void)scene_collection->Apply(skill);
            }
        } else {
            for(const auto sequence:equipment)if(sequence) {
                const auto it=std::find_if(instances.begin(),instances.end(),[sequence](const auto& item){return item.sequence==sequence;});
                if(it!=instances.end())Require(!it->snapshot.skill,"Scene equipment skill processing is not bound");
            }
            for(const auto& list:collections.indexed)
                Require(std::none_of(list.begin(),list.end(),[](auto id){return id!=0;}),"Scene Player indexed skill processing is not bound");
            Require(std::none_of(collections.learned.begin(),collections.learned.end(),[](auto id){return id!=0;}),"Scene Player learned skill processing is not bound");
        }
        ActorSlot276(dest);
    }
    void ResetObjectProperties(std::uint32_t a) override { (void)ScriptSkillCollection::ResetObjectProperties(a,static_cast<IScriptSkillListCleanupRuntime&>(*this)); }
    std::uint32_t ResolveSkillRecord(std::uint32_t) override { throw std::logic_error("skill cleanup is not bound"); }
    std::uint32_t InvokeVirtual(std::uint32_t a,std::uint32_t slot,std::span<const std::uint32_t> args) override {
        Require(a==dest && args.size()==1 && args[0]==0,"unexpected reset call"); auto x=Image(); GameManagerPropertyState m;
        std::copy_n(x.words.begin(),m.words.size(),m.words.begin()); std::uint32_t r{};
        switch(slot) {
        case 140:r=GameManagerPropertyAccess::Set158(m,0);break; case 148:r=GameManagerPropertyAccess::Set159(m,0);break;
        case 156:r=GameManagerPropertyAccess::Set160(m,0);break; case 164:r=GameManagerPropertyAccess::Set161(m,0);break;
        case 180:r=GameManagerPropertyAccess::Set163(m,0);break; case 188:r=GameManagerPropertyAccess::Set164(m,0);break;
        case 196:r=GameManagerPropertyAccess::Set165(m,0);break; case 204:r=GameManagerPropertyAccess::Set166(m,0);break;
        default:throw std::logic_error("unexpected reset property"); }
        std::copy(m.words.begin(),m.words.end(),x.words.begin()); Store(x); return r;
    }
    std::uint32_t GetValue(std::uint32_t,std::uint32_t i) override { return GameObjectPropertyAccess::GetIndexed136(Image(),i); }
    std::uint32_t GetMaximum(std::uint32_t,std::uint32_t i) override { return state.current.at(1+i); }
    std::uint32_t SetValue(std::uint32_t,std::uint32_t i,std::uint32_t v) override {
        image_for_vital=Image(); auto result=GameObjectPropertyAccess::SetIndexed136(image_for_vital,dest,i,std::bit_cast<std::int32_t>(v),*this); Store(image_for_vital); return result;
    }
    std::uint32_t ReadDword(std::uint32_t a) override { Require(a>=dest+4 && a<dest+340 && (a-dest-4)%4==0,"invalid refresh read");return state.base[(a-dest-4)/4]; }
    void WriteDword(std::uint32_t a,std::uint32_t v) override { Require(a>=dest+340 && a<dest+676 && (a-dest-340)%4==0,"invalid refresh write");state.current[(a-dest-340)/4]=v; }
    void ProcessInventory(std::uint32_t,std::uint32_t,std::uint32_t) override { ApplyPlayerEquipmentStats(state.current,equipment,instances); }
    void ProcessSkills(std::uint32_t object,std::uint32_t mode,std::uint32_t) override {
        Require(object==dest,"invalid Scene Player skill refresh");
        if(scene_collection)scene_collection->Process(mode);
        else Require(state.timed.empty() && state.permanent.empty(),"Scene Player skill batch is not bound");
    }
    std::uint32_t CallGetter(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override { throw std::logic_error("unexpected vital getter"); }
    std::uint32_t CallSetter(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override { throw std::logic_error("unexpected vital setter"); }
    void NotifyHealthStatus(std::uint32_t a) override { (void)CombatActorStatus::UpdateHealthStatus(a,*this); }
    std::int32_t Query(std::uint32_t,std::uint32_t) override { throw std::logic_error("unexpected status query"); }
    std::int32_t QueryIndexed(std::uint32_t,std::uint32_t offset,std::uint32_t i) override {
        if(offset==0x30) return std::bit_cast<std::int32_t>(GameObjectPropertyAccess::GetIndexed86(image_for_vital,i));
        if(offset==0x34) return std::bit_cast<std::int32_t>(GameObjectPropertyAccess::GetIndexed136(image_for_vital,i));
        throw std::logic_error("unexpected status indexed query");
    }
    std::int32_t Set(std::uint32_t,std::uint32_t offset,std::int32_t v) override {
        Require(offset==0xac,"unexpected status setter"); GameManagerPropertyState m;
        std::copy_n(image_for_vital.words.begin(),m.words.size(),m.words.begin()); (void)GameManagerPropertyAccess::Set162(m,v);
        std::copy(m.words.begin(),m.words.end(),image_for_vital.words.begin()); return v;
    }
    std::uint8_t ReadByte(std::uint32_t) override { throw std::logic_error("unexpected byte read"); }
    void WriteByte(std::uint32_t,std::uint8_t) override { throw std::logic_error("unexpected byte write"); }
    void EraseText(std::uint32_t,std::uint32_t,std::uint32_t) override { throw std::logic_error("unexpected text erase"); }
    bool AllocateText(std::uint32_t,std::uint32_t,std::uint8_t) override { throw std::logic_error("unexpected text allocation"); }
    void SetTextSize(std::uint32_t,std::uint32_t) override { throw std::logic_error("unexpected text size"); }
    void ActorSlot16(std::uint32_t,std::uint32_t) override { throw std::logic_error("unexpected ActorSlot16"); }
    std::uint32_t TemporaryTextRecord() override { throw std::logic_error("unexpected temporary text"); }
    void SetErrorFlag(std::uint32_t,std::uint8_t) override { throw std::logic_error("unexpected error flag"); }
    void SetProperty278(std::uint32_t,std::uint32_t,std::uint32_t) override { throw std::logic_error("unexpected property278"); }
    std::uint32_t Free(std::uint32_t) override { throw std::logic_error("unexpected free"); }
private: GameObjectPropertyState image_for_vital;
};

namespace {
PlayerStats Stats(const std::array<std::uint32_t,84>& w) {
    PlayerStats s; std::copy_n(w.begin()+1,8,s.core.begin());
    for(std::size_t i=0;i<4;++i) s.rates[i]=std::bit_cast<float>(w[9+i]);
    for(std::size_t i=0;i<6;++i) { s.attack[i]=w[13+i]; s.react[i]=std::bit_cast<float>(w[19+i]); s.extract[i]=std::bit_cast<float>(w[25+i]); }
    std::copy_n(w.begin()+31,5,s.elements.begin()); return s;
}
PlayerProgress Progress(const PlayerActorState& state,const PlayerProgress& old) {
    auto p=old; p.base=Stats(state.base); p.effective=Stats(state.current);
    p.level=std::bit_cast<std::int32_t>(state.current[55]); p.experience=std::bit_cast<std::int32_t>(state.current[56]);
    p.hp=std::bit_cast<std::int32_t>(state.current[58]); p.rage=std::bit_cast<std::int32_t>(state.current[59]); p.mp=std::bit_cast<std::int32_t>(state.current[60]); p.dead=p.hp<=0; return p;
}
}

void SyncCombatPlayers(const CombatRoster& combat,PlayerRoster& players,std::span<const EquipmentInstance> inventory,
    const OriginalCombatData* data,CombatSkillSystemOwner* skills) {
    Require(!players.GraphicsSuspended(),"Scene Player graphics are suspended");
    Require(bool(data)==bool(skills),"Scene Player skill dependencies are incomplete");
    if(combat.TemporaryParty())return;
    std::vector<std::uint32_t> tokens;
    for(const auto& entry:combat.Players()) {
        if(entry.source_index>=4)continue;
        Require(entry.model && entry.source_index<players.Slots().size(),"invalid Combat Player");
        tokens.push_back(static_cast<std::uint32_t>(tokens.size()+1));
    }
    class Sync final : public IActorManagerPlayerSyncRuntime {
    public:
        Sync(const CombatRoster& c,PlayerRoster& p,std::span<const EquipmentInstance> i,
             const OriginalCombatData* d,CombatSkillSystemOwner* s)
            : combat(c),players(p),inventory(i),data(d),skills(s) {}
        std::uint32_t ReadWord(std::uint32_t address) override {
            Require(address>=1193 && address-1193<combat.Players().size(),"invalid Combat Player token");
            return combat.Players()[address-1193].model->RoleData().words[4];
        }
        std::uint32_t PlayerManager() override { return 1; }
        std::uint32_t FindPlayer(std::uint32_t manager,std::uint32_t index) override {
            Require(manager==1 && index<players.Slots().size(),"invalid Scene Player index"); return index+1;
        }
        void CopyActorToPlayer(std::uint32_t token,std::uint32_t target) override {
            Require(token && token<=combat.Players().size(),"invalid Player transfer");
            const auto& entry=combat.Players()[token-1];
            Require(target==entry.source_index+1,"Combat Player source index changed");
            const auto& slot=players.Slots()[entry.source_index];
            Require(players.Prepared() && slot.inventory_enabled && slot.combat_source.Ready(),"Scene Player is not ready");
            Require(std::none_of(slot.progress.element_bonus.begin(),slot.progress.element_bonus.end(),[](auto value){return value!=0;}),"Player element bonus source is not bound");
            CombatPlayerWritebackStage stage(*entry.model,players,entry.source_index,inventory,data,skills);
            (void)ActorManagerPlayerDataTransfer::CopyToPlayer(actor,player,stage);
        }
        const CombatRoster& combat; PlayerRoster& players; std::span<const EquipmentInstance> inventory;
        const OriginalCombatData* data;CombatSkillSystemOwner* skills;
    } sync(combat,players,inventory,data,skills);
    ActorManagerPlayerCollection::SyncPlayers(tokens,sync);
}
}
