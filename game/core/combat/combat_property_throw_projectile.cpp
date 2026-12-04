#include "core/combat/combat_property_throw_projectile.h"

#include "core/effects/effect_handle.h"
#include "core/scene/arena_source.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/combat/combat_actor_registry.h"
#include "core/combat/combat_actor_start_motion.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_player_model_cache.h"
#include "core/combat/combat_stunt_actions.h"
#include "core/objects/object_memory.h"
#include "core/compat/rw_math_compat.h"

#include <bit>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <string>

namespace pal4::portable {
struct CombatPropertyThrowProjectile::Impl final : pal4::IThrowPropertyTaskRuntime {
    static constexpr std::uint32_t actor_base=0x80000000u,actor_stride=0x1000u;
    CombatStuntActionDependencies& common;
    ObjectMemory& memory;
    ArenaSource& source;
    std::uint32_t task,record,component{};
    std::optional<Actor> clump;
    std::string directory,model,text;
    bool loading{};

    Impl(CombatStuntActionDependencies& owners,ObjectMemory& m,ArenaSource& resources,std::uint32_t embedded,std::uint32_t item)
        :common(owners),memory(m),source(resources),task(embedded),record(item) {
        if(!task || !record || memory.ReadDword(task)!=pal4::ThrowPropertyTask::kVtable ||
           memory.ReadDword(task+68u)!=record)
            throw std::invalid_argument("Throw Property projectile requires the original child and record");
    }
    ~Impl() override {
        try { (void)pal4::ThrowPropertyTask::Cleanup(task,*this); }
        catch(...) { if(component)(void)memory.Free(component); }
    }
    std::uint32_t Id(std::uint32_t address) const {
        if(address<=actor_base || (address-actor_base)%actor_stride)throw std::invalid_argument("Throw Property actor address");
        const auto id=(address-actor_base)/actor_stride;
        if(!common.actors.Contains(id))throw std::invalid_argument("Retired Throw Property actor");
        return id;
    }
    ICombatSceneModel& Model(std::uint32_t address) const {
        const auto actor=Id(address);
        if(common.actors.Kind(actor)==CombatActorKind::player)return common.actors.Player(actor).Cache().CurrentSceneModel();
        return common.actors.Monster(actor).ModelBinding().SceneModel();
    }
    void CheckComponent(std::uint32_t address) const {
        if(!component || address!=component)throw std::invalid_argument("Foreign Throw Property component");
    }
    std::uint32_t ReadWord(std::uint32_t address) override {return memory.ReadDword(address);}
    void WriteWord(std::uint32_t address,std::uint32_t value) override {memory.WriteDword(address,value);}
    float ReadFloat(std::uint32_t address) override {return std::bit_cast<float>(ReadWord(address));}
    void WriteFloat(std::uint32_t address,float value) override {WriteWord(address,std::bit_cast<std::uint32_t>(value));}
    void ConstructBase(std::uint32_t) override {throw std::logic_error("Throw GOM construction belongs to the parent");}
    void DestroyBase(std::uint32_t) override {throw std::logic_error("Throw GOM destruction belongs to the parent");}
    void FreeTask(std::uint32_t) override {throw std::logic_error("Throw GOM storage belongs to the parent");}
    pal4::PropertyTaskEffectHandle CreateActorEffect(std::uint32_t actor,std::string_view name,std::uint32_t hook) override {
        if(actor!=ReadWord(task+60u) || name!="EFF13" || hook!=pal4::ThrowPropertyTask::kEffectHook)
            throw std::invalid_argument("Throw Property launch effect identity");
        const auto id=Id(actor);
        const auto effect=common.attachments.CreateNamed(id,common.motion.ActorImage(id),name,"hook_ef_pos");
        return {effect.id,effect.owner};
    }
    void ResetEffect(pal4::PropertyTaskEffectHandle& effect) override {
        pal4::EffectSystemHandleWords words{effect.first,effect.second};
        pal4::EffectHandle::ResetThunk(words);
        effect={words.id,words.system};
    }
    void LoadScripts() override {
        if(loading)throw std::logic_error("Throw Property resource load reentered");
        loading=true;
    }
    void CleanupScripts() override {
        if(!loading)throw std::logic_error("Throw Property resource load was not begun");
        loading=false;
    }
    std::uint32_t CreateComponent() override {
        if(!loading || component)throw std::logic_error("Throw Property component already exists");
        component=memory.Allocate(388u);
        return component;
    }
    std::string_view PropertyName(std::uint32_t address,std::uint32_t offset) override {
        if(address!=record || (offset!=84u && offset!=100u))throw std::invalid_argument("Throw Property resource field");
        const auto data=ReadWord(record+offset),length=ReadWord(record+offset+4u);
        if((!data && length) || length>64u)throw std::invalid_argument("Invalid Throw Property resource name");
        text.clear();
        for(std::uint32_t i=0;i<length;++i)text.push_back(static_cast<char>(memory.ReadByte(data+i)));
        return text;
    }
    void LoadComponentClump(std::uint32_t address,std::string_view prefix,std::string_view name) override {
        CheckComponent(address);
        if(!loading || prefix!="palobject" || name.empty() ||
           name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")!=name.npos)
            throw std::invalid_argument("Invalid Throw Property clump resource");
        model=name;
        directory="gamedata\\palobject\\"+model+"\\";
        clump=source.ReadOriginalActorResource(directory,model,{},true);
    }
    void SetComponentTexture(std::uint32_t address,std::string_view texture) override {
        CheckComponent(address);
        if(!clump)throw std::logic_error("Throw Property texture requires its loaded clump");
        if(!texture.empty())clump=source.ReadOriginalActorResource(directory,model,texture,true);
    }
    pal4::ThrowPropertyPosition ActorPosition(std::uint32_t actor) override {return Model(actor).View().position;}
    float ActorBoundingHeight(std::uint32_t actor) override {
        auto& model=Model(actor);
        const auto bounds=ActorBindBox(model.View().actor);
        if(!bounds)throw std::logic_error("Throw Property source has no original bounds");
        return (bounds->maximum[1]-bounds->minimum[1])*std::abs(model.Scale()[1]);
    }
    void SetComponentPosition(std::uint32_t address,const pal4::ThrowPropertyPosition& position) override {
        CheckComponent(address);
        for(unsigned i=0;i<position.size();++i)WriteFloat(address+172u+4u*i,position[i]);
    }
    float VectorLength(const pal4::ThrowPropertyPosition& position) override {
        return std::sqrt(position[0]*position[0]+position[1]*position[1]+position[2]*position[2]);
    }
    pal4::ThrowPropertyPosition Normalize(const pal4::ThrowPropertyPosition& position) override {
        pal4::ThrowPropertyPosition result{};
        (void)rw_math::Normalize(result,position);
        return result;
    }
    void DeleteComponent(std::uint32_t address) override {
        CheckComponent(address);
        clump.reset();
        (void)memory.Free(address);
        component=0u;
        loading=false;
    }
};

CombatPropertyThrowProjectile::CombatPropertyThrowProjectile(CombatStuntActionDependencies& deps,ObjectMemory& memory,
    ArenaSource& assets,std::uint32_t embedded,std::uint32_t record)
    :impl_(std::make_unique<Impl>(deps,memory,assets,embedded,record)) {}
CombatPropertyThrowProjectile::~CombatPropertyThrowProjectile()=default;
pal4::IThrowPropertyTaskRuntime& CombatPropertyThrowProjectile::Runtime() noexcept {return *impl_;}
}
