#include "core/combat/combat_command_selection.h"
#include "core/objects/object_memory.h"
#include "core/combat/combat_actor_registry.h"
#include "core/scripting/native_script_event_router.h"
#include "core/characters/actor_facet_event_record.h"
#include "core/combat/combat_extended_event_dispatcher.h"
#include "core/combat/combat_command_playback.h"
#include "core/combat/combat_action_console_window_actions.h"
#include <array>
#include <map>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
struct CombatCommandSelection::Impl final : IActorFacetEventRecordRuntime,
    ICombatExtendedEventDispatchRuntime, ICombatCommandPlaybackRuntime, ICombatActionCommandRuntime {
    ObjectMemory& memory; CombatActorRegistry& actors; NativeScriptEventRouter& router;
    ICombatAttackSelection& selection;
    std::map<std::uint32_t,std::uint32_t> records;
    std::map<std::uint32_t,std::optional<std::uint32_t>> cursors;
    std::uint32_t subscription{}, next_cursor{1};
    std::uint32_t producer_actor{},producer_record{};
    struct Resource {
        std::function<bool(std::uint32_t)> validate;
        std::function<std::uint32_t(std::uint32_t)> target,command_type;
        std::function<bool(std::uint32_t,std::uint32_t)> can_use;
        CombatSkillPreview preview;
        bool Contains(std::uint32_t id) const {return validate && validate(id);}
        bool CanUse(std::uint32_t actor,std::uint32_t id) const {
            return Contains(id) && (!can_use || can_use(actor,id));
        }
    };
    std::array<Resource,3> resources;
    const Resource& GetResource(CombatActionKind kind) const {return resources.at(static_cast<unsigned>(kind));}
    static constexpr std::uint32_t window=0xffff0000u;
    Impl(ObjectMemory& m,CombatActorRegistry& a,NativeScriptEventRouter& r,ICombatAttackSelection& s)
        :memory(m),actors(a),router(r),selection(s) {
        static const int command_domain{};
        router.ClaimTypedPayloadOwner(this,&command_domain);
        try { subscription=router.Subscribe(router.Key("re_select_command"),3,[this](auto record){
            if(router.CurrentTypedPayloadOwner()!=this)return;
            Check(record); CombatExtendedEventDispatcher::Dispatch(0,record,*this);
        }); } catch(...) { router.ReleaseTypedPayloadOwner(this); throw; }
    }
    ~Impl(){(void)router.Unsubscribe(subscription);router.ReleaseTypedPayloadOwner(this);}
    void Check(std::uint32_t r) const {if(!records.contains(r))throw std::out_of_range("expired Combat command record");}
    std::uint32_t ReadWord(std::uint32_t p) override {
        if(p==window+0x58u && producer_record)return producer_actor;
        for(const auto& [r,a]:records) { (void)a; if(p>=r && p-r<16 && (p-r)%4==0)return memory.ReadDword(p); }
        throw std::out_of_range("Combat command field");
    }
    void WriteWord(std::uint32_t p,std::uint32_t v) override {
        (void)ReadWord(p); memory.WriteDword(p,v);
    }
    void ResetTemporaryHandle(std::uint32_t&,std::uint32_t&) override {throw std::logic_error("unexpected effect handle");}
    std::uint32_t BuildActionPayload(std::uint32_t actor) override {
        if(!producer_record || actor!=producer_actor)throw std::logic_error("Combat action producer identity");
        return ActorFacetEventRecord::ConstructFixedMode(producer_record,actor,*this);
    }
    std::uint32_t EventRouter() override {return 1;}
    std::uint32_t ProcessEvent(std::uint32_t r,std::uint32_t key,std::uint32_t record,std::uint32_t mode) override {
        if(r!=1 || key!=0x8b62d0u || mode!=1 || record!=producer_record)throw std::logic_error("Combat action event route");
        return router.DispatchTyped("re_select_command",record,this);
    }
    void SelectMagic(std::uint32_t e) override {CombatCommandPlayback::PlayMagic(e,*this);}
    void SelectStunt(std::uint32_t e) override {CombatCommandPlayback::PlayStunt(e,*this);}
    void UseProperty(std::uint32_t e) override {CombatCommandPlayback::UseProperty(e,*this);}
    void SelectAttack(std::uint32_t e) override {CombatCommandPlayback::SelectAttack(e,*this);}
    std::uint32_t ScriptEventRouter() override {return 1;}
    void ProcessByteEvent(std::uint32_t r,std::uint32_t key,std::uint8_t,std::uint32_t mode) override {
        DispatchLocalByte(r,key,mode);
    }
    void ProcessRecordEvent(std::uint32_t r,std::uint32_t key,std::uint32_t record,std::uint32_t mode) override {
        DispatchEvent(r,key,record,mode,false);
    }
    void DispatchLocalByte(std::uint32_t r,std::uint32_t k,std::uint32_t mode) override {
        if(r!=1 || k!=0x8b62d8u || mode!=1)throw std::logic_error("Combat close route");
        (void)router.Dispatch("re_close_ui_control",0);
    }
    void DispatchEvent(std::uint32_t r,std::uint32_t k,std::uint32_t e,std::uint32_t mode,bool pointer) override {
        Check(e); if(r!=1 || mode!=1)throw std::logic_error("Combat target route");
        if(pointer && k==0x8b62d8u){(void)router.Dispatch("re_close_ui_control",0);return;}
        if(pointer)throw std::logic_error("Combat target pointer route");
        const char* name=k==0x8b62ccu?"re_select_command_target":k==0x8b8b74u?"start_select_target":nullptr;
        if(!name)throw std::logic_error("unknown Combat target route");
        const auto target=memory.ReadDword(e+4);
        auto lease=target?actors.Retain(target):CombatActorRegistry::Lease{};
        (void)router.DispatchTyped(name,e,this);
    }
    std::uint32_t GameDatabase() override {return 1u;}
    std::uint32_t FindResource(std::uint32_t db,std::uint32_t id,CombatActionKind kind) const {
        if(db!=(kind==CombatActionKind::Property?1u:13u))throw std::logic_error("Combat command database identity");
        return GetResource(kind).Contains(id)?id:0u;
    }
    std::uint32_t FindMagic(std::uint32_t db,std::uint32_t id) override {return FindResource(db,id,CombatActionKind::Magic);}
    std::uint32_t FindStunt(std::uint32_t db,std::uint32_t id) override {return FindResource(db,id,CombatActionKind::Stunt);}
    std::uint32_t FindProperty(std::uint32_t db,std::uint32_t id) override {return FindResource(db,id,CombatActionKind::Property);}
    std::uint32_t MagicTargetMode(std::uint32_t id) override {return GetResource(CombatActionKind::Magic).target(id);}
    std::uint32_t StuntTargetMode(std::uint32_t id) override {return GetResource(CombatActionKind::Stunt).target(id);}
    std::uint32_t PropertyTargetMode(std::uint32_t id) override {return GetResource(CombatActionKind::Property).target(id);}
    std::uint32_t ActorFromFacet(std::uint32_t e) override {Check(e);return records.at(e);}
    std::uint32_t ActorAttackMode(std::uint32_t a) override {return selection.AttackMode(a);}
    std::uint32_t SelectCandidates(std::uint32_t a,std::uint32_t e) override {
        Check(e);if(records.at(e)!=a || !next_cursor)throw std::logic_error("Combat candidate identity");
        auto target=selection.FirstOpposingActor(a);if(target && !actors.Contains(*target))throw std::invalid_argument("foreign Combat target");
        auto c=next_cursor++;cursors.emplace(c,target);return c;
    }
    std::int32_t CandidateCount(std::uint32_t c) override {return cursors.at(c)?1:0;}
    std::uint32_t CurrentCandidate(std::uint32_t c) override {return cursors.at(c).value_or(0);}
    void DestroyCandidates(std::uint32_t c) override {if(!cursors.erase(c))throw std::logic_error("foreign Combat cursor");}
    void ReportInvalidTargetMode(std::uint32_t) override {throw std::logic_error("invalid Combat target mode");}
    void Dispatch(std::uint32_t actor,CombatActionKind kind,std::uint32_t id=0){
        using enum CombatActionKind;
        const bool resource=kind==Magic || kind==Stunt || kind==Property;
        if(resource && !GetResource(kind).CanUse(actor,id))throw std::invalid_argument("unavailable Combat resource command");
        auto lease=actors.Retain(actor);
        const auto record=memory.Allocate(16);
        if(!record)throw std::bad_alloc();
        const auto previousActor=producer_actor,previousRecord=producer_record;
        struct RecordScope {
            Impl& owner;std::uint32_t record,previousActor,previousRecord;
            ~RecordScope(){
                owner.producer_actor=previousActor;owner.producer_record=previousRecord;
                owner.records.erase(record);(void)owner.memory.Free(record);
            }
        } scope{*this,record,previousActor,previousRecord};
        records.emplace(record,actor);
        producer_actor=actor;producer_record=record;
        switch(kind){
        case Attack:(void)CombatActionConsoleWindowActions::Attack(window,*this);break;
        case Defend:(void)CombatActionConsoleWindowActions::Defend(window,*this);break;
        case Flee:(void)CombatActionConsoleWindowActions::Flee(window,*this);break;
        case Magic:case Stunt:case Property:
            BuildActionPayload(actor);
            WriteWord(record+8,id);
            WriteWord(record+12,static_cast<std::uint32_t>(kind));
            (void)ProcessEvent(EventRouter(),0x8b62d0u,record,1u);
            break;
        }
    }
};
CombatCommandSelection::CombatCommandSelection(ObjectMemory& m,CombatActorRegistry& a,NativeScriptEventRouter& r,ICombatAttackSelection& s)
    :impl_(std::make_unique<Impl>(m,a,r,s)){}
