#include "core/scene/arena_skill_state.h"
#include "core/scene/arena_skill_manager.h"
#include "core/scripting/script_arena_skill_state.h"
#include "core/base/collection_pointer_array.h"
#include <algorithm>
#include <array>
#include <bit>
#include <limits>
#include <cmath>
#include <string_view>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
struct ArenaSkillState::Impl final:pal4::IArenaSkillRuntime,
    pal4::IScriptArenaSkillStateRuntime {
    std::map<std::uint32_t,std::vector<std::uint8_t>> blocks;
    std::uint32_t next_address{0x10000},manager{};
    bool busy{};std::uint32_t visiting_record{};ArenaSignpostBackend* backend{};
    std::map<std::uint32_t,std::uint32_t> actors;
    std::uint32_t player_image{},temporary_effect{};

    Impl():manager(pal4::ArenaSkillManager::Create(*this)) {
        if(!manager)throw std::bad_alloc();
    }

    std::pair<std::vector<std::uint8_t>&,std::size_t> Block(std::uint32_t address,std::size_t size) {
        auto it=blocks.upper_bound(address);
        if(it==blocks.begin())throw std::out_of_range("arena skill memory address");
        --it;
        const auto offset=static_cast<std::size_t>(address-it->first);
        if(offset>it->second.size() || size>it->second.size()-offset)
            throw std::out_of_range("arena skill memory range");
        return {it->second,offset};
    }
    void PreflightCleanup() {
        for(auto cursor=ReadWord(manager+4u);cursor!=ReadWord(manager+8u);cursor+=4u){
            const auto record=ReadWord(cursor);
            if(!record || ReadWord(record+4u)>3u)throw std::logic_error("unsupported arena skill first-array record");
        }
        if(!backend && (ReadWord(manager+20u)!=ReadWord(manager+24u) || ReadWord(manager+36u)!=ReadWord(manager+40u)))
            throw std::logic_error("arena signpost backend is not bound");
    }
    ArenaSignpostBackend& Backend(){if(!backend)throw std::logic_error("arena signpost backend is not bound");return *backend;}
    std::uint32_t Actor(std::uint32_t token){const auto it=actors.find(token);if(it==actors.end())throw std::invalid_argument("foreign arena signpost actor");return it->second;}
    std::array<float,3> Vector(std::uint32_t address){return {std::bit_cast<float>(ReadWord(address)),std::bit_cast<float>(ReadWord(address+4u)),std::bit_cast<float>(ReadWord(address+8u))};}
    ArenaSignpostEffect Effect(std::uint32_t address){return {ReadWord(address),ReadWord(address+4u)};}
    std::uint32_t ArenaSkillManager() override{return manager;}
    std::uint32_t CleanupPlayerData(std::uint32_t selected) override {
        if(selected!=manager)throw std::invalid_argument("arena skill manager owner mismatch");
        if(busy)throw std::logic_error("arena skill state reentered");
        PreflightCleanup();
        struct Guard{bool& value;explicit Guard(bool& v):value(v){value=true;}~Guard(){value=false;}} guard(busy);
        return pal4::ArenaSkillManager::CleanupPlayerData(manager,*this);
    }
    std::uint32_t UpdatePlayerData(std::uint32_t selected) override {
        if(selected!=manager)throw std::invalid_argument("arena skill manager owner mismatch");
        if(busy)throw std::logic_error("arena skill state reentered");
        struct Guard{bool& value;explicit Guard(bool& v):value(v){value=true;}~Guard(){value=false;}} guard(busy);
        return pal4::ArenaSkillManager::UpdatePlayerData(manager,*this);
    }
    std::uint32_t ReadWord(std::uint32_t address) override {
        const auto [block,offset]=Block(address,4);
        return std::uint32_t(block[offset]) | (std::uint32_t(block[offset+1])<<8) |
            (std::uint32_t(block[offset+2])<<16) | (std::uint32_t(block[offset+3])<<24);
    }
    void WriteWord(std::uint32_t address,std::uint32_t value) override {
        auto [block,offset]=Block(address,4);
        for(unsigned i=0;i<4;++i)block[offset+i]=static_cast<std::uint8_t>(value>>(i*8));
    }
    void WriteByte(std::uint32_t address,std::uint8_t value) override {
        auto [block,offset]=Block(address,1);block[offset]=value;
    }
    std::uint32_t Allocate(std::uint32_t size) override {
        if(!size)throw std::invalid_argument("zero-sized arena skill allocation");
        const auto aligned=(std::uint64_t(size)+15u)&~std::uint64_t(15u);
        if(aligned>std::numeric_limits<std::uint32_t>::max()-next_address)
            throw std::overflow_error("arena skill address space exhausted");
        const auto address=next_address;next_address+=static_cast<std::uint32_t>(aligned);
        blocks.emplace(address,std::vector<std::uint8_t>(size));return address;
    }
    std::uint32_t Free(std::uint32_t address) override {
        if(!address)return 0;
        if(!blocks.erase(address))throw std::logic_error("arena skill allocation is not owned");
        return 0;
    }
    std::uint32_t CreateArenaActor() override {
        const auto actual=Backend().CreateActor();if(!actual)return 0u;
        std::uint32_t token{};
        try{token=Allocate(0x1ecu);actors.emplace(token,actual);WriteWord(token+20u,token);return token;}
        catch(...){if(token)(void)Free(token);Backend().DestroyActor(actual);throw;}
    }
    std::uint32_t Call(pal4::ArenaActorCall op,std::initializer_list<std::uint32_t> args) override {
        const std::vector<std::uint32_t> a(args);
        if(op==pal4::ArenaActorCall::CleanupObjectData && a.size()==1u){(void)Actor(a[0]-368u);return 0;}
        if(op==pal4::ArenaActorCall::UpdateAndRenderClump && a.size()==2u){Backend().AdvanceActor(Actor(a[0]),std::bit_cast<float>(a[1]));return 0;}
        // AdvanceActor owns the paired transform and embedded animation tick.
        if(op==pal4::ArenaActorCall::UpdateInterpolator && a.size()==2u){(void)Actor(a[0]-368u);return 0;}
        if(op==pal4::ArenaActorCall::GetGameInstance && a.empty())return 0x1000u;
        if(op==pal4::ArenaActorCall::CleanupClump && a.size()==2u){Backend().Detach(Actor(a[0]));return 0;}
        throw std::logic_error("arena skill actor operation is not bound");
    }
    std::uint32_t RegisterSingleton(std::string_view,std::uint32_t,std::uint32_t,std::uint32_t) override {
        throw std::logic_error("arena skill singleton registration belongs to the application");
    }
    std::uint32_t SkillCall(pal4::ArenaSkillCall op,std::initializer_list<std::uint32_t> args) override {
        using C=pal4::ArenaSkillCall;const std::vector<std::uint32_t> a(args);
        const auto count=[&](std::size_t n){if(a.size()!=n)throw std::invalid_argument("arena signpost argument count");};
        switch(op){
        case C::GetPlayerManager:count(0);(void)Backend();return 1u;
        case C::GetGameObjectManager:count(0);(void)Backend();return 2u;
        case C::ProcessMinimapOne:case C::ProcessMinimapThree:
            count(2);if(a[0]!=2u || a[1]>1u)throw std::invalid_argument("arena discovery arguments");
            if(op==C::ProcessMinimapOne)Backend().UpdateTreasureDiscovery(a[1]!=0u);
            else Backend().UpdateOreDiscovery(a[1]!=0u);
            return 2u;
        case C::GetPlayerByIndex:{count(2);if(a[0]!=1u || a[1]>=4u)throw std::invalid_argument("arena signpost player index");const auto p=Backend().Player(a[1]);if(!p)return 0u;if(!player_image)player_image=Allocate(184u);WriteWord(player_image+164u,std::bit_cast<std::uint32_t>(p->yaw));for(unsigned i=0;i<3;++i)WriteWord(player_image+172u+4u*i,std::bit_cast<std::uint32_t>(p->position[i]));return player_image;}
        case C::InitializeRecordName:case C::ResetEffectHandle:count(1);WriteWord(a[0],0xffffffffu);WriteWord(a[0]+4u,0u);return a[0];
        case C::NeedsContentUpdate:count(1);return Effect(a[0]).owner && Backend().EffectActive(Effect(a[0]))?1u:0u;
        case C::UpdateContent:count(1);if(Effect(a[0]).owner)Backend().StopEffect(Effect(a[0]));WriteWord(a[0],0xffffffffu);WriteWord(a[0]+4u,0u);return a[0];
        case C::CreateEnthrallEffect:case C::CreateSignpostEffect:case C::CreateSignpostResumeEffect:{
            count(3);if(a[1]!=0xffffffffu || a[2])throw std::invalid_argument("arena skill effect arguments");
            const auto name=op==C::CreateEnthrallEffect?"Enthrall":op==C::CreateSignpostEffect?"M_001":"Signpost";
            if(!temporary_effect)temporary_effect=Allocate(8u);
            const auto h=Backend().CreateEffect(name,Vector(a[0]));
            WriteWord(temporary_effect,h.id);WriteWord(temporary_effect+4u,h.owner);return temporary_effect;
        }
        case C::LoadSignpostResource:count(2);Backend().LoadActor(Actor(a[0]),a[1]);return a[0];
        case C::LoadSnareResource:count(2);Backend().LoadSnare(Actor(a[0]),a[1]);return a[0];
        case C::SetAnimationFlag:count(2);Backend().SetAnimationRestart(Actor(a[0]-368u),a[1]);return a[0];
        case C::InsertActiveRecord:{
            count(4);if(a[0]!=manager || a[1]!=ReadWord(manager+8u) || a[2]!=1u || !a[3])throw std::invalid_argument("arena skill record insertion");
            struct ArrayRuntime final:pal4::ICollectionPointerArrayRuntime {
                Impl& p;explicit ArrayRuntime(Impl& value):p(value){}
                std::uint32_t ReadWord(std::uint32_t v)override{return p.ReadWord(v);}
                void WriteWord(std::uint32_t a,std::uint32_t v)override{p.WriteWord(a,v);}
                std::uint32_t AllocateMemory(std::uint32_t n)override{return p.Allocate(n);}
                void FreeMemory(std::uint32_t a)override{(void)p.Free(a);}
            } runtime(*this);
            pal4::DwordCollectionSpanState span{0u,ReadWord(manager+4u),ReadWord(manager+8u),ReadWord(manager+12u)};
            const auto result=pal4::CollectionPointerArray::PushBack(span,a[3],runtime);
            WriteWord(manager+4u,span.begin);WriteWord(manager+8u,span.end);WriteWord(manager+12u,span.capacity);return result;
        }
        case C::SetActorPosition:count(3);if(a[2])throw std::invalid_argument("arena signpost position mode");Backend().SetPosition(Actor(a[0]),Vector(a[1]));return a[0];
        case C::SetActorRotation:count(5);if(a[1]||a[3]||a[4])throw std::invalid_argument("arena signpost rotation mode");Backend().SetRotation(Actor(a[0]),std::bit_cast<float>(a[2]));return a[0];
        case C::GetGameArenaManager:count(0);(void)Backend();return 1u;
        case C::AddClump:case C::RemoveClump:count(2);if(a[0]!=1u)throw std::invalid_argument("arena signpost scene");if(op==C::AddClump)Backend().Attach(Actor(a[1]));else Backend().Detach(Actor(a[1]));return 1u;
        case C::SetMaterialFlags:count(2);Backend().SetColor(Actor(a[0]),a[1]);return a[0];
        case C::InterpolateAlpha:{count(4);if(a[3])throw std::invalid_argument("arena signpost fade mode");const auto x=std::bit_cast<float>(a[0]),y=std::bit_cast<float>(a[1]),t=std::bit_cast<float>(a[2]);const float inverse=1.f-t,left=inverse*x,right=y*t;return std::bit_cast<std::uint32_t>(left+right);}
        case C::DestroyActor:count(2);if(a[1]!=1u)throw std::invalid_argument("arena signpost destroy flags");{const auto actual=Actor(a[0]);Backend().DestroyActor(actual);actors.erase(a[0]);(void)Free(a[0]);return 0u;}
        default:throw std::logic_error("arena skill scene operation is not bound");
        }
    }
    void PlayActionSound(std::string_view file) override {
        Backend().PlaySkillSound(file);
    }
    void Close() {
        if(!manager)return;
        if(busy)throw std::logic_error("cannot close an executing arena skill state");
        PreflightCleanup();
        struct Guard{bool& value;explicit Guard(bool& v):value(v){value=true;}~Guard(){value=false;}} guard(busy);
        (void)pal4::ArenaSkillManager::ClearActiveObjects(manager,*this);
        (void)pal4::ArenaSkillManager::Destroy(manager,*this);
        manager=0;if(player_image){(void)Free(player_image);player_image=0;}if(temporary_effect){(void)Free(temporary_effect);temporary_effect=0;}
    }
};

