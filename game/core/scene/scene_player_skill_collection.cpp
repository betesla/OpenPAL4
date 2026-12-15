#include "core/scene/scene_player_skill_collection.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/objects/object_memory.h"
#include "core/scene/scene_player_skill_execution.h"
#include "core/scripting/script_skill_collection.h"
#include <array>
#include <bit>
#include <limits>
#include <map>
#include <stdexcept>

namespace pal4::portable {
struct ScenePlayerSkillCollection::Impl final:IScriptSkillCollectionRuntime {
    CombatSkillSystemOwner& system;ScenePlayerSkillExecution& execution;
    std::vector<PlayerSkillContext>& timed;std::vector<PlayerSkillContext>& permanent;
    std::function<void()> refresh,health;
    ObjectMemory memory{ObjectMemoryLimits{0xa0000000u,0xf0000000u,64u*1024u*1024u,100000u}};
    std::map<std::uint32_t,std::uint32_t> blocks;
    std::uint32_t actor{},image{};
    bool initializing{true};

    Impl(CombatSkillSystemOwner& s,ScenePlayerSkillExecution& e,
         std::vector<PlayerSkillContext>& t,std::vector<PlayerSkillContext>& p,
         std::function<void()> r,std::function<void()> h)
        :system(s),execution(e),timed(t),permanent(p),refresh(std::move(r)),health(std::move(h)),actor(e.Token()) {
        if(!refresh || !health)throw std::invalid_argument("Scene skill callbacks missing");
        image=Allocate(716u);
        Load(timed,680u,12u);Load(permanent,696u,8u);initializing=false;
    }
    bool Owned(std::uint32_t address)const {
        const auto it=blocks.upper_bound(address);
        if(it==blocks.begin())return false;
        const auto& [base,size]=*std::prev(it);
        return address>=base && std::uint64_t(address)+4u<=std::uint64_t(base)+size;
    }
    std::uint32_t Address(std::uint32_t address)const {
        if(address>=actor && std::uint64_t(address)<std::uint64_t(actor)+716u)
            return image+(address-actor);
        return address;
    }
    void Load(const std::vector<PlayerSkillContext>& list,std::uint32_t offset,std::uint32_t width) {
        if(list.size()>std::numeric_limits<std::uint32_t>::max()/width)throw std::length_error("Scene skill list too large");
        const auto size=static_cast<std::uint32_t>(list.size())*width;
        const auto begin=size?Allocate(size):0u;
        for(std::size_t i=0;i<list.size();++i) {
            const auto& item=list[i];
            const auto skill=item.skill_id?system.FindSkill(item.skill_id):0u;
            if(item.skill_id && !skill)throw std::out_of_range("Scene Player skill record missing");
            if(item.context>std::numeric_limits<std::uint32_t>::max())throw std::out_of_range("Scene skill context token too wide");
            const auto entry=begin+static_cast<std::uint32_t>(i)*width;
            memory.WriteDword(entry,skill);memory.WriteDword(entry+4u,static_cast<std::uint32_t>(item.context));
            if(width==12u)memory.WriteDword(entry+8u,item.elapsed);
        }
        memory.WriteDword(image+offset,begin);memory.WriteDword(image+offset+4u,begin+size);
        memory.WriteDword(image+offset+8u,begin+size);
    }
    void Sync(std::uint32_t offset,std::uint32_t width,std::vector<PlayerSkillContext>& list) {
        const auto begin=memory.ReadDword(image+offset),end=memory.ReadDword(image+offset+4u);
        if(end<begin || (end-begin)%width || (begin!=end && (!Owned(begin) || !Owned(end-4u))))
            throw std::logic_error("invalid Scene skill collection image");
        std::vector<PlayerSkillContext> result;result.reserve((end-begin)/width);
        for(auto entry=begin;entry!=end;entry+=width) {
            const auto skill=memory.ReadDword(entry);
            result.push_back({skill?std::bit_cast<std::int32_t>(system.ReadSkillWord(skill)):0,
                memory.ReadDword(entry+4u),width==12u?memory.ReadDword(entry+8u):0u});
        }
        list.swap(result);
    }
    void SyncBoth() {Sync(680u,12u,timed);Sync(696u,8u,permanent);}
    bool InLiveList(std::uint32_t address,std::uint32_t offset) {
        const auto begin=memory.ReadDword(image+offset),end=memory.ReadDword(image+offset+4u);
        return begin && address>=begin && address<end;
    }
    std::uint32_t ReadWord(std::uint32_t address)override {
        const auto mapped=Address(address);
        return Owned(mapped)?memory.ReadDword(mapped):system.ReadSkillWord(address);
    }
    void WriteWord(std::uint32_t address,std::uint32_t value)override {
        const auto mapped=Address(address);const bool live=InLiveList(mapped,680u)||InLiveList(mapped,696u);
        memory.WriteDword(mapped,value);
        if(!initializing && (address==actor+684u || address==actor+700u || live))SyncBoth();
    }
    void WriteByte(std::uint32_t,std::uint8_t)override {throw std::logic_error("unexpected Scene skill marker write");}
    std::uint32_t Allocate(std::uint32_t size)override {const auto a=memory.Allocate(size);blocks.emplace(a,size);return a;}
    void Free(std::uint32_t address)override {if(!address)return;(void)memory.Free(address);blocks.erase(address);}
    void InitializeOuterBase(std::uint32_t)override {throw std::logic_error("Scene skill owner already initialized");}
    void InitializeInnerBase(std::uint32_t)override {throw std::logic_error("Scene skill owner already initialized");}
    std::uint32_t GameDatabase()override {throw std::logic_error("Scene skills use actual SkillSystem catalog");}
    std::uint32_t FindSkillRecord(std::int32_t id)override {return system.FindSkill(id);}
    std::uint32_t ResolveSkillRecord(std::uint32_t record)override {if(record)(void)system.ReadSkillWord(record);return record;}
    void UpdateHealthStatus(std::uint32_t object)override {if(object!=actor)throw std::invalid_argument("foreign Scene health owner");health();}
    std::uint32_t SkillSystemInstance()override {return system.SkillSystemAddress();}
    void ProcessSkillChain(std::uint32_t instance,std::uint32_t skill,std::uint32_t source,
                           std::uint32_t context,std::uint32_t target)override {
        if(instance!=system.SkillSystemAddress() || source!=actor || context!=actor || target!=actor)
            throw std::logic_error("foreign Scene skill chain");
        execution.Process(skill);
    }
    std::uint32_t InvokeVirtual(std::uint32_t receiver,std::uint32_t slot,std::span<const std::uint32_t> args)override {
        if(receiver!=actor)throw std::invalid_argument("foreign Scene skill receiver");
        if(slot==276u && args.empty()){refresh();return 0u;}
        if((slot==280u || slot==284u) && args.size()==4u)return 0u;
        if((slot==308u || slot==312u) && args.size()==3u)return 0u;
        if((slot==296u || slot==304u) && args.size()==1u)return 0u;
        if(slot==300u && args.size()==2u)return 0u;
        throw std::logic_error("unsupported Scene Player skill callback");
    }
};
ScenePlayerSkillCollection::ScenePlayerSkillCollection(CombatSkillSystemOwner& s,ScenePlayerSkillExecution& e,
    std::vector<PlayerSkillContext>& timed,std::vector<PlayerSkillContext>& permanent,
    std::function<void()> refresh,std::function<void()> health)
    :impl_(std::make_unique<Impl>(s,e,timed,permanent,std::move(refresh),std::move(health))){}
ScenePlayerSkillCollection::ScenePlayerSkillCollection(CombatSkillSystemOwner& s,ScenePlayerSkillExecution& e,
    ScenePlayerSkillPropertyHost& host,std::function<void()> refresh,std::function<void()> health)
    :ScenePlayerSkillCollection(s,e,host.Timed(),host.Permanent(),std::move(refresh),std::move(health)) {
    if(e.Token()!=host.ScriptToken())throw std::invalid_argument("Scene Player skill host mismatch");
}
ScenePlayerSkillCollection::~ScenePlayerSkillCollection()=default;
bool ScenePlayerSkillCollection::Apply(std::int32_t id) {
    return ScriptSkillCollection::HandleFade(impl_->actor,id,impl_->actor,*impl_)!=0u;
}
bool ScenePlayerSkillCollection::Trigger(std::int32_t id) {
    return ScriptSkillCollection::TriggerSkillForTarget(impl_->actor,id,impl_->actor,*impl_);
}
std::uint8_t ScenePlayerSkillCollection::CleanupTimedGroup(std::uint32_t group) {
    return ScriptSkillCollection::ConditionalListCleanup(impl_->actor,group,false,*impl_);
}
void ScenePlayerSkillCollection::Refresh() {
    (void)impl_->InvokeVirtual(impl_->actor,276u,{});
}
void ScenePlayerSkillCollection::Process(std::uint32_t trigger) {
    (void)ScriptSkillCollection::ProcessSkillsBatch(impl_->actor,trigger,impl_->actor,*impl_);
}
void ScenePlayerSkillCollection::Cleanup() {
    (void)ScriptSkillCollection::CleanupObjectLists(impl_->actor,*impl_);
}
}
