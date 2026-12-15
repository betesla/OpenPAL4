#include "core/characters/monster_scene_graphics.h"
#include "core/effects/scene_render_queue.h"
#include <stdexcept>
#include <algorithm>
#include <exception>

namespace pal4::portable {
struct MonsterGraphicsRuntimeState::Data {
    const SceneMonsterInstances* owner{};
    struct Item {SceneMonsterHandle handle;bool registered{};std::vector<Matrix> frames;ActorRuntimeState actor;};
    std::vector<Item> items;
};
struct MonsterSceneGraphics::Impl {
    struct Item {
        SceneMonsterHandle handle;
        std::unique_ptr<AtomicDistanceInstance> distance;
        Scene mesh;
        std::vector<Matrix> frames;
        bool registered{true};
        std::unique_ptr<ActorRenderer> actor_gpu;
    };
    SceneMonsterInstances& actors;
    std::vector<std::unique_ptr<Item>> items;
    bool uploaded{},transition{};
    std::weak_ptr<MonsterGraphicsResume::Data> pending_resume;
    RenderDevice* device{};
    void RequireIdle()const{if(transition)throw std::logic_error("reentrant monster graphics operation");}
    struct Transition {
        Impl& owner;bool active{true};explicit Transition(Impl& s):owner(s){s.RequireIdle();s.transition=true;}
        ~Transition(){if(active)owner.transition=false;}
    };
    void RetireProducers(){
        if((actors.PoseConsumerCount()||actors.RootConsumerCount())&&std::any_of(items.begin(),items.end(),[](const auto& i){return bool(i->actor_gpu);}))actors.SuspendGraphics();
    }
    void Reset(bool abandon){
        for(auto& item:items){
            item->actor_gpu.reset();
            (void)abandon;
            item->mesh={};item->frames.clear();
        }
        uploaded=false;device=nullptr;
    }
    Impl(SceneMonsterInstances& a,DistanceOptimization& engine):actors(a) {
        items.reserve(actors.Size());
        for(std::size_t i=0;i<actors.Size();++i){
            auto item=std::make_unique<Item>();item->handle=actors.Handle(i);
            item->distance=std::make_unique<AtomicDistanceInstance>(actors.Model(item->handle),engine);
            items.push_back(std::move(item));
        }
    }
};
struct MonsterGraphicsResume::Data {
    struct Next {std::unique_ptr<ActorRenderer> gpu;std::vector<Matrix> frames;};
    MonsterSceneGraphics::Impl* owner{};RenderDevice* device{};
    std::shared_ptr<const MonsterGraphicsRuntimeState::Data> saved;
    std::vector<Next> next;std::unique_ptr<MonsterProducerGraphicsResume> producers;
    bool validated{},committed{};
    void Abort()noexcept{if(!owner)return;producers.reset();next.clear();saved.reset();owner->pending_resume.reset();owner->transition=false;owner=nullptr;validated=false;}
    ~Data(){Abort();}
    void Validate(){
        validated=false;
        if(!owner||committed||!owner->transition||owner->uploaded||owner->pending_resume.lock().get()!=this||!saved||!producers||!device)throw std::logic_error("monster graphics plan is cancelled or source phase changed");
        if(saved->owner!=&owner->actors||saved->items.size()!=owner->items.size()||next.size()!=owner->items.size())throw std::logic_error("monster graphics prepared collection differs");
        producers->Validate();
        for(std::size_t i=0;i<next.size();++i){const auto& item=*owner->items[i];const auto& source=saved->items[i];
            if(item.actor_gpu||item.handle!=source.handle||item.registered!=source.registered||!next[i].gpu||next[i].gpu->CaptureRuntimeState()!=source.actor||next[i].frames!=source.frames)throw std::logic_error("monster graphics prepared state differs");
        }
        validated=true;
    }
};
MonsterGraphicsResume::MonsterGraphicsResume(std::shared_ptr<Data> d)noexcept:data_(std::move(d)){}
MonsterGraphicsResume::~MonsterGraphicsResume()=default;
void MonsterGraphicsResume::Validate(){data_->Validate();}
bool MonsterGraphicsResume::Committed()const noexcept{return data_->committed;}
void MonsterGraphicsResume::Commit(){Validate();CommitValidated();}
std::vector<ActorRenderer*> MonsterGraphicsResume::Renderers()const{
    const auto& d=*data_;if(!d.owner||d.committed||!d.owner->transition||d.owner->pending_resume.lock().get()!=&d)throw std::logic_error("monster prepared renderers are no longer available");
    std::vector<ActorRenderer*> result;result.reserve(d.next.size());for(const auto& item:d.next)result.push_back(item.gpu.get());return result;
}
void MonsterGraphicsResume::CommitValidated()noexcept{
    auto& d=*data_;if(!d.owner||!d.validated||d.committed||!d.producers)std::terminate();auto& s=*d.owner;
    if(s.uploaded||!s.transition||s.pending_resume.lock().get()!=&d)std::terminate();
    d.producers->CommitValidated();
    for(std::size_t i=0;i<d.next.size();++i){s.items[i]->actor_gpu=std::move(d.next[i].gpu);s.items[i]->frames=std::move(d.next[i].frames);}
    s.uploaded=true;s.device=d.device;s.pending_resume.reset();s.transition=false;d.owner=nullptr;d.committed=true;d.validated=false;
}
MonsterSceneGraphics::MonsterSceneGraphics(SceneMonsterInstances& actors,DistanceOptimization& engine)
    :impl_(std::make_unique<Impl>(actors,engine)){}
MonsterSceneGraphics::~MonsterSceneGraphics(){if(auto pending=impl_->pending_resume.lock())pending->Abort();Release();}
bool MonsterSceneGraphics::Uploaded() const noexcept{return impl_->uploaded;}
bool MonsterSceneGraphics::UsesInstances(const SceneMonsterInstances& actors) const noexcept{return &impl_->actors==&actors;}
RenderDevice& MonsterSceneGraphics::Device(){
    impl_->RequireIdle();
    if(!impl_->uploaded || !impl_->device || impl_->items.empty())throw std::logic_error("monster graphics have no live backend device");
    return *impl_->device;
}
AtomicDistanceInstance& MonsterSceneGraphics::Distance(SceneMonsterHandle handle){
    (void)impl_->actors.Model(handle);return *impl_->items.at(handle.index)->distance;
}
bool MonsterSceneGraphics::Registered(SceneMonsterHandle handle) const {
    (void)impl_->actors.Model(handle);return impl_->items.at(handle.index)->registered;
}
void MonsterSceneGraphics::SetMaterialColor(SceneMonsterHandle handle,std::uint32_t color){
    impl_->RequireIdle();(void)impl_->actors.Model(handle);auto& item=*impl_->items.at(handle.index);
    if(!impl_->uploaded || !item.actor_gpu)throw std::logic_error("monster material requires its actual renderer");
    item.actor_gpu->SetMaterialColor(color);item.actor_gpu->RefreshAlphaBindings();
}
void MonsterSceneGraphics::Register(SceneMonsterHandle handle){
    impl_->RequireIdle();
    (void)impl_->actors.Model(handle);
    auto& item=*impl_->items.at(handle.index);
    if(!impl_->uploaded)throw std::logic_error("monster graphics registration requires uploaded resources");
    if(item.actor_gpu==nullptr){
        throw std::logic_error("monster graphics registration requires its backend renderer");
    }
    item.registered=true;
}
void MonsterSceneGraphics::Unregister(SceneMonsterHandle handle){
    impl_->RequireIdle();
    (void)impl_->actors.Model(handle);impl_->items.at(handle.index)->registered=false;
}
void MonsterSceneGraphics::Release(){
    Impl::Transition transition(*impl_);impl_->RetireProducers();impl_->Reset(false);
}
void MonsterSceneGraphics::Abandon(){
    Impl::Transition transition(*impl_);impl_->RetireProducers();impl_->Reset(true);
}
void MonsterSceneGraphics::Upload(){
    Impl::Transition transition(*impl_);
    if(impl_->actors.PoseConsumerCount()||impl_->actors.RootConsumerCount())throw std::logic_error("native monster producers require their prepared or restored render resources");
    impl_->Reset(false);
    try{
        if(!impl_->items.empty())
            throw std::logic_error("nonempty monster graphics require a render backend");
        impl_->uploaded=true;
    }catch(...){impl_->Reset(false);throw;}
}
void MonsterSceneGraphics::Upload(RenderBackend& backend){
    Impl::Transition transition(*impl_);auto* device=&backend.device();
    if(impl_->actors.PoseConsumerCount()||impl_->actors.RootConsumerCount())throw std::logic_error("native monster producers require their prepared or restored render resources");
    std::vector<std::unique_ptr<ActorRenderer>> next;
    next.reserve(impl_->items.size());
    for(const auto& item:impl_->items){
        auto gpu=backend.createActor();
        if(!gpu)throw std::logic_error("monster actor factory returned no renderer");
        gpu->Build(impl_->actors.Model(item->handle));
        next.push_back(std::move(gpu));
    }
    // All resources exist before publication. Do not replace distance/clump
    // owners borrowed by collision, fade and the original render dispatcher.
    for(std::size_t i=0;i<next.size();++i){
        auto& item=*impl_->items[i];
        item.actor_gpu.swap(next[i]);
        item.mesh={};item.frames.clear();
    }
    impl_->uploaded=true;impl_->device=device;
}
void MonsterSceneGraphics::Upload(RenderBackend& backend,MonsterRenderResources& prepared){
    Impl::Transition transition(*impl_);auto* device=&backend.device();
    if(impl_->uploaded)throw std::logic_error("monster graphics already published");
    auto next=prepared.Take(impl_->actors,backend);
    for(std::size_t i=0;i<next.size();++i)impl_->items[i]->actor_gpu=std::move(next[i]);
    impl_->uploaded=true;impl_->device=device;
}
std::vector<ActorRenderer*> MonsterSceneGraphics::Renderers()const{
    impl_->RequireIdle();
    if(!impl_->uploaded)throw std::logic_error("monster graphics are not uploaded");
    std::vector<ActorRenderer*> result;result.reserve(impl_->items.size());
    for(const auto& item:impl_->items){if(!item->actor_gpu)throw std::logic_error("monster checkpoint requires actual backend resources");result.push_back(item->actor_gpu.get());}
    return result;
}
MonsterGraphicsRuntimeState MonsterSceneGraphics::CaptureRuntimeState()const{
    Impl::Transition transition(*impl_);
    if(!impl_->uploaded)throw std::logic_error("monster graphics are not uploaded");
    auto data=std::make_shared<MonsterGraphicsRuntimeState::Data>();data->owner=&impl_->actors;
    for(const auto& item:impl_->items){
        if(!item->actor_gpu)throw std::logic_error("monster checkpoint requires actual backend resources");
        data->items.push_back({item->handle,item->registered,item->frames,item->actor_gpu->CaptureRuntimeState()});
    }
    MonsterGraphicsRuntimeState state;state.data_=std::move(data);return state;
}
void MonsterSceneGraphics::RetireGraphics(){
    Impl::Transition transition(*impl_);impl_->actors.SuspendGraphics();
    for(auto& item:impl_->items)item->actor_gpu.reset();
    impl_->uploaded=false;impl_->device=nullptr;
}
void MonsterSceneGraphics::RestoreRuntimeState(const MonsterGraphicsRuntimeState& state,RenderBackend& backend){
    auto plan=PrepareRuntimeState(state,backend);plan->CommitValidated();
}
std::unique_ptr<MonsterGraphicsResume> MonsterSceneGraphics::PrepareRuntimeState(const MonsterGraphicsRuntimeState& state,RenderBackend& backend){
    Impl::Transition transition(*impl_);auto* device=&backend.device();
    if(impl_->uploaded||!state.data_||state.data_->owner!=&impl_->actors||state.data_->items.size()!=impl_->items.size())throw std::logic_error("monster restoration requires matching retired owners");
    auto data=std::make_shared<MonsterGraphicsResume::Data>();data->next.reserve(impl_->items.size());data->owner=impl_.get();data->device=device;data->saved=state.data_;impl_->pending_resume=data;
    auto& next=data->next;
    for(std::size_t i=0;i<impl_->items.size();++i){
        const auto& item=*impl_->items[i];const auto& saved=state.data_->items[i];
        if(item.handle!=saved.handle||item.registered!=saved.registered)throw std::logic_error("monster logical owner changed during graphics retirement");
        auto gpu=backend.createActor();if(!gpu)throw std::logic_error("monster actor restore factory returned no renderer");gpu->RestoreRuntimeState(impl_->actors.Model(item.handle),saved.actor);next.push_back({std::move(gpu),saved.frames});
    }
    data->producers=impl_->actors.PrepareGraphics([&](SceneMonsterHandle h,const Actor& actor){
        if(&actor!=&impl_->actors.Model(h))throw std::logic_error("monster restore model identity changed");
        return next.at(h.index).gpu->OriginalAnimationConsumer();
    },[&](SceneMonsterHandle h,const Actor& actor){
        if(&actor!=&impl_->actors.Model(h))throw std::logic_error("monster root restore model identity changed");
        return next.at(h.index).gpu->OriginalRootConsumer();
    });
    data->Validate();auto plan=std::unique_ptr<MonsterGraphicsResume>(new MonsterGraphicsResume(std::move(data)));transition.active=false;return plan;
}
std::uint32_t MonsterSceneGraphics::Draw(SceneMonsterHandle handle,const Matrix& projection,std::array<float,3> camera,
                                      const ActorRenderOptions& options){
    Impl::Transition transition(*impl_);
    if((impl_->actors.PoseConsumerCount()||impl_->actors.RootConsumerCount())&&impl_->actors.GraphicsSuspended())throw std::logic_error("native monster producers are retired");
    // Validate generation before indexing a GPU slot, including after reload.
    (void)impl_->actors.Model(handle);
    if(!Registered(handle))throw std::logic_error("monster graphics instance is not registered");
    if(!impl_->uploaded)throw std::logic_error("monster graphics require upload in the current context");
    auto& item=*impl_->items.at(handle.index);
    if(!item.actor_gpu&&(options.alpha_queue||options.submission_observer))
        throw std::logic_error("legacy monster graphics cannot consume backend submission options");
    if(item.actor_gpu)impl_->actors.Playback(handle).SampleFrames(item.frames);
    (void)projection;
    const auto model=impl_->actors.InstanceTransform(handle);
    if(item.actor_gpu){
        if(options.atomic_appearance)throw std::logic_error("monster distance callback already owns its Atomic appearance");
        if(!impl_->actors.UsesPoseConsumer(handle))item.actor_gpu->SetFrames(item.frames);
        if(!impl_->actors.UsesRootConsumer(handle))item.actor_gpu->SetInstanceMatrix(model);
        SceneRenderQueue local;auto draw_options=options;if(!draw_options.alpha_queue)draw_options.alpha_queue=&local;
        item.distance->BeginAtomicFrame();
        draw_options.atomic_appearance=[distance=item.distance.get()](const ActorAtomicContext& context){return distance->EvaluateAtomic(context);};
        item.actor_gpu->Render({},draw_options);
        local.Flush();
        const auto appearance=item.distance->Appearance();
        std::uint32_t triangles{};const auto& draws=impl_->actors.Model(handle).mesh.draws;
        for(std::size_t i=0;i<draws.size();++i)if(appearance.empty() || appearance[i].visible)triangles+=draws[i].count/3;
        return triangles;
    }
    (void)camera;
    throw std::logic_error("monster renderer is missing");
}
}
