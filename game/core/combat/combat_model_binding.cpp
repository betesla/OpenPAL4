#include "combat_model_pool_internal.h"
#include "core/characters/actor_manager_action.h"
#include <algorithm>
#include <cctype>
namespace pal4::portable {
struct CombatModelBinding::Impl final : IActorManagerCombatResourceRuntime,IActorModelAttachmentRuntime {
    CombatActorRegistry& registry;std::uint32_t parent;CombatModelPool::Impl& pool;
    CombatModelBinding* owner{};
    std::unique_ptr<CombatModelPool::Impl::Child> child;bool busy{};
    CombatActorRegistry::Lease child_lease;
    Impl(CombatActorRegistry& r,std::uint32_t p,CombatModelPool::Impl& a):registry(r),parent(p),pool(a){(void)registry.Monster(parent);}
    CombatMonsterModel& Monster(){return registry.Monster(parent);}
    void Require(std::uint32_t id) const{if(id!=parent)throw std::invalid_argument("Combat model parent mismatch");}
    void RequireChild(std::uint32_t id) const{if(!child || child->token!=id)throw std::invalid_argument("Combat child mismatch");}
    std::uint32_t Model(std::uint32_t actor) override{Require(actor);return child?child->token:0;}
    void StoreModel(std::uint32_t actor,std::uint32_t value) override{Require(actor);if(value!=(child?child->token:0))throw std::logic_error("Combat child storage mismatch");}
    void DetachCurrent(std::uint32_t actor) override{ActorManagerCombatActorBinding::DetachChild(actor,*this);}
    std::uint32_t AcquireModel(std::string_view name) override{
        if(child)throw std::logic_error("Combat child still attached");
        auto lease=registry.Retain(parent);child=pool.Take(name);
        if(child)child_lease=std::move(lease);
        return child?child->token:0;
    }
    void InitializeFrame(std::uint32_t id) override{
        RequireChild(id);pool.Initialize(*child);
    }
    void DisableCamera(std::uint32_t id) override{
        RequireChild(id);(void)child->camera.Disable();
        pool.lifecycle.DisableCamera(child->actor,*child->playback);
    }
    std::uint32_t BindParent(std::uint32_t id,std::uint32_t actor) override{RequireChild(id);Require(actor);if(child->parent)throw std::logic_error("Combat child already bound");child->parent=actor;return id;}
    void ReturnModel(std::uint32_t id,std::uint32_t limit) override{
        RequireChild(id);if(limit!=12)throw std::logic_error("Combat pool limit mismatch");
        pool.Return(child);child_lease.Reset();
    }
    std::uint32_t ReadWord(std::uint32_t address) override{
        if(address==parent+1004u)return 1; // logical string handle, never a host pointer
        if(address==parent+808u)return child?child->token:0;
        throw std::out_of_range("Combat refresh field");
    }
    void InvokeActorSlot592(std::uint32_t actor,std::uint32_t text) override{
        Require(actor);if(text!=1)throw std::logic_error("Combat model name handle");
        const auto* value=Monster().BaseProperties().Find("MA_MODEL");
        if(!value || !std::holds_alternative<std::string>(*value))throw std::logic_error("Combat model name missing");
        // Preserve the shared operation's partial state on failure. In
        // particular a rejected scene detach still owns the old child; an
        // unconditional return here would cache a live scene member.
        (void)ActorManagerCombatActorBinding::AttachChild(actor,std::get<std::string>(*value),*this);
    }
    std::uint32_t InvokeActorSlot444(std::uint32_t actor,std::uint32_t argument) override{Require(actor);if(argument)throw std::logic_error("Combat slot argument");return 1;}
    std::uint32_t InvokeChildSlot4(std::uint32_t id,std::uint32_t descriptor) override{
        RequireChild(id);if(descriptor!=1)throw std::logic_error("Combat slot descriptor");
        const auto position=Monster().FormationPosition();
        const auto nan=std::bit_cast<float>(0xffffffffu);
        child->SetPosition(position.value_or(std::array<float,3>{nan,nan,nan}));return id;
    }
};
CombatModelBinding::CombatModelBinding(CombatActorRegistry& registry,std::uint32_t actor,CombatModelPool& pool)
    :impl_(std::make_unique<Impl>(registry,actor,*pool.impl_)){impl_->owner=this;}
CombatModelBinding::~CombatModelBinding(){try{Detach();}catch(...){std::terminate();}}
void CombatModelBinding::EnterScene(ICombatModelScene& scene){
    if(impl_->busy || !Attached())throw std::logic_error("Combat scene requires an attached idle model");
    struct Guard{bool& busy;~Guard(){busy=false;}} guard{impl_->busy};impl_->busy=true;
    impl_->child->EnterScene(scene);
}
void CombatModelBinding::DetachScene(){
    if(impl_->busy)throw std::logic_error("Combat scene detach reentered");
    struct Guard{bool& busy;~Guard(){busy=false;}} guard{impl_->busy};impl_->busy=true;
    if(impl_->child)impl_->child->DetachScene();
}
void CombatModelBinding::Refresh(){
    if(impl_->busy)throw std::logic_error("Combat model refresh reentered");
    struct Guard{bool& flag;~Guard(){flag=false;}} guard{impl_->busy};impl_->busy=true;
    (void)ActorManagerCombatActorEvents::RefreshResource(impl_->parent,*impl_);
}
void CombatModelBinding::Detach(){
    if(impl_->busy)throw std::logic_error("Combat model detach reentered");
    struct Guard{bool& flag;~Guard(){flag=false;}} guard{impl_->busy};impl_->busy=true;
    ActorManagerCombatActorBinding::DetachChild(impl_->parent,*impl_);
}
bool CombatModelBinding::Attached() const noexcept{return impl_->child && impl_->child->parent==impl_->parent;}
bool CombatModelBinding::OwnsChild() const noexcept{return bool(impl_->child);}
std::uint32_t CombatModelBinding::ParentIdentity() const noexcept{return impl_->parent;}
void CombatModelBinding::PlayAction(std::string_view action,std::uint8_t flag,const std::function<void()>& touch_skills){
    if(!touch_skills)throw std::invalid_argument("Combat Monster SkillSystem callback");
    if(!Attached())throw std::logic_error("Combat Monster model is not attached");
    auto& model=SceneModel();model.RequireMutation();
    class Runtime final:public IActorManagerActionRuntime {
        ICombatSceneModel& model;std::uint32_t actor;const std::function<void()>& touch;
        enum : std::uint32_t {child=0x10000000u};
    public:
        Runtime(ICombatSceneModel& m,std::uint32_t a,const std::function<void()>& t):model(m),actor(a),touch(t){}
        std::uint32_t ReadWord(std::uint32_t a)override{if(a!=actor+808u)throw std::invalid_argument("Combat Monster action actor");return child;}
        bool FindAnimation(std::uint32_t c,std::string_view name)override{
            if(c!=child)throw std::invalid_argument("Combat Monster action child");
            for(const auto& clip:model.View().actor.clips)if(clip.name.size()==name.size() && std::equal(clip.name.begin(),clip.name.end(),name.begin(),[](unsigned char a,unsigned char b){return std::tolower(a)==std::tolower(b);}))return true;
            return false;
        }
        void LoadMissingAnimation(std::uint32_t a)override{if(a!=actor)throw std::invalid_argument("Combat Monster action actor");}
        void SetAttachmentActive(std::uint32_t c,bool right,std::uint8_t active,std::uint32_t context)override{if(c!=child || context!=actor)throw std::invalid_argument("Combat Monster attachment owner");if(auto* resources=model.Resources())resources->SetHandActive(right,active!=0);}
        void SetAnimationFlag(std::uint32_t a,std::uint8_t value)override{if(a!=child+368u)throw std::invalid_argument("Combat Monster animation owner");model.View().playback.SetRestartFlagBits(value);}
        void SetAnimationName(std::uint32_t a,std::string_view name)override{if(a!=child+368u)throw std::invalid_argument("Combat Monster animation owner");(void)model.View().playback.SelectCaseInsensitive(name);}
        void TouchSkillSystem()override{touch();}
        void InvokeChildSlot4(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("Combat Monster action rotation is not bound");}
        std::uint32_t InvokeChildSlot8(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("Combat Monster action scale is not bound");}
        std::uint32_t GetAnimationFlag(std::uint32_t a)override{if(a!=child+368u)throw std::invalid_argument("Combat Monster animation owner");return model.View().playback.RestartFlag();}
        std::string_view GetAnimationName(std::uint32_t a)override{if(a!=child+368u)throw std::invalid_argument("Combat Monster animation owner");return model.View().playback.Action();}
    } runtime(model,impl_->parent,touch_skills);
    ActorManagerAction::Play(impl_->parent,action,flag,runtime);
}
void CombatModelBinding::SetPosition(std::array<float,3> position){
    if(!Attached() || impl_->busy)throw std::logic_error("Combat model position requires an attached idle child");
    (void)impl_->Monster();impl_->child->SetPosition(position);
}
CombatBoundModelView CombatModelBinding::View(){
    if(!Attached())throw std::logic_error("Combat model is not attached");
    (void)impl_->Monster();return impl_->child->View();
}
ICombatSceneModel& CombatModelBinding::SceneModel(){if(!Attached())throw std::logic_error("Combat model is not attached");return *impl_->child;}

}