CombatCommandSelection::~CombatCommandSelection()=default;
void CombatCommandSelection::DispatchAttack(std::uint32_t actor){impl_->Dispatch(actor,CombatActionKind::Attack);}
void CombatCommandSelection::DispatchDefend(std::uint32_t actor){impl_->Dispatch(actor,CombatActionKind::Defend);}
void CombatCommandSelection::DispatchFlee(std::uint32_t actor){impl_->Dispatch(actor,CombatActionKind::Flee);}
void CombatCommandSelection::DispatchMagic(std::uint32_t actor,std::uint32_t id){impl_->Dispatch(actor,CombatActionKind::Magic,id);}
void CombatCommandSelection::DispatchStunt(std::uint32_t actor,std::uint32_t id){impl_->Dispatch(actor,CombatActionKind::Stunt,id);}
void CombatCommandSelection::DispatchItem(std::uint32_t actor,std::uint32_t id){impl_->Dispatch(actor,CombatActionKind::Property,id);}
void CombatCommandSelection::BindResourceCommand(CombatActionKind kind,std::function<bool(std::uint32_t)> validate,
    std::function<std::uint32_t(std::uint32_t)> target,std::function<std::uint32_t(std::uint32_t)> type,
    std::function<bool(std::uint32_t,std::uint32_t)> can_use){
    auto& binding=impl_->resources.at(static_cast<unsigned>(kind));
    if(binding.validate || !validate || !target || !type)throw std::invalid_argument("Combat resource command binding");
    binding={std::move(validate),std::move(target),std::move(type),std::move(can_use),{}};
}
void CombatCommandSelection::BindResourcePreview(CombatActionKind kind,CombatSkillPreview fn){
    auto& binding=impl_->resources.at(static_cast<unsigned>(kind));
    if(!binding.validate || binding.preview || !fn)throw std::invalid_argument("Combat skill preview binding");
    binding.preview=std::move(fn);
}
std::optional<CombatSkillQuote> CombatCommandSelection::PreviewResource(
        CombatActionKind kind,std::uint32_t actor,std::uint32_t id)const{
    const auto& binding=impl_->GetResource(kind);
    if(!binding.preview || !binding.Contains(id))return {};
    return binding.preview(actor,id);
}
void CombatCommandSelection::UnbindResourceCommand(CombatActionKind kind){
    if(impl_->producer_record)throw std::logic_error("Combat command dispatch active");
    impl_->resources.at(static_cast<unsigned>(kind))={};
}
bool CombatCommandSelection::CanUseResource(CombatActionKind kind,std::uint32_t actor,std::uint32_t id) const{
    return impl_->GetResource(kind).CanUse(actor,id);
}
std::uint32_t CombatCommandSelection::ResourceTargetMode(CombatActionKind kind,std::uint32_t id)const{
    const auto& binding=impl_->GetResource(kind);
    if(!binding.Contains(id))throw std::invalid_argument("unknown Combat command");
    return binding.target(id);
}
std::uint32_t CombatCommandSelection::ResourceCommandType(CombatActionKind kind,std::uint32_t id)const{
    const auto& binding=impl_->GetResource(kind);
    if(!binding.Contains(id))throw std::invalid_argument("unknown Combat command");
    return binding.command_type(id);
}
void CombatCommandSelection::BindMagic(std::function<bool(std::uint32_t)> validate,
    std::function<std::uint32_t(std::uint32_t)> target,std::function<std::uint32_t(std::uint32_t)> type){
    BindResourceCommand(CombatActionKind::Magic,std::move(validate),std::move(target),std::move(type));
}
void CombatCommandSelection::UnbindMagic(){UnbindResourceCommand(CombatActionKind::Magic);}
std::uint32_t CombatCommandSelection::MagicTargetMode(std::uint32_t id)const{return ResourceTargetMode(CombatActionKind::Magic,id);}
std::uint32_t CombatCommandSelection::MagicCommandType(std::uint32_t id)const{return ResourceCommandType(CombatActionKind::Magic,id);}
bool CombatCommandSelection::OwnsCurrentPayload(std::uint32_t r) const noexcept {
    return impl_->router.CurrentTypedPayloadOwner()==impl_.get() && impl_->records.contains(r);
}
std::uint32_t CombatCommandSelection::ReadWord(std::uint32_t r,std::uint32_t offset) const {
    if(!OwnsCurrentPayload(r) || offset>=16 || offset%4)throw std::out_of_range("expired or foreign Combat command payload");
    return impl_->memory.ReadDword(r+offset);
}
}