ArenaSkillState::ArenaSkillState():impl_(std::make_unique<Impl>()){}
ArenaSkillState::~ArenaSkillState()=default;
void ArenaSkillState::BindSignpostBackend(ArenaSignpostBackend& backend){if(!impl_ || !impl_->manager || impl_->busy || impl_->backend)throw std::logic_error("arena signpost backend cannot bind");impl_->backend=&backend;}
std::uint32_t ArenaSkillState::PlaceSignpost(unsigned index){auto& p=*impl_;if(!p.manager || p.busy || index>=4u)throw std::logic_error("arena signpost placement unavailable");(void)p.Backend();p.busy=true;struct Guard{bool& b;~Guard(){b=false;}} guard{p.busy};return pal4::ArenaSkillManager::ShowSignpost(p.manager,index,p);}
std::uint32_t ArenaSkillState::UsePlayerSkill(unsigned index){
    auto& p=*impl_;if(!p.manager || p.busy)throw std::logic_error("arena skill action unavailable");
    if(index>3u)throw std::invalid_argument("arena skill action is not bound for this player");
    (void)p.Backend();
    std::set<std::uint32_t> existing_actors,existing_blocks;
    for(const auto& item:p.actors)existing_actors.insert(item.first);
    for(const auto& item:p.blocks)existing_blocks.insert(item.first);
    const auto first=p.ReadWord(p.manager+4u),end=p.ReadWord(p.manager+8u);
    const auto old_count=first?(end-first)/4u:0u;
    p.busy=true;struct Guard{bool& b;~Guard(){b=false;}} guard{p.busy};
    try{return pal4::ArenaSkillManager::HandlePlayerAction(p.manager,index,p);}
    catch(...){
        const auto begin=p.ReadWord(p.manager+4u),last=p.ReadWord(p.manager+8u);
        const auto count=begin?(last-begin)/4u:0u;
        // Once inserted the manager owns the record; before insertion retire
        // the partial actor and record so later scene cleanup remains valid.
        if(count==old_count){
            for(auto it=p.actors.begin();it!=p.actors.end();){
                if(existing_actors.contains(it->first)){++it;continue;}
                const auto token=it->first,actor=it->second;
                p.Backend().Detach(actor);p.Backend().DestroyActor(actor);
                it=p.actors.erase(it);(void)p.Free(token);
            }
            for(auto it=p.blocks.begin();it!=p.blocks.end();){
                if(!existing_blocks.contains(it->first) && it->second.size()==44u){
                    const auto effect=p.Effect(it->first+36u);
                    if(effect.owner && p.Backend().EffectActive(effect))p.Backend().StopEffect(effect);
                    it=p.blocks.erase(it);
                }else ++it;
            }
        }
        throw;
    }
}
void ArenaSkillState::UpdateSceneSkills(float elapsed){auto& p=*impl_;if(!p.manager || p.busy || !std::isfinite(elapsed) || elapsed<0.f)throw std::logic_error("arena skill update unavailable");p.busy=true;struct Guard{bool& b;~Guard(){b=false;}} guard{p.busy};(void)pal4::ArenaSkillManager::UpdateTimedObjects(p.manager,elapsed,p);}
void ArenaSkillState::UpdateSignpostFade(float elapsed){auto& p=*impl_;if(!p.manager || p.busy || !std::isfinite(elapsed) || elapsed<0.f)throw std::logic_error("arena signpost update unavailable");p.busy=true;struct Guard{bool& b;~Guard(){b=false;}} guard{p.busy};(void)pal4::ArenaSkillManager::UpdateFadeState(p.manager,elapsed,p);}
void ArenaSkillState::ResetForScene(){auto& p=*impl_;if(!p.manager || p.busy)throw std::logic_error("arena skill scene reset unavailable");p.PreflightCleanup();p.busy=true;struct Guard{bool& b;~Guard(){b=false;}} guard{p.busy};(void)pal4::ArenaSkillManager::ClearActiveObjects(p.manager,p);}
std::uint32_t ArenaSkillState::HideSkillObject(){
    if(!impl_ || !impl_->manager)throw std::logic_error("arena skill owner is unavailable");
    if(impl_->busy)throw std::logic_error("arena skill state reentered");
    return pal4::ScriptArenaSkillState::HideSkillObject(*impl_);
}
std::uint32_t ArenaSkillState::ShowSignpost(){
    if(!impl_ || !impl_->manager)throw std::logic_error("arena skill owner is unavailable");
    return pal4::ScriptArenaSkillState::ShowSignpost(*impl_);
}
std::uint32_t ArenaSkillState::VisitObjects(const Visitor& visitor){
    if(!impl_ || !impl_->manager)throw std::logic_error("arena skill owner is unavailable");
    if(!visitor)throw std::invalid_argument("arena skill visitor is missing");
    auto& owner=*impl_;
    if(owner.busy)throw std::logic_error("arena skill state reentered");
    owner.busy=true;
    struct Guard{bool& value;~Guard(){value=false;}} guard{owner.busy};
    return pal4::ArenaSkillManager::ForEachObject(owner.manager,
        [&](std::uint32_t record,std::uint32_t){
            pal4::MonsterDistanceTriggerState trigger{owner.ReadWord(record),owner.ReadWord(record+4u),{}};
            for(unsigned axis=0;axis<3;++axis)
                trigger.position[axis]=std::bit_cast<float>(owner.ReadWord(record+8u+axis*4u));
            owner.visiting_record=record;
            struct RecordGuard{std::uint32_t& value;~RecordGuard(){value=0;}} record_guard{owner.visiting_record};
            const auto result=visitor(trigger,record);
            // Only the active field is mutable in the original distance callback.
            owner.WriteWord(record,trigger.active);
            return result;
        },0,owner);
}
std::optional<std::uint32_t> ArenaSkillState::ActorForRecord(std::uint32_t record)const{
    if(!impl_ || !impl_->manager || !record || impl_->visiting_record!=record)
        throw std::invalid_argument("arena skill record is not being visited");
    const auto actor=impl_->ReadWord(record+32u);if(!actor)return {};
    return impl_->Actor(actor);
}
void ArenaSkillState::Close(){if(impl_)impl_->Close();}
} // namespace pal4::portable
