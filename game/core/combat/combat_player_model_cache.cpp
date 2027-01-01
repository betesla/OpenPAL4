#include "combat_model_pool_internal.h"
#include "core/combat/formation_pose.h"
#include "core/characters/actor_manager_action.h"
#include <cctype>
#include <string>
namespace pal4::portable {
struct CombatPlayerModelCache::Impl final : IActorManagerPlayerAnimationRuntime,IActorManagerPlayerStageRuntime,IActorManagerActionRuntime {
    using Child=CombatModelPool::Impl::Child;
    static constexpr std::uint32_t actor=0x1000u,name=0x2000u,manager=0x3000u;
    CombatActorRegistry& registry;std::uint32_t identity;CombatModelPool::Impl& pool;
    CombatActorRegistry::Lease lease;
    IPlayerCacheActivation& activation;
    std::vector<std::unique_ptr<Child>> models;
    std::map<std::uint32_t,std::vector<std::uint32_t>> arrays;
    std::uint32_t begin{},end{},capacity{},current{},next_array{0x10000000u};
    bool busy{},closed{},retiring{},ready{},dispatching{};
    const std::function<void()>* touch_skills{};
    pal4::NativeScriptEventRouter* router{};std::uint32_t slot{};
    formation_detail::Positions positions=kCombatPlayerFormation;
    Impl(CombatActorRegistry& r,std::uint32_t id,CombatModelPool::Impl& p,IPlayerCacheActivation& a)
        :registry(r),identity(id),pool(p),lease(),activation(a){(void)registry.Player(id);lease=registry.Retain(id);}
    CombatPlayerModel& Player(){return registry.Player(identity);}
    Child& Model(std::uint32_t token){
        for(auto& model:models)if(model && model->token==token)return *model;
        throw std::logic_error("Player cache model ownership mismatch");
    }
    std::uint32_t& ArrayWord(std::uint32_t address){
        auto it=arrays.upper_bound(address);
        if(it==arrays.begin())throw std::out_of_range("Player cache pointer array");
        --it;const auto offset=address-it->first;
        if(offset%4 || offset/4>=it->second.size())throw std::out_of_range("Player cache pointer array");
        return it->second[offset/4];
    }
    std::uint32_t ReadWord(std::uint32_t address) override {
        if(address==actor+1148u)return name;
        if(address==actor+1152u)return static_cast<std::uint32_t>(Player().RequestedModel().size());
        if(address==actor+808u)return current;
        if(address==actor+1296u)return begin;
        if(address==actor+1300u)return end;
        if(address==actor+1304u)return capacity;
        return ArrayWord(address);
    }
    void WriteWord(std::uint32_t address,std::uint32_t value) override {
        if(address==actor+808u){current=value;return;}
        if(address==actor+1296u){begin=value;return;}
        if(address==actor+1300u){end=value;return;}
        if(address==actor+1304u){capacity=value;return;}
        ArrayWord(address)=value;
    }
    std::string_view ReadCString(std::uint32_t address) override {
        if(address!=name)throw std::logic_error("Player cache name handle");
        return Player().RequestedModel();
    }
    std::string_view AnimationName(std::uint32_t token) override{return Model(token).name;}
    std::uint32_t SingletonManager() override{return manager;}
    std::uint32_t LoadAnimation(std::uint32_t owner,std::uint32_t text) override {
        if(owner!=manager+64u || text!=name)throw std::logic_error("Player cache load arguments");
        for(auto& model:models)if(model && model->name==ReadCString(text))return model->token;
        models.reserve(models.size()+1);
        auto model=pool.Take(ReadCString(text));if(!model)return 0;
        const auto token=model->token;models.push_back(std::move(model));return token;
    }
    std::uint32_t AllocatePointerArray(std::uint32_t bytes) override {
        if(!bytes || bytes%4 || next_array>0xffffffffu-bytes-16u)throw std::overflow_error("Player cache array size");
        const auto address=next_array;arrays.emplace(address,std::vector<std::uint32_t>(bytes/4));
        next_array+=bytes+16u;return address;
    }
    void FreePointerArray(std::uint32_t address) override {
        if(address && arrays.erase(address)!=1)throw std::logic_error("Player cache array ownership mismatch");
    }
    void GetFrame(std::uint32_t token) override {
        pool.Initialize(Model(token));
    }
    void RenderCamera(std::uint32_t token,std::uint32_t first,std::uint32_t second) override {
        if(first || second)throw std::logic_error("Player cache camera arguments");
        auto& model=Model(token);(void)model.camera.Disable();pool.lifecycle.DisableCamera(model.actor,*model.playback);
    }
    void CleanupAnimation(std::uint32_t token,std::uint32_t owner) override {
        if(owner!=actor)throw std::logic_error("Player cache parent handle");
        auto& model=Model(token);if(model.parent && model.parent!=identity)throw std::logic_error("Player model already associated");model.parent=identity;
    }
    std::uint32_t ProcessAnimationEvent(std::uint32_t owner,std::uint32_t token) override {
        if(owner!=actor)throw std::logic_error("Player equipment owner handle");
        auto& model=Model(token);activation.RefreshEquipment(Player(),model);return token;
    }
    void SetTransformFromActor(std::uint32_t,std::uint32_t,std::uint32_t) override {throw std::logic_error("Player model switching is unbound");}
    void SetTransformFromPosition(std::uint32_t,std::uint32_t,std::uint32_t) override {throw std::logic_error("Player model switching is unbound");}
    void SetLeftHandActive(std::uint32_t,bool) override {throw std::logic_error("Player model switching is unbound");}
    void SetRightHandActive(std::uint32_t,bool) override {throw std::logic_error("Player model switching is unbound");}
    void DispatchRejoinScene(std::uint32_t) override {throw std::logic_error("Player model switching is unbound");}
    bool FindAnimation(std::uint32_t token,std::string_view filename) override {
        if(filename.size()<4 || filename.substr(filename.size()-4)!=".anm")throw std::invalid_argument("Combat animation filename");
        const auto wanted=filename.substr(0,filename.size()-4);
        for(const auto& clip:Model(token).actor.clips){
            if(clip.name.size()!=wanted.size())continue;
            if(std::equal(clip.name.begin(),clip.name.end(),wanted.begin(),[](unsigned char a,unsigned char b){return std::tolower(a)==std::tolower(b);}))return true;
        }
        return false;
    }
    void LoadMissingAnimation(std::uint32_t owner) override {
        if(owner!=actor)throw std::invalid_argument("Combat Player action actor");
        if(Model(current).name!=Player().RequestedModel())throw std::logic_error("Combat Player requested-model scene switch is not bound");
        ActorManagerPlayerAnimationCache::SwitchToRequestedAnimation(actor,*this);
    }
    void SetAttachmentActive(std::uint32_t child,bool right,std::uint8_t active,std::uint32_t context) override {
        if(context!=actor || child!=current)throw std::invalid_argument("Combat Player attachment owner");
        if(auto* resources=Model(child).Resources())resources->SetHandActive(right,active!=0);
    }
    void SetAnimationFlag(std::uint32_t state,std::uint8_t flag) override {
        if(!current || state!=current+368u)throw std::invalid_argument("Combat Player animation owner");
        Model(current).playback->SetRestartFlagBits(flag);
    }
    void SetAnimationName(std::uint32_t state,std::string_view action) override {
        if(!current || state!=current+368u)throw std::invalid_argument("Combat Player animation owner");
        (void)Model(current).playback->SelectCaseInsensitive(action);
    }
    void TouchSkillSystem() override {if(!touch_skills || !*touch_skills)throw std::logic_error("Combat SkillSystem callback missing");(*touch_skills)();}
    void InvokeChildSlot4(std::uint32_t,std::uint32_t,std::uint32_t) override {throw std::logic_error("Combat Player action rotation slot unavailable");}
    std::uint32_t InvokeChildSlot8(std::uint32_t,std::uint32_t,std::uint32_t) override {throw std::logic_error("Combat Player action scale slot unavailable");}
    std::uint32_t GetAnimationFlag(std::uint32_t state) override {if(!current || state!=current+368u)throw std::invalid_argument("Combat Player animation owner");return Model(current).playback->RestartFlag();}
    std::string_view GetAnimationName(std::uint32_t state) override {if(!current || state!=current+368u)throw std::invalid_argument("Combat Player animation owner");return Model(current).playback->Action();}
    void PrepareStage(std::uint32_t owner) override {
        if(owner!=actor || current)throw std::logic_error("Player stage requires an inactive model");
        (void)ActorManagerPlayerAnimationCache::Activate(actor,*this);ready=current!=0;
    }
    std::uint32_t ResolveAnimationTransform(std::uint32_t owner,std::uint32_t mode,std::uint32_t) override {
        if(owner!=actor || mode)throw std::invalid_argument("Player stage formation arguments");
        return 1;
    }
    void SetAnimationTransform(std::uint32_t token,std::uint32_t descriptor) override {
        if(descriptor!=1)throw std::invalid_argument("Player formation descriptor");
        const auto nan=std::bit_cast<float>(0xffffffffu);
        Model(token).SetPosition(slot<positions.size()?positions[slot]:std::array<float,3>{nan,nan,nan});
    }
    std::uint32_t SendEvent(std::string_view event,std::uint32_t owner) override {
        if(owner!=actor || !router || dispatching)throw std::logic_error("Player stage router unavailable");
        struct Guard{bool& flag;~Guard(){flag=false;}} guard{dispatching};dispatching=true;
        const auto result=router->Dispatch(event,identity);
        if(!result)throw std::logic_error("Player stage event has no receiver");
        return result;
    }
    void ReturnAnimationToPool(std::uint32_t,std::uint32_t,std::uint32_t) override {
        throw std::logic_error("Player stage direct pool retirement is not bound");
    }
    struct Guard {bool& busy;explicit Guard(bool& b):busy(b){if(busy)throw std::logic_error("Player cache reentered");busy=true;}~Guard(){busy=false;}};
    // The render world admits exactly one body per actor. Keep the inactive
    // body's playback alive until the message task drops its subscriptions.
    void SwitchBody(Child& next) {
        auto& previous=Model(current);
        if(&previous==&next)return;
        auto* scene=previous.scene;
        if(next.scale!=previous.scale)next.SetScale(previous.scale);
        next.SetRotationDegrees(previous.rotation);
        next.SetPosition(previous.position);
        previous.DetachScene();
        current=next.token;
        if(!scene)return;
        struct Dispatch {bool& flag;~Dispatch(){flag=false;}} guard{dispatching};
        dispatching=true;
        try{next.EnterScene(*scene);}
        catch(...){
            next.DetachScene();
            current=previous.token;
            previous.EnterScene(*scene);
            throw;
        }
    }
    void PrepareStunt(std::string_view action) {
        if(FindAnimation(current,std::string(action)+".anm"))return;
        // Some player actions have their own skeleton and embedded props,
        // e.g. 101T01. Never apply that animation to the ordinary 101 rig.
        if(action.size()!=3 || action[0]!='T' || !std::isdigit(static_cast<unsigned char>(action[1])) ||
           !std::isdigit(static_cast<unsigned char>(action[2])))return;
        const auto body=Player().RequestedModel()+std::string(action);
        for(auto& model:models)if(model && model->name==body){SwitchBody(*model);return;}
        if(!pool.source->ReadObjectMember("gamedata\\PALActor\\"+body+"\\",body+".tab"))return;
        models.reserve(models.size()+1);
        auto model=pool.Take(body);
        if(!model)throw std::runtime_error("unavailable stunt model "+body);
        models.push_back(std::move(model));
        auto& next=*models.back();
        if(!FindAnimation(next.token,std::string(action)+".anm"))throw std::runtime_error("missing stunt clip in "+body);
        pool.Initialize(next);
        RenderCamera(next.token,0,0);
        CleanupAnimation(next.token,actor);
        ProcessAnimationEvent(actor,next.token);
        SwitchBody(next);
    }
    void Deactivate() {
        if(!current)return;
        auto& model=Model(current);
        if(model.parent){model.DetachScene();if(model.resources)model.resources->Deactivate();pool.lifecycle.Deactivate(model.actor,*model.playback,identity);model.parent=0;}
        current=0;ready=false;
    }
};
CombatPlayerModelCache::CombatPlayerModelCache(CombatActorRegistry& registry,std::uint32_t actor,CombatModelPool& pool,IPlayerCacheActivation& service)
    :impl_(std::make_unique<Impl>(registry,actor,*pool.impl_,service)){registry.Player(actor).ClaimModelCache();}
CombatPlayerModelCache::~CombatPlayerModelCache(){try{Close();}catch(...){std::terminate();}}
void CombatPlayerModelCache::PrepareStunt(std::string_view action){
    auto& p=*impl_;Impl::Guard guard(p.busy);
    if(p.closed || p.retiring || !p.current || !p.ready)throw std::logic_error("Stunt requires active player");
    p.PrepareStunt(action);
}
void CombatPlayerModelCache::PlayAction(std::string_view action,std::uint8_t flag,const std::function<void()>& touch){
    auto& p=*impl_;Impl::Guard guard(p.busy);
    if(p.closed || p.retiring || !touch)throw std::logic_error("Combat Player action requires a live cache and SkillSystem");
    p.touch_skills=&touch;struct Reset{Impl& p;~Reset(){p.touch_skills=nullptr;}} reset{p};
    ActorManagerAction::Play(Impl::actor,action,flag,p);
}
void CombatPlayerModelCache::RestoreRequestedModel(pal4::NativeScriptEventRouter& router,const std::function<void()>& touch){
    auto& p=*impl_;Impl::Guard guard(p.busy);
    if(p.closed || p.retiring || !p.current || !p.ready || !touch)throw std::logic_error("Combat Player model restore requires an active model and SkillSystem");
    touch();p.router=&router;struct Reset{Impl& p;~Reset(){p.router=nullptr;}} reset{p};
    for(auto& model:p.models)if(model && model->name==p.Player().RequestedModel()){
        p.SwitchBody(*model);return;
    }
    ActorManagerPlayerAnimationCache::SwitchToRequestedAnimation(Impl::actor,p);
}
void CombatPlayerModelCache::Activate(){
    auto& p=*impl_;Impl::Guard guard(p.busy);
    if(p.closed || p.retiring || p.current)throw std::logic_error("Player cache cannot activate");
    (void)p.Player();
    (void)ActorManagerPlayerAnimationCache::Activate(Impl::actor,p);p.ready=p.current!=0;
}
void CombatPlayerModelCache::DeactivateCurrent(){
    auto& p=*impl_;Impl::Guard guard(p.busy);if(p.closed)return;(void)p.Player();p.Deactivate();
}
void CombatPlayerModelCache::EnterStage(pal4::NativeScriptEventRouter& router,std::uint32_t slot){
    auto& p=*impl_;Impl::Guard guard(p.busy);
    if(p.closed || p.retiring || p.current || slot>0x7fffffffu)throw std::logic_error("Player stage entry unavailable");
    (void)p.Player();p.router=&router;p.slot=slot;p.positions=formation_detail::CapturePositions();
    struct Reset{Impl& p;~Reset(){p.router=nullptr;}} reset{p};
    (void)ActorManagerPlayerStageLifecycle::Enter(Impl::actor,0,p);
}
void CombatPlayerModelCache::LeaveStage(pal4::NativeScriptEventRouter& router){
    auto& p=*impl_;Impl::Guard guard(p.busy);
    // Original Leave emits re_leave_stage even for a reserve actor whose
    // cache array is empty; model traversal is conditional inside that routine.
    if(p.closed || p.retiring)throw std::logic_error("Player stage leave unavailable");
    (void)p.Player();p.router=&router;
    struct Reset{Impl& p;~Reset(){p.router=nullptr;}} reset{p};
    (void)ActorManagerPlayerStageLifecycle::Leave(Impl::actor,p);p.ready=false;
}
void CombatPlayerModelCache::Close(){
    auto& p=*impl_;Impl::Guard guard(p.busy);if(p.closed)return;(void)p.Player();
    for(const auto& model:p.models)if(model)model->RequireSceneMutation();
    p.retiring=true;
    for(auto& model:p.models)if(model){
        const auto token=model->token;p.pool.Return(model);if(p.current==token)p.current=0;
        for(auto& [address,words]:p.arrays)for(auto& word:words)if(word==token)word=0;
    }
    p.arrays.clear();p.begin=p.end=p.capacity=0;p.Player().ReleaseModelCache();p.lease.Reset();p.closed=true;
}
bool CombatPlayerModelCache::Active() const noexcept{return impl_->current!=0;}
bool CombatPlayerModelCache::OwnsLease() const noexcept{return !impl_->closed;}
std::size_t CombatPlayerModelCache::CachedCount() const noexcept{
    return static_cast<std::size_t>(std::count_if(impl_->models.begin(),impl_->models.end(),[](const auto& model){return bool(model);}));
}
CombatBoundModelView CombatPlayerModelCache::Current(std::source_location caller){
    auto& p=*impl_;if(p.busy || p.closed || p.retiring || !p.current || !p.ready)
        throw std::logic_error("Player current model unavailable: actor="+std::to_string(p.identity)+
            " busy="+std::to_string(p.busy)+" closed="+std::to_string(p.closed)+
            " retiring="+std::to_string(p.retiring)+" current="+std::to_string(p.current)+
            " ready="+std::to_string(p.ready)+" caller="+caller.file_name()+":"+std::to_string(caller.line()));
    (void)p.Player();auto& model=p.Model(p.current);
    if(model.parent!=p.identity)throw std::logic_error("Player current model is not associated");
    return {model.actor,*model.playback,p.identity,model.position,
            model.instance_transform,model.resources.get()};
}
ICombatSceneModel& CombatPlayerModelCache::CurrentSceneModel(){
    auto& p=*impl_;if((p.busy && !p.dispatching) || p.closed || p.retiring || !p.current)
        throw std::logic_error("Player current scene model unavailable");
    (void)p.Player();auto& model=p.Model(p.current);
    if(model.parent!=p.identity)throw std::logic_error("Player scene model is not associated");
    return model;
}
}
