#include "core/effects/effect_dialog.h"
#include "core/effects/effect_nested.h"
#include "core/effects/effect_queue_order.h"
#include "core/effects/dialog_object.h"
#include "core/effects/effect_system_callbacks.h"
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>
namespace pal4::portable {
namespace {
void Require(bool value,const char* message){if(!value)throw std::logic_error(message);}
constexpr unsigned kOwner=1,kDialog=2,kText=3,kContainer=4,kRoot=5,kParent=6;
constexpr unsigned kTasks=0x1000,kRecords=0x10000,kObjects=0x20000,kFrames=0x30000;
constexpr unsigned kTemplates=0x40000;
std::atomic<std::uint64_t> next_identity{1};
std::atomic<std::uint64_t> next_registration{1};
IEffectCameraObjectHostFactory::DialogContext CameraContextForOwner(
    IEffectCameraObjectHostFactory::DialogContext context,std::uint64_t identity){
    if(context.effect || !context.group)return context;
    // Reuse this actual Dialog owner's lifetime identity. Playback slot tokens
    // occupy the low range; nested Dialogs use a checked, disjoint token range.
    Require(identity<0x10000000ull,"nested Dialog camera identity space exhausted");
    return {0x80000000u|static_cast<std::uint32_t>(identity),context.group,context.scale_receiver};
}
}
struct EffectDialog::Impl final:IDialogObjectResumeRuntime,IDialogObjectStartRuntime,
    IDialogObjectPauseRuntime,IDialogObjectUpdateRuntime,IDialogObjectActivationRuntime,
    IDialogObjectStopRuntime {
    // Camera hosts borrow these values even while the sequence is retiring.
    DialogObjectState state{};
    // The native object lists append on resume. A slot is stable across
    // pauses, but its place relative to other branches is not.
    std::vector<std::uint64_t> queued;
    void SetQueued(std::size_t slot,bool active){
        auto& ticket=queued.at(slot);
        if(!active)ticket=0;
        else ticket=next_registration.fetch_add(1,std::memory_order_relaxed);
    }
    struct Update {
        Impl* owner;
        std::size_t slot;
    };
    enum Queue : std::size_t { BaseCamera, CameraOffset, EarlyParticle, LateParticle, Thunder, QueueCount };
    std::array<std::vector<Update>,QueueCount> updates;
    std::set<std::pair<std::size_t,std::size_t>> shadow_queued;
    std::map<std::string,LiveTargetReader,std::less<>> live_targets;
    std::function<Point3()> position_follower;
    std::map<std::string,std::array<float,3>> stored_targets;
    const std::uint64_t identity=next_identity.fetch_add(1,std::memory_order_relaxed);
    EffectSequence sequence;
    std::optional<std::uint32_t> runtime_id;
    MessageSender message_sender;
    ParticleRandom& random;
    std::vector<unsigned> references;
    std::vector<bool> attached;
    std::size_t task_count;
    bool root_alive{},container_alive{},parent_attached{},distance_clip{};
    EffectMatrix parent=IdentityEffectMatrix(),local=IdentityEffectMatrix(),world=IdentityEffectMatrix();
    // Reset/Cleanup的ProcessEffectEvent是出队，与Activation/Resume的入队分离。
    struct ResetAdapter final:IDialogObjectResetRuntime {
        Impl& s;explicit ResetAdapter(Impl& owner):s(owner){}
        void CleanupObjectCollection(unsigned c) override{s.CleanupObjectCollection(c);}
        void DestroyTaskContainer(unsigned c) override{s.DestroyTaskContainer(c);}
        void Free(unsigned p) override{s.Free(p);}
        unsigned ReadWord(unsigned a,unsigned o) override{return s.ReadWord(a,o);}
        void WriteWord(unsigned a,unsigned o,unsigned v) override{s.WriteWord(a,o,v);}
        bool EffectsEnabled() override{return false;}
        bool EffectIsActive(unsigned e) override{return s.EffectIsActive(e);}
        void SetEffectMode(unsigned e,unsigned m) override{s.SetEffectMode(e,m);}
        void ReleaseEffectReferences(unsigned e) override{s.sequence.HideObject(s.Index(e));}
        void ProcessEffectEvent(unsigned owner,unsigned e) override{s.CheckOwner(owner);s.SetQueued(s.Index(e),false);}
    };
    struct CleanupAdapter final:IDialogObjectEffectCleanupRuntime {
        Impl& s;explicit CleanupAdapter(Impl& owner):s(owner){}
        unsigned ReadWord(unsigned a,unsigned o) override{return s.ReadWord(a,o);}
        void WriteWord(unsigned a,unsigned o,unsigned v) override{s.WriteWord(a,o,v);}
        bool EffectsEnabled() override{return false;}
        bool EffectIsActive(unsigned e) override{return s.EffectIsActive(e);}
        unsigned EffectFrame(unsigned e) override{return s.EffectFrame(e);}
        unsigned FrameParent(unsigned f) override{return s.FrameParent(f);}
        void RemoveFrameChild(unsigned f) override{s.RemoveFrameChild(f);}
        void ProcessEffectEvent(unsigned owner,unsigned e) override{s.CheckOwner(owner);s.SetQueued(s.Index(e),false);}
        void DestroyEffect(unsigned e) override{s.sequence.ReleaseObject(s.Index(e));}
    };
    Impl(EffectPlan plan,EffectTextures& textures,ParticleRandom& rng,ParticleCounts& pc,EffectObjectCounts& cc,pal4::INativeEffectSound* audio,EffectRangeRandom* ranges,IEffectCameraObjectHostFactory* camera_hosts,IEffectCameraObjectHostFactory::DialogContext context,EffectTaskClock task_clock)
        :queued(plan.object_ids.size()),stored_targets(plan.targets),sequence(plan,textures,rng,pc,cc,false,audio,ranges,camera_hosts,CameraContextForOwner(context,identity),std::move(task_clock),EffectSequence::ObjectCreation::OnDialogActivation),random(rng),references(sequence.ObjectCount()),
         attached(sequence.ObjectCount()),task_count(plan.task_ids.size()){
        Require(task_count>0 && task_count<=4096,"invalid Dialog task count");
        distance_clip=plan.distance_clip;
        state.words[20]=plan.distance_clip?0x01000000u:0u;
        state.words[3]=kOwner;state.words[4]=kText;state.words[21]=std::bit_cast<unsigned>(plan.camera_start);
        state.words[24]=kTasks;state.words[25]=kTasks+static_cast<unsigned>(task_count)*8;
        state.words[28]=kRecords;state.words[29]=kRecords+static_cast<unsigned>(references.size())*20;
        for(unsigned i:{47u,48u,49u})state.words[i]=std::bit_cast<unsigned>(1.f);
        sequence.BindDialogLocalTransform([this]{return local;});
        sequence.BindParentBytes([this](std::uint32_t offset){Require(offset==83||offset==88,"unsupported parent Dialog flag");return static_cast<std::uint8_t>(state.words[offset/4]>>(8*(offset%4)));});
        sequence.BindParentQueue([this](std::size_t index,bool active){SetQueued(index,active);});
        // Original 0x630600 leaves the queue unchanged when removal misses.
        sequence.BindShadowQueue([this](std::size_t index,std::size_t child,bool active){Require(index<queued.size(),"foreign Dialog shadow object");const auto key=std::pair{index,child};if(active)Require(shadow_queued.insert(key).second,"Dialog shadow already queued");else (void)shadow_queued.erase(key);});
        sequence.BindLiveTargetReader([this](std::string_view name)->std::optional<Point3>{const auto i=live_targets.find(name);if(i!=live_targets.end())return i->second();const auto stored=stored_targets.find(std::string(name));return stored==stored_targets.end()?Point3{}:stored->second;});
        sequence.BindStoredTargetReader([this](std::string_view name)->std::optional<Point3>{const auto stored=stored_targets.find(std::string(name));return stored==stored_targets.end()?Point3{}:stored->second;});
    }
    ~Impl(){sequence.DestroyTasks();CleanupAdapter cleanup(*this);(void)DialogObject::StopEffects(state,cleanup);}
    std::size_t Index(unsigned e) const{Require(e>=kObjects && e-kObjects<references.size(),"invalid Dialog effect token");const auto i=e-kObjects;Require(sequence.HasObject(i),"released Dialog effect token");return i;}
    std::size_t Record(unsigned a) const{Require(a>=kRecords && (a-kRecords)%20==0 && (a-kRecords)/20<references.size(),"invalid Dialog object record");return (a-kRecords)/20;}
    void CheckOwner(unsigned owner) const{Require(owner==kOwner,"invalid Dialog owner");}
    void CheckContainer(unsigned c) const{Require(c==kContainer && container_alive,"invalid Dialog task container");}
    void RefreshWorld(){
        try{world=parent_attached?MultiplyEffectMatrices(parent,local):local;}
        catch(const std::exception& e){throw std::runtime_error("dialog world transform: "+std::string(e.what()));}
        for(std::size_t i=0;i<attached.size();++i)if(attached[i] && sequence.HasObject(i)){
            try{sequence.SetObjectParentTransform(i,world);}
            catch(const std::exception& e){throw std::runtime_error("dialog object "+std::to_string(i)+" ("+std::string(sequence.ObjectName(i))+"): "+e.what());}
        }
    }
    unsigned ReadWord(unsigned a,unsigned o) override{const auto i=Record(a);if(o==4)return kObjects+static_cast<unsigned>(i);Require(o==16,"unsupported Dialog record read");return references[i];}
    void WriteWord(unsigned a,unsigned o,unsigned v) override{
        if(a>=kTasks && a<kTasks+task_count*8){Require((a-kTasks)%8==0 && o==4 && v==0,"invalid Dialog task record clear");return;}
        const auto i=Record(a);Require(o==16 && (v==0 || v==kObjects+i),"invalid Dialog object reference");references[i]=v;
    }
    std::string_view ReadText(unsigned a) override{Require(a>=kObjects && a-kObjects<references.size(),"invalid Dialog text token");return sequence.ObjectName(a-kObjects);}
    unsigned ResolveTextProperty(unsigned manager,std::string_view name) override{Require(manager==kText,"invalid Dialog text manager");for(std::size_t i=0;i<references.size();++i)if(sequence.ObjectName(i)==name)return kTemplates+static_cast<unsigned>(i);throw std::logic_error("missing Dialog effect template");}
    unsigned HandleEffectEvent(unsigned property,unsigned object,unsigned owner) override{
        Require(object==kDialog,"invalid Dialog context");CheckOwner(owner);Require(property>=kTemplates && property-kTemplates<references.size(),"invalid Dialog template token");
        // Original629BC0 creates one payload per ObjectList record, even when
        // several records resolve the same template. Preserve record ownership.
        const auto name=sequence.ObjectName(property-kTemplates);
        for(std::size_t i=0;i<references.size();++i)if(!references[i] && sequence.ObjectName(i)==name){
            sequence.EnsureObject(i);
            return kObjects+static_cast<unsigned>(i);
        }
        throw std::logic_error("Dialog template has no unoccupied instance record");
    }
    bool EffectsEnabled() override{return false;}
    bool EffectIsActive(unsigned e) override{return sequence.IsDummy(Index(e));}
    void ProcessEffectEvent(unsigned owner,unsigned e) override{CheckOwner(owner);SetQueued(Index(e),true);}
    unsigned EffectFrame(unsigned e) override{return kFrames+static_cast<unsigned>(Index(e));}
    void AddFrameChild(unsigned root,unsigned frame) override{Require(root==kRoot && root_alive && frame>=kFrames && frame-kFrames<attached.size(),"invalid Dialog child frame");attached[frame-kFrames]=true;RefreshWorld();}
    unsigned FrameParent(unsigned frame) override{if(frame==kRoot){Require(root_alive,"missing Dialog root frame");return parent_attached?kParent:0;}Require(frame>=kFrames && frame-kFrames<attached.size(),"invalid Dialog frame");return attached[frame-kFrames]?kRoot:0;}
    void RemoveFrameChild(unsigned frame) override{if(frame==kRoot){parent_attached=false;RefreshWorld();return;}Require(frame>=kFrames && frame-kFrames<attached.size(),"invalid Dialog frame");const auto i=frame-kFrames;attached[i]=false;sequence.SetObjectParentTransform(i,IdentityEffectMatrix());}
    void ResetBeforePlayback(DialogObjectState& s) override{ResetAdapter reset(*this);(void)DialogObject::ResetRuntimeState(s,reset);}
    void DestroyFrame(unsigned f) override{Require(f==kRoot && root_alive,"invalid Dialog frame destroy");for(std::size_t i=0;i<attached.size();++i)if(attached[i]){sequence.SetObjectParentTransform(i,IdentityEffectMatrix());attached[i]=false;}root_alive=false;parent_attached=false;}
    unsigned CreateFrame() override{Require(!root_alive,"Dialog root already exists");root_alive=true;return kRoot;}
    void RefreshFrame(DialogObjectState& s) override{
        Require(root_alive && s.words[43]==kRoot,"missing Dialog frame");
        auto point=[&](unsigned i){return Point3{std::bit_cast<float>(s.words[i]),std::bit_cast<float>(s.words[i+1]),std::bit_cast<float>(s.words[i+2])};};
        local=InstanceMatrix(point(44),point(50));const auto scale=point(47);for(unsigned c=0;c<3;++c)for(unsigned r=0;r<3;++r)local[c*4+r]*=scale[c];RefreshWorld();
    }
    void DestroyTaskContainer(unsigned c) override{CheckContainer(c);sequence.DestroyTasks();container_alive=false;}
    void Free(unsigned a) override{Require(a==kContainer && !container_alive,"invalid Dialog container free");}
    unsigned Allocate(unsigned bytes) override{Require(bytes==16 && !container_alive,"invalid Dialog container allocation");return kContainer;}
    unsigned InitializeTaskContainer(unsigned a) override{Require(a==kContainer && !container_alive,"invalid Dialog container initialization");container_alive=true;return a;}
    bool ActivateEffects(DialogObjectState& s) override{return DialogObject::ActivateEffects(s,kDialog,*this);}
    void StopEffects(DialogObjectState& s) override{sequence.DestroyTasks();CleanupAdapter cleanup(*this);(void)DialogObject::StopEffects(s,cleanup);}
    bool InitializeTasks(DialogObjectState&) override{CheckContainer(kContainer);sequence.BeginTasks(false);return true;}
    void ResetTaskSlots(DialogObjectState&) override{sequence.ClearTasks();}
    unsigned ReadEffectHandle(unsigned r) override{return ReadWord(r,16);}
    void SetEffectMode(unsigned e,unsigned mode) override{Require(mode<=1,"invalid Dialog effect mode");sequence.SetObjectMode(Index(e),mode!=0);}
    void WriteEffectWord(unsigned e,unsigned offset,unsigned value) override{(void)Index(e);Require((offset==16 && value==kOwner)||(offset==12 && value==kDialog),"unsupported Dialog effect metadata");}
    bool RestartEffect(unsigned e) override{return sequence.ResetObject(Index(e));}
    int Random15() override{return random.Next15();}
    bool ResumePlayback(DialogObjectState& s) override{return DialogObject::ResumePlayback(s,kDialog,*this);}
    bool PreparePlayback(DialogObjectState& s) override{return DialogObject::PreparePlayback(s,*this);}
    void PauseEffect(unsigned e) override{sequence.PreRenderObject(Index(e));}
    void BeginWaiting(unsigned c) override{CheckContainer(c);sequence.BeginWaiting();}
    // Nested dialogs register in the same EffectSystem. ObjectList traversal
    // gives insertion order inside each linked list, not the order across
    // lists. An early child particle (+152) precedes every late particle
    // (+176), including those registered by the parent or another branch.
    void AdvanceRecordedTasks(const ScopedEffectQueueOrder::Earlier& record,double dt){
        for(const auto& path:record.order){
            auto* owner=this;
            for(std::size_t level=0;level<path.size();++level){
                const auto slot=path[level];
                if(!owner->queued.at(slot))break;
                if(level+1==path.size()){
                    owner->sequence.AdvanceNestedTasks(slot,dt);
                    break;
                }
                const auto* nested=owner->sequence.Nested(slot);
                if(!nested || !nested->Child())break;
                owner=nested->Child()->impl_.get();
            }
        }
    }
    void CollectUpdates(Impl& root,double dt,bool recorded){
        for(std::size_t i=0;i<queued.size();++i){
            if(!queued[i])continue;
            if(const auto* branch=sequence.Nested(i)){
                if(const auto* child=recorded?branch->Child():sequence.AdvanceNestedTasks(i,dt))
                    child->impl_->CollectUpdates(root,dt,recorded);
                continue;
            }
            Queue queue;
            if(const auto* camera=sequence.Camera(i))
                queue=camera->InheritCurrent()?CameraOffset:BaseCamera;
            // +92 only advances the timer. The path samples CRT at render,
            // after both particle queues, even when no capture is requested.
            else if(sequence.Thunder(i))queue=Thunder;
            else if(const auto* particle=sequence.Particle(i))
                queue=particle->RenderBeforeClump()?EarlyParticle:LateParticle;
            else {
                sequence.AdvanceObject(i,dt);
                continue;
            }
            root.updates[queue].push_back({this,i});
        }
        sequence.AdvanceShadowChildren(dt);
    }

    int UpdateTaskContainer(unsigned c,float dt) override{CheckContainer(c);sequence.AdvanceTasks(dt);return 0;}
    bool TaskContainerReady(unsigned c) override{CheckContainer(c);return sequence.TasksFinished();}
    int ResetRuntimeState(DialogObjectState& s) override{ResetBeforePlayback(s);return 0;}
    std::array<float,3> ObjectPosition(unsigned token) override{Require(token==1 && bool(position_follower),"Dialog frame tracking is not bound");return position_follower();}
    int SetAbsolutePosition(DialogObjectState& s,const std::array<float,3>& p) override{for(float v:p)Require(std::isfinite(v),"invalid tracked Dialog position");for(unsigned i=0;i<3;++i)s.words[44+i]=std::bit_cast<unsigned>(p[i]);if(root_alive)RefreshFrame(s);return 1;}
    void CleanupObjectCollection(unsigned c) override{CheckContainer(c);sequence.ClearTasks();}
    void InitializeEffectSystem() override{}
    double EffectValue(unsigned e) override{return sequence.ObjectDuration(Index(e));}
};
EffectDialog::EffectDialog(EffectPlan p,EffectTextures& t,ParticleRandom& r,ParticleCounts& pc,EffectObjectCounts& cc,pal4::INativeEffectSound* audio,EffectRangeRandom* ranges,IEffectCameraObjectHostFactory* camera_hosts,IEffectCameraObjectHostFactory::DialogContext context,EffectTaskClock task_clock):impl_(std::make_unique<Impl>(std::move(p),t,r,pc,cc,audio,ranges,camera_hosts,context,std::move(task_clock))){}
EffectDialog::~EffectDialog()=default;
bool EffectDialog::Prepare(){return DialogObject::StartPlayback(impl_->state,*impl_);}
bool EffectDialog::BeginWaiting(){return DialogObject::PausePlayback(impl_->state,*impl_);}
void EffectDialog::AdvanceTasks(float dt){Require(std::isfinite(dt)&&dt>=0,"invalid Dialog delta");(void)DialogObject::UpdatePlayback(impl_->state,dt,*impl_);}
void EffectDialog::AdvanceObjects(double dt){
    Require(std::isfinite(dt)&&dt>=0,"invalid Dialog object delta");
    // Run nested task updates first. The work lists borrow object slots only
    // during this call and retain capacity, not child ownership, across frames.
    for(auto& queue:impl_->updates)queue.clear();
    const auto* order=ScopedEffectQueueOrder::RecordedOrder();
    if(order)impl_->AdvanceRecordedTasks(*order,dt);
    impl_->CollectUpdates(*impl_,dt,order!=nullptr);
    const auto registered_before=[](const Impl::Update& a,const Impl::Update& b){
        return a.owner->queued[a.slot]<b.owner->queued[b.slot];
    };
    // StartCameraTask re-registers its camera on +68. At a cut the
    // outgoing camera can still be live for a few ticks (e.g. CA49).
    for(const auto index:{Impl::BaseCamera,Impl::CameraOffset,Impl::EarlyParticle,Impl::LateParticle}){
        auto& queue=impl_->updates[index];
        if(!std::is_sorted(queue.begin(),queue.end(),registered_before))
            std::sort(queue.begin(),queue.end(),registered_before);
    }
    for(auto& queue:impl_->updates){
        for(const auto& [owner,slot]:queue)
            if(owner->queued[slot])owner->sequence.AdvanceObject(slot,dt);
        queue.clear();
    }
}
void EffectDialog::SetSceneCamera(const RenderCamera& c){impl_->sequence.SetSceneCamera(c);}
void EffectDialog::Reset(){impl_->ResetBeforePlayback(impl_->state);}
void EffectDialog::ReturnToCache(){Require(!HasTasks() && QueuedObjects()==0,"reset Dialog before returning to cache");SetPositionFollower({});impl_->live_targets.clear();impl_->state.words[1]=(impl_->state.words[1]&~0xffu)|1u;impl_->state.words[20]&=~0xffu;if(impl_->root_alive && impl_->parent_attached)impl_->RemoveFrameChild(kRoot);}
void EffectDialog::SetPositionFollower(std::function<Point3()> reader){impl_->position_follower=std::move(reader);(void)DialogObject::SetVisibility(impl_->state,impl_->position_follower?1u:0u);}
void EffectDialog::SetLiveTarget(std::string_view name,LiveTargetReader read){Require(!name.empty() && bool(read),"invalid live effect target");impl_->live_targets.insert_or_assign(std::string(name),std::move(read));}
std::optional<Point3> EffectDialog::ReadLiveTarget(std::string_view name) const{const auto i=impl_->live_targets.find(name);if(i==impl_->live_targets.end())return {};return i->second();}
double EffectDialog::Stop(bool detach){return DialogObject::StopPlayback(impl_->state,detach,*impl_);}
void EffectDialog::SetParentTransform(const EffectMatrix& matrix){ValidateEffectMatrix(matrix);Require(impl_->root_alive,"prepare Dialog before attaching parent");impl_->parent=matrix;impl_->parent_attached=true;impl_->RefreshWorld();}
void EffectDialog::DetachParentFrame(){
    Require(impl_->root_alive,"cannot detach a missing Dialog frame");
    if(impl_->parent_attached)impl_->RemoveFrameChild(kRoot);
}
void EffectDialog::RestoreDetachedTransform(const EffectMatrix& matrix){ValidateEffectMatrix(matrix);Require(impl_->root_alive && !impl_->parent_attached,"Dialog frame must be detached before restoring LTM");impl_->local=matrix;impl_->RefreshWorld();}
void EffectDialog::SetTransform(Point3 p,Point3 r,Point3 s){const auto matrix=InstanceMatrix(p,r);ValidateEffectMatrix(matrix);for(float v:s)Require(std::isfinite(v),"invalid Dialog scale");for(unsigned i=0;i<3;++i){impl_->state.words[44+i]=std::bit_cast<unsigned>(p[i]);impl_->state.words[47+i]=std::bit_cast<unsigned>(s[i]);impl_->state.words[50+i]=std::bit_cast<unsigned>(r[i]);}if(impl_->root_alive)impl_->RefreshFrame(impl_->state);}
void EffectDialog::SetPosition(Point3 position){
    for(float value:position)Require(std::isfinite(value),"invalid Dialog position");
    struct Transform final:IDialogObjectTransformRuntime {
        Impl& owner;
        explicit Transform(Impl& value):owner(value){}
        int RefreshTransform(DialogObjectState& state) override {
            if(owner.root_alive)owner.RefreshFrame(state);
            return 0;
        }
        std::uint32_t FrameParent(std::uint32_t frame) override{return owner.FrameParent(frame);}
        int RemoveFrameChild(std::uint32_t frame) override{owner.RemoveFrameChild(frame);return 0;}
        int AddFrameChild(std::uint32_t parent,std::uint32_t frame) override{owner.AddFrameChild(parent,frame);return 0;}
    } runtime(*impl_);
    (void)DialogObject::SetPosition(impl_->state,position,false,runtime);
}
void EffectDialog::SetScale(Point3 scale){
    Point3 position,rotation;
    for(unsigned i=0;i<3;++i){position[i]=std::bit_cast<float>(impl_->state.words[44+i]);rotation[i]=std::bit_cast<float>(impl_->state.words[50+i]);}
    SetTransform(position,rotation,scale);
}
void EffectDialog::SetRotation(Point3 rotation,bool additive){
    Point3 position,scale,current;
    for(unsigned i=0;i<3;++i){position[i]=std::bit_cast<float>(impl_->state.words[44+i]);scale[i]=std::bit_cast<float>(impl_->state.words[47+i]);current[i]=std::bit_cast<float>(impl_->state.words[50+i]);}
    if(additive)for(unsigned i=0;i<3;++i)rotation[i]+=current[i];
    SetTransform(position,rotation,scale);
}
bool EffectDialog::HasTasks() const{return impl_->state.words[2]!=0;}
bool EffectDialog::Prepared() const{return (impl_->state.words[20]&0xff)!=0;}
bool EffectDialog::Waiting() const{return (impl_->state.words[20]&0xff00)!=0;}
std::size_t EffectDialog::QueuedObjects() const{return static_cast<std::size_t>(std::count_if(impl_->queued.begin(),impl_->queued.end(),[](auto id){return id!=0;}));}
bool EffectDialog::Queued(std::size_t i)const{return impl_->queued.at(i);}
bool EffectDialog::ShadowQueued(std::size_t object,std::size_t child)const{return impl_->shadow_queued.contains({object,child});}
const EffectMatrix& EffectDialog::WorldTransform() const{return impl_->world;}
const EffectSequence& EffectDialog::Sequence() const{return impl_->sequence;}
std::uint32_t EffectDialog::RuntimeWord(std::uint32_t offset)const{
    Require(offset==8||offset==12||offset==172,"unsupported nested Dialog word read");
    return impl_->state.words[offset/4];
}
std::uint8_t EffectDialog::RuntimeByte(std::uint32_t offset)const{
    Require(offset==4||(offset>=80&&offset<=83)||offset==88,"unsupported nested Dialog byte read");
    return static_cast<std::uint8_t>(impl_->state.words[offset/4]>>(8*(offset%4)));
}
void EffectDialog::SetRuntimeWord(std::uint32_t offset,std::uint32_t value){
    Require(offset==12&&value==kOwner,"unsupported nested Dialog owner write");impl_->state.words[3]=value;
}
void EffectDialog::SetRuntimeByte(std::uint32_t offset,std::uint8_t value){
    (void)RuntimeByte(offset);const auto shift=8*(offset%4);auto& word=impl_->state.words[offset/4];
    word=(word&~(0xffu<<shift))|(std::uint32_t(value)<<shift);
    if(offset==83)impl_->distance_clip=value!=0;
}
std::uint64_t EffectDialog::RuntimeIdentity()const{return impl_->identity;}
std::optional<std::uint32_t> EffectDialog::RuntimeId()const{return impl_->runtime_id;}
void EffectDialog::SetRuntimeId(std::optional<std::uint32_t> id){impl_->runtime_id=id;}
void EffectDialog::BindMessageSender(MessageSender send){
    Require(bool(send),"Dialog message receiver is not bound");impl_->message_sender=std::move(send);
    impl_->sequence.BindMessages([s=impl_.get()](std::uint32_t,std::string_view key,std::int32_t fallback){
        Require(key=="ID","unsupported Dialog message attribute");return s->runtime_id?std::bit_cast<std::int32_t>(*s->runtime_id):fallback;
    },[s=impl_.get()](std::uint32_t owner,std::int32_t id,std::string_view text){s->CheckOwner(owner);s->message_sender(owner,id,text);});
}

bool EffectDialog::RenderAllowed(std::size_t index,Point3 camera,float radius) const{
    const auto& sequence=impl_->sequence;
    if(sequence.IsDummy(index)||sequence.Sound(index))return false;
    return RenderAllowedTransform(sequence.ObjectTransform(index),camera,radius);
}
bool EffectDialog::RenderAllowedTransform(const EffectMatrix& matrix,Point3 camera,float radius) const{
    if(!impl_->distance_clip)return true;
    Require(std::isfinite(radius) && radius>=0,"invalid effect distance radius");
    for(float value:camera)Require(std::isfinite(value),"invalid effect camera position");
    struct Proximity final:pal4::IEffectProximityRuntime {
        Point3 camera;float squared;
        Proximity(Point3 p,float r):camera(p),squared(r*r){}
        std::uint8_t ReadByte(unsigned a) override{Require(a==0x1004,"invalid effect gate byte");return 1;}
        unsigned ReadWord(unsigned a) override{Require(a==0x2004,"invalid effect camera frame");return 0x3000;}
        float ReadFloat(unsigned a) override{Require(a==0x1008,"invalid effect radius field");return squared;}
        pal4::EffectPosition ObjectPosition(unsigned h) override{Require(h==0x3000,"invalid effect frame token");return {camera[0],camera[1],camera[2]};}
    } runtime(camera,radius);
    return pal4::EffectSystemCallbacks::ValidateObjectTransform(0x1000,0x2000,{matrix[12],matrix[13],matrix[14]},runtime);
}
}
