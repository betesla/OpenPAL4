#include "core/effects/effect_sequence.h"
#include "core/effects/effect_nested.h"
#include "core/base/frame_profile.h"
#include "core/effects/effect_system_factory_registry.h"
#include "core/scene/clump_object_config.h"
#include "core/effects/effect_sequence_anim.h"
#include "core/effects/effect_clump.h"
#include "core/effects/effect_thunder.h"
#include "core/effects/effect_particle_message.h"
#include "core/effects/effect_rump_shadow.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>
namespace pal4::portable {
namespace {
void Require(bool v,const char* message){if(!v)throw std::logic_error(message);}
bool LoadDummyClump(const BinaryXmlNode& node){
    struct Config final:pal4::ClumpObjectConfigRuntimeStub {
        const BinaryXmlNode& node;explicit Config(const BinaryXmlNode& n):node(n){}
        std::int32_t GetInt(unsigned,std::string_view key,std::int32_t fallback) override {
            const auto* a=node.FindAttribute(key);return a?std::bit_cast<std::int32_t>(a->ToInt(std::bit_cast<unsigned>(fallback))):fallback;
        }
        unsigned CreateManager(unsigned) override{throw std::logic_error("non-dummy effect ClumpObject is not bound");}
    } config(node);
    pal4::ClumpObjectState state{};
    Require(pal4::ClumpObject::LoadConfiguration(state,1,config)!=0,"effect dummy configuration failed");
    return ((state.words[1]>>8)&255)!=0;
}
}
struct EffectSequence::Impl {
    struct ParticleRotation final:EffectRotationTarget {
        EffectParticle& particle;
        explicit ParticleRotation(EffectParticle& p):particle(p){}
        std::array<float,3> Rotation()const override{return particle.Rotation();}
        void SetRotation(std::array<float,3> v,bool relative)override{particle.SetRotation(v,relative);}
        std::uint32_t TaskFacet(std::uint32_t owner,std::string_view task)const override{return particle.RotationTaskFacet(owner,task);}
    };
    struct BillboardRotation final:EffectRotationTarget {
        EffectBillboard& billboard;
        explicit BillboardRotation(EffectBillboard& b):billboard(b){}
        std::array<float,3> Rotation()const override{return billboard.Rotation();}
        void SetRotation(std::array<float,3> v,bool relative)override{billboard.SetRotation(v,relative);}
        std::uint32_t TaskFacet(std::uint32_t owner,std::string_view task)const override{return billboard.TaskFacet(owner,task);}
    };
    template<class T> struct ObjectRevolution final:EffectRevolutionTarget {
        T& object;
        explicit ObjectRevolution(T& target):object(target){}
        std::uint32_t TaskFacet(std::uint32_t owner,std::string_view task)const override{return object.TaskFacet(owner,task);}
        bool CameraInheritsCurrent(std::uint32_t)override{throw std::logic_error("effect object has no camera facet");}
        bool CameraHasLockedLookAt(std::uint32_t)override{throw std::logic_error("effect object has no camera facet");}
        void ReadCameraTarget(std::uint32_t,std::array<float,3>&)override{throw std::logic_error("effect object has no camera facet");}
        void ApplyRevolution(std::uint32_t,const std::array<float,3>& origin,const std::array<float,6>& motion)override{object.ApplyRevolution(origin,motion);}
    };
    struct Object {
        std::string name;
        bool dummy{};
        std::unique_ptr<EffectParticle> particle;
        std::unique_ptr<EffectParticleMessageTarget> particle_message;
        std::unique_ptr<EffectCylinderMessageTarget> cylinder_message;
        std::unique_ptr<EffectStripMessageTarget> strip_message;
        std::unique_ptr<EffectBillboardMessageTarget> billboard_message;
        std::unique_ptr<ParticleRotation> particle_rotation;
        std::unique_ptr<EffectCylinder> cylinder;
        std::unique_ptr<EffectThunder> thunder;
        std::unique_ptr<EffectStrip> strip;
        std::vector<std::unique_ptr<EffectRumpShadow>> shadows;
        std::unique_ptr<EffectDynamicStrip> dynamic_strip;
        std::unique_ptr<EffectBillboard> billboard;
        std::unique_ptr<BillboardRotation> billboard_rotation;
        std::unique_ptr<EffectSequenceAnim> sequence_anim;
        std::unique_ptr<EffectSequenceAnimMessageTarget> sequence_message;
        std::unique_ptr<EffectClumpMessageTarget> clump_message;
        std::unique_ptr<EffectClump> clump;
        std::unique_ptr<EffectSound> sound;
        std::unique_ptr<EffectNested> nested;
        std::unique_ptr<EffectRevolutionTarget> revolution;
        std::unique_ptr<IEffectCameraObjectHost> camera_host;
        std::unique_ptr<EffectCameraObject> camera;
        std::unique_ptr<EffectCameraMessageTarget> camera_message;
        std::array<float,16> camera_transform{};
        EffectVisualTarget& Target(){if(particle)return *particle;if(cylinder)return *cylinder;if(thunder)return *thunder;if(billboard)return *billboard;if(sequence_anim)return *sequence_anim;if(clump)return *clump;if(dynamic_strip)return *dynamic_strip;Require(bool(strip),"effect object has been released");return *strip;}
    };
    EffectRangeRandom* ranges;pal4::INativeEffectSound* audio;EffectPlan plan;ParticleRandom& random;EffectTextures& textures;ParticleCounts& particle_counts;EffectObjectCounts& cylinder_counts;std::vector<Object> objects;
    std::function<std::array<float,16>()> dialog_local;
    std::function<std::uint8_t(std::uint32_t)> parent_bytes;
    std::function<std::int32_t(std::uint32_t,std::string_view,std::int32_t)> id_reader;
    std::function<void(std::uint32_t,std::int32_t,std::string_view)> message_sender;
    IEffectCameraObjectHostFactory* camera_hosts{};
    std::optional<RenderCamera> scene_camera;
    IEffectCameraObjectHostFactory::DialogContext camera_context{};
    EffectTaskClock task_clock;
    std::function<void(std::size_t,bool)> parent_queue;
    std::function<void(std::size_t,std::size_t,bool)> shadow_queue;
    IEffectCameraObjectHost::LiveTargetReader live_target_reader;
    IEffectCameraObjectHost::LiveTargetReader stored_target_reader;
    void BindCameraContext(std::size_t index) {
        if(auto& host=objects.at(index).camera_host){
            if(parent_bytes)host->BindParentBytes(parent_bytes);
            if(parent_queue)host->BindParentQueue([set=parent_queue,index](bool queued){set(index,queued);});
            if(live_target_reader)host->BindLiveTargetReader(live_target_reader);
            if(stored_target_reader)host->BindStoredTargetReader(stored_target_reader);
        }
    }
    std::unique_ptr<EffectTasks> tasks; // 先销毁借用对象的任务，再销毁实际对象。
    std::optional<EffectTaskReport> last_tasks;
    float seconds{};unsigned frames{},runs{};bool stopped{};
    Impl(EffectPlan source,EffectTextures& t,ParticleRandom& rng,ParticleCounts& pc,EffectObjectCounts& cc,pal4::INativeEffectSound* a,EffectRangeRandom* range,IEffectCameraObjectHostFactory* cameras,IEffectCameraObjectHostFactory::DialogContext context,EffectTaskClock clock,ObjectCreation creation):ranges(range),audio(a),plan(std::move(source)),random(rng),textures(t),particle_counts(pc),cylinder_counts(cc),camera_hosts(cameras),camera_context(context),task_clock(std::move(clock)){
        Require(!plan.object_ids.empty() && plan.object_ids.size()<=1024,"effect object count limit");
        Require(plan.task_ids.size()==plan.task_parameters.size(),"effect task/object reference count mismatch");
        // 原激活链遍历ObjectList，不遍历模板字典。未支持但未引用的模板可留在只读文档中。
        // A Dialog samples CameraStart before ActivateEffects resolves the
        // records. Creating particles earlier would seed the CRT before that
        // draw and shift every subsequent emission by one random number.
        objects.resize(plan.object_ids.size());
        for(std::size_t i=0;i<objects.size();++i){
            objects[i].name=plan.object_ids[i];
            if(creation==ObjectCreation::Immediate)Create(i);
        }
    }
    void Create(std::size_t i){
            auto& object=objects.at(i);if(object.particle || object.cylinder || object.thunder || object.strip || object.dynamic_strip || object.billboard || object.sequence_anim || object.clump || object.sound || object.nested || object.camera || object.dummy)return;const auto& id=object.name;
            const auto found=plan.templates.find(id);Require(found!=plan.templates.end(),"referenced effect template is missing");
            const auto& node=found->second;const auto* attribute=node.FindAttribute("Attr_Class_Name");
            const auto* name=attribute?std::get_if<std::string>(&attribute->value):nullptr;Require(name!=nullptr,"effect template class is missing");
            const auto& factories=pal4::EffectSystemFactoryRegistry::kFactories;
            const auto factory=std::find_if(factories.begin(),factories.end(),[&](const auto& f){return f.name==*name;});
            Require(factory!=factories.end(),"effect class is not registered");
            if(factory->creator==0x63e490){object.particle=std::make_unique<EffectParticle>(node,textures,random,particle_counts);object.revolution=std::make_unique<ObjectRevolution<EffectParticle>>(*object.particle);object.particle_rotation=std::make_unique<ParticleRotation>(*object.particle);object.particle_message=std::make_unique<EffectParticleMessageTarget>(*object.particle);}
            else if(factory->creator==0x63e2b0){object.cylinder=std::make_unique<EffectCylinder>(node,textures,cylinder_counts);object.cylinder_message=std::make_unique<EffectCylinderMessageTarget>(*object.cylinder);}
            else if(*name=="ThunderObject")object.thunder=std::make_unique<EffectThunder>(node,textures,random,cylinder_counts);
            else if(factory->creator==0x63e310){object.strip=std::make_unique<EffectStrip>(node,textures,cylinder_counts);object.strip_message=std::make_unique<EffectStripMessageTarget>(*object.strip);object.revolution=std::make_unique<ObjectRevolution<EffectStrip>>(*object.strip);}
            else if(*name=="DynamicStripObject"){object.dynamic_strip=std::make_unique<EffectDynamicStrip>(node,textures,cylinder_counts);object.revolution=std::make_unique<ObjectRevolution<EffectDynamicStrip>>(*object.dynamic_strip);}
            else if(factory->creator==0x63e3d0){object.billboard=std::make_unique<EffectBillboard>(node,textures,cylinder_counts);object.billboard_rotation=std::make_unique<BillboardRotation>(*object.billboard);object.billboard_message=std::make_unique<EffectBillboardMessageTarget>(*object.billboard);}
            else if(*name=="SequnceAnimObject"){
                object.sequence_anim=std::make_unique<EffectSequenceAnim>(node,textures,cylinder_counts);
                object.sequence_message=std::make_unique<EffectSequenceAnimMessageTarget>(*object.sequence_anim);
            }
            else if(factory->creator==0x63e250){object.sound=std::make_unique<EffectSound>(node,cylinder_counts.cylinders,audio);++cylinder_counts.created;}
            else if(*name=="EffectObject"){object.nested=std::make_unique<EffectNested>(node,textures,random,particle_counts,cylinder_counts,plan.distance_clip,audio,ranges,camera_hosts,camera_context,task_clock);object.revolution=std::make_unique<ObjectRevolution<EffectNested>>(*object.nested);}
            else if(*name=="CameraObject"){
                Require(camera_hosts!=nullptr,"portable effect CameraObject host factory is not bound");
                object.camera_host=camera_hosts->CreateForDialog(camera_context,i,id,node);
                Require(object.camera_host!=nullptr,"portable effect CameraObject host factory returned null");
                object.camera=std::make_unique<EffectCameraObject>(node,*object.camera_host);
                object.camera_message=std::make_unique<EffectCameraMessageTarget>(*object.camera);
            }
            else if(*name=="ClumpObject"){
                const auto* dummy=node.FindAttribute("Attr_Dumy");
                if(dummy&&std::bit_cast<std::int32_t>(dummy->ToInt(0))>0)object.dummy=LoadDummyClump(node);
                else{
                    try {
                        object.clump=std::make_unique<EffectClump>(node,textures,cylinder_counts);
                    } catch (const MissingClumpModel&) {
                        // Retail ships display-only placeholders with no DFF
                        // (H_215..218). Never discard other tasks or objects.
                        if (plan.object_ids.size()!=1 || plan.task_parameters.size()!=1) throw;
                        const auto* attr=plan.task_parameters.front().FindAttribute("Attr_Class_Name");
                        const auto* task=attr?std::get_if<std::string>(&attr->value):nullptr;
                        if (!task || *task!="ShowobjTask") throw;
                        object.dummy=true;
                        return;
                    }
                    object.revolution=std::make_unique<ObjectRevolution<EffectClump>>(*object.clump);
                    object.clump_message=std::make_unique<EffectClumpMessageTarget>(*object.clump);
                }
            }
            else throw std::logic_error("portable effect object factory is not bound: "+*name);
            if(object.nested&&parent_bytes)object.nested->BindParentBytes(parent_bytes);
            if(scene_camera){if(object.thunder)object.thunder->SetSceneCamera(*scene_camera);else if(object.particle)object.particle->SetSceneCamera(*scene_camera);else if(object.billboard)object.billboard->SetSceneCamera(*scene_camera);else if(object.sequence_anim)object.sequence_anim->SetSceneCamera(*scene_camera);else if(object.nested)object.nested->SetSceneCamera(*scene_camera);}
            BindCameraContext(i);
            if(object.thunder){
                if(live_target_reader)object.thunder->BindLiveTargetReader(live_target_reader);
                if(stored_target_reader)object.thunder->BindStoredTargetReader(stored_target_reader);
            }
            if(object.nested&&id_reader&&message_sender)object.nested->BindMessages(id_reader,message_sender);
            if(object.particle_message&&id_reader&&message_sender)object.particle_message->BindMessages(id_reader,message_sender);
            if(object.cylinder_message&&id_reader&&message_sender)object.cylinder_message->BindMessages(id_reader,message_sender);
            if(object.strip_message&&id_reader&&message_sender)object.strip_message->BindMessages(id_reader,message_sender);
            if(object.billboard_message&&id_reader&&message_sender)object.billboard_message->BindMessages(id_reader,message_sender);
            if(object.sequence_message&&id_reader&&message_sender)object.sequence_message->BindMessages(id_reader,message_sender);
            if(object.clump_message&&id_reader&&message_sender)object.clump_message->BindMessages(id_reader,message_sender);
            if(object.camera_message&&id_reader&&message_sender)object.camera_message->BindMessages(id_reader,message_sender);
    }
    void Begin(bool waiting){
        tasks.reset();
        for(auto& object:objects)object.shadows.clear();
        std::vector<EffectTaskBinding> bindings;bindings.reserve(plan.task_ids.size());
        for(std::size_t i=0;i<plan.task_ids.size();++i){const auto target=plan.task_ids[i];Require(target>=0 && static_cast<std::size_t>(target)<objects.size(),"effect task references an invalid object");auto& object=objects[static_cast<std::size_t>(target)];auto* camera=object.camera.get();auto* position=camera?static_cast<EffectPositionTarget*>(camera):object.nested?static_cast<EffectPositionTarget*>(object.nested.get()):object.clump?static_cast<EffectPositionTarget*>(object.clump.get()):object.sequence_anim?static_cast<EffectPositionTarget*>(object.sequence_anim.get()):object.dynamic_strip?static_cast<EffectPositionTarget*>(object.dynamic_strip.get()):object.strip?static_cast<EffectPositionTarget*>(object.strip.get()):object.cylinder?static_cast<EffectPositionTarget*>(object.cylinder.get()):object.particle?static_cast<EffectPositionTarget*>(object.particle.get()):object.billboard.get();auto* rotation=camera?static_cast<EffectRotationTarget*>(camera):object.clump?static_cast<EffectRotationTarget*>(object.clump.get()):object.nested?static_cast<EffectRotationTarget*>(object.nested.get()):object.sequence_anim?static_cast<EffectRotationTarget*>(object.sequence_anim.get()):object.particle_rotation?static_cast<EffectRotationTarget*>(object.particle_rotation.get()):object.billboard_rotation?static_cast<EffectRotationTarget*>(object.billboard_rotation.get()):object.dynamic_strip?static_cast<EffectRotationTarget*>(object.dynamic_strip.get()):object.strip?static_cast<EffectRotationTarget*>(object.strip.get()):object.cylinder.get();
            if(object.thunder){position=object.thunder.get();rotation=object.thunder.get();}
            const auto* task_attr=plan.task_parameters[i].FindAttribute("Attr_Class_Name");const auto* task=task_attr?std::get_if<std::string>(&task_attr->value):nullptr;
            EffectRumpShadow* task_shadow=nullptr;
            if(task && *task=="RumpShahdowTask"){
                Require(object.strip||object.billboard||object.clump||object.cylinder,"RumpShahdowTask requires a supported visual object");
                {
                    const auto pool=object.shadows.size();
                    std::unique_ptr<EffectRumpShadow> shadow;
                    const auto index=static_cast<std::size_t>(target);
                    const auto& config=plan.templates.at(object.name);
                    auto queue=[this,index,pool](auto child,bool active){
                        Require(bool(shadow_queue),"Dialog shadow queue is not bound");
                        shadow_queue(index,pool*1024u+child,active);
                    };
                    if(object.strip)shadow=std::make_unique<EffectRumpShadow>(*object.strip,config,textures,cylinder_counts,queue);
                    else if(object.cylinder)shadow=std::make_unique<EffectRumpShadow>(*object.cylinder,config,textures,cylinder_counts,queue);
                    else if(object.clump)shadow=std::make_unique<EffectRumpShadow>(*object.clump,config,textures,cylinder_counts,queue);
                    else shadow=std::make_unique<EffectRumpShadow>(*object.billboard,config,textures,cylinder_counts,queue);
                    if(scene_camera)shadow->SetSceneCamera(*scene_camera);
                    task_shadow=shadow.get();
                    object.shadows.push_back(std::move(shadow));
                }
            }
            if(task && *task=="RotateTask" && !rotation && !object.dummy){const auto& node=plan.templates.at(object.name);throw std::logic_error("RotateTask target rotation facet is not bound: "+object.name+" ("+node.name+")");}
            auto* revolution=camera?static_cast<EffectRevolutionTarget*>(camera):object.revolution.get();
            if(task && *task=="RevoluteTask" && !revolution){const auto& node=plan.templates.at(object.name);const auto* attr=node.FindAttribute("Attr_Class_Name");const auto* name=attr?std::get_if<std::string>(&attr->value):nullptr;throw std::logic_error("RevoluteTask target is not bound: object="+object.name+" class="+(name?*name:std::string("<unknown>")));}
            EffectNestedTarget* message_target=object.nested.get();
            if(task && (*task=="MessageTask" || *task=="SlowMotionTask") && !message_target){
                if(object.strip_message)message_target=object.strip_message.get();
                else if(object.cylinder_message)message_target=object.cylinder_message.get();
                else if(object.billboard_message)message_target=object.billboard_message.get();
                else if(object.sequence_message)message_target=object.sequence_message.get();
                else if(object.clump_message)message_target=object.clump_message.get();
                else if(object.camera_message)message_target=object.camera_message.get();
                else message_target=object.particle_message.get();
            }
            if(task && (*task=="MessageTask" || *task=="SlowMotionTask") && !message_target){
                const auto& node=plan.templates.at(object.name);
                const auto* class_attr=node.FindAttribute("Attr_Class_Name");
                const auto* object_class=class_attr?std::get_if<std::string>(&class_attr->value):nullptr;
                throw std::logic_error("MessageTask target is not bound: owner="+std::to_string(i+1)+" object="+object.name+" class="+(object_class?*object_class:std::string("<unknown>")));
            }
            // The plan is immutable after construction. Tasks are destroyed
            // before both the plan and the objects they are bound to.
            bindings.push_back({{},object.dummy||object.sound||object.nested||camera?nullptr:&object.Target(),object.dummy,object.sound.get(),position,rotation,message_target,camera,revolution,task_shadow,dialog_local,
                [receiver=camera_context.scale_receiver](std::int32_t id,float scale){
                    Require(receiver && bool(*receiver),"SlowMotionTask receiver is not bound");
                    (*receiver)(id,scale);
                },&plan.task_parameters[i]});}
        tasks=std::make_unique<EffectTasks>(std::move(bindings),[this]{return random.Next15();},waiting,[this](float a,float b){Require(ranges!=nullptr,"original effect range random is not bound");return ranges->NextRange(a,b);},task_clock?[clock=task_clock]{return (*clock)();}:std::function<std::uint32_t()>{});seconds=0;frames=0;stopped=false;++runs;
    }
};
EffectSequence::EffectSequence(const EffectDocument& d,EffectTextures& t,ParticleRandom& r,ParticleCounts& pc,EffectObjectCounts& cc,bool start,pal4::INativeEffectSound* audio,EffectRangeRandom* ranges,IEffectCameraObjectHostFactory* camera_hosts,EffectTaskClock task_clock):EffectSequence(ReadEffectPlan(d),t,r,pc,cc,start,audio,ranges,camera_hosts,{},std::move(task_clock)){}
EffectSequence::EffectSequence(EffectPlan p,EffectTextures& t,ParticleRandom& r,ParticleCounts& pc,EffectObjectCounts& cc,bool start,pal4::INativeEffectSound* audio,EffectRangeRandom* ranges,IEffectCameraObjectHostFactory* camera_hosts,IEffectCameraObjectHostFactory::DialogContext context,EffectTaskClock task_clock,ObjectCreation creation):impl_(std::make_unique<Impl>(std::move(p),t,r,pc,cc,audio,ranges,camera_hosts,context,std::move(task_clock),start?ObjectCreation::Immediate:creation)){if(start)Restart();}
EffectSequence::~EffectSequence()=default;
void EffectSequence::Advance(float elapsed){Require(std::isfinite(elapsed) && elapsed>=0,"invalid effect sequence delta");if(impl_->stopped || TasksFinished())return;AdvanceTasks(elapsed);AdvanceObjects(elapsed);}
void EffectSequence::Restart(){for(std::size_t i=0;i<ObjectCount();++i){Require(ResetObject(i),"effect object reset failed");PreRenderObject(i);}BeginTasks(true);}
void EffectSequence::Stop(){ClearTasks();for(std::size_t i=0;i<ObjectCount();++i)HideObject(i);impl_->stopped=true;}
void EffectSequence::BeginTasks(bool waiting){impl_->Begin(waiting);}
void EffectSequence::BeginWaiting(){Require(HasTasks(),"effect task container is missing");impl_->tasks->BeginWaiting();}
void EffectSequence::AdvanceTasks(float elapsed){Require(HasTasks() && std::isfinite(elapsed) && elapsed>=0,"invalid effect task frame");impl_->tasks->Advance(elapsed);impl_->seconds+=elapsed;++impl_->frames;}
void EffectSequence::AdvanceObjects(double elapsed){Require(std::isfinite(elapsed) && elapsed>=0,"invalid effect object frame");for(std::size_t i=0;i<ObjectCount();++i)if(HasObject(i))AdvanceObject(i,elapsed);AdvanceShadowChildren(elapsed);}
void EffectSequence::AdvanceShadowChildren(double elapsed){Require(std::isfinite(elapsed) && elapsed>=0,"invalid shadow object frame");for(auto& object:impl_->objects)for(auto& shadow:object.shadows)shadow->AdvanceChildren(elapsed);}
void EffectSequence::AdvanceObject(std::size_t i,double elapsed){
    Require(HasObject(i) && std::isfinite(elapsed) && elapsed>=0,"invalid effect object frame");
    auto& o=impl_->objects.at(i);if(o.dummy)return;
    // One event per object update, never one per particle. Keep labels static
    // so the independent status thread can safely report a stalled stage.
    if(o.particle){profile::Scope timing("effects.object.particle");o.particle->Advance(elapsed);}
    else if(o.cylinder){profile::Scope timing("effects.object.cylinder");o.cylinder->Advance(elapsed);}
    else if(o.thunder){profile::Scope timing("effects.object.thunder");o.thunder->Advance(elapsed);}
    else if(o.strip){profile::Scope timing("effects.object.strip");o.strip->Advance(elapsed);}
    else if(o.dynamic_strip){profile::Scope timing("effects.object.dynamic_strip");o.dynamic_strip->Advance(elapsed);}
    else if(o.billboard){profile::Scope timing("effects.object.billboard");o.billboard->Advance(elapsed);}
    else if(o.sequence_anim){profile::Scope timing("effects.object.sequence_anim");o.sequence_anim->Advance(elapsed);}
    else if(o.clump){profile::Scope timing("effects.object.clump");o.clump->Advance(elapsed);}
    else if(o.sound){profile::Scope timing("effects.object.sound");o.sound->Advance(elapsed);}
    else if(o.camera){profile::Scope timing("effects.object.camera");o.camera->Advance();}
    else {profile::Scope timing("effects.object.nested");o.nested->Advance(elapsed);}
}
EffectDialog* EffectSequence::AdvanceNestedTasks(std::size_t index,double elapsed){
    profile::Scope timing("effects.object.nested");
    auto& branch=impl_->objects.at(index).nested;
    Require(bool(branch),"not a nested effect branch");
    return branch->AdvanceTasks(elapsed);
}
void EffectSequence::SetSceneCamera(const RenderCamera& c){
    impl_->scene_camera=c;
    for(auto& o:impl_->objects){
        if(o.thunder)o.thunder->SetSceneCamera(c);
        else if(o.particle)o.particle->SetSceneCamera(c);
        else if(o.billboard)o.billboard->SetSceneCamera(c);
        else if(o.sequence_anim)o.sequence_anim->SetSceneCamera(c);
        else if(o.nested)o.nested->SetSceneCamera(c);
        for(auto& shadow:o.shadows)shadow->SetSceneCamera(c);
    }
}
void EffectSequence::BindDialogLocalTransform(std::function<std::array<float,16>()> read){impl_->dialog_local=std::move(read);}
void EffectSequence::BindParentBytes(std::function<std::uint8_t(std::uint32_t)> read){
    Require(bool(read),"effect parent flags reader is not bound");
    impl_->parent_bytes=std::move(read);
    for(auto& object:impl_->objects){
        if(object.nested)object.nested->BindParentBytes(impl_->parent_bytes);
        if(object.camera_host)object.camera_host->BindParentBytes(impl_->parent_bytes);
    }
}
void EffectSequence::BindParentQueue(std::function<void(std::size_t,bool)> set){
    Require(bool(set),"effect parent queue is not bound");
    impl_->parent_queue=std::move(set);
    for(std::size_t i=0;i<impl_->objects.size();++i)
        if(auto& host=impl_->objects[i].camera_host)
            host->BindParentQueue([set=impl_->parent_queue,i](bool queued){set(i,queued);});
}
void EffectSequence::BindLiveTargetReader(IEffectCameraObjectHost::LiveTargetReader read){
    impl_->live_target_reader=std::move(read);
    for(auto& object:impl_->objects){
        if(object.camera_host)object.camera_host->BindLiveTargetReader(impl_->live_target_reader);
        if(object.thunder)object.thunder->BindLiveTargetReader(impl_->live_target_reader);
    }
}
void EffectSequence::BindStoredTargetReader(IEffectCameraObjectHost::LiveTargetReader read){
    impl_->stored_target_reader=std::move(read);
    for(auto& object:impl_->objects){
        if(object.camera_host)object.camera_host->BindStoredTargetReader(impl_->stored_target_reader);
        if(object.thunder)object.thunder->BindStoredTargetReader(impl_->stored_target_reader);
    }
}
void EffectSequence::BindMessages(std::function<std::int32_t(std::uint32_t,std::string_view,std::int32_t)> read,std::function<void(std::uint32_t,std::int32_t,std::string_view)> send){Require(bool(read)&&bool(send),"effect message owner is not bound");impl_->id_reader=std::move(read);impl_->message_sender=std::move(send);for(auto& o:impl_->objects){if(o.nested)o.nested->BindMessages(impl_->id_reader,impl_->message_sender);if(o.particle_message)o.particle_message->BindMessages(impl_->id_reader,impl_->message_sender);if(o.cylinder_message)o.cylinder_message->BindMessages(impl_->id_reader,impl_->message_sender);if(o.strip_message)o.strip_message->BindMessages(impl_->id_reader,impl_->message_sender);if(o.billboard_message)o.billboard_message->BindMessages(impl_->id_reader,impl_->message_sender);if(o.sequence_message)o.sequence_message->BindMessages(impl_->id_reader,impl_->message_sender);if(o.clump_message)o.clump_message->BindMessages(impl_->id_reader,impl_->message_sender);if(o.camera_message)o.camera_message->BindMessages(impl_->id_reader,impl_->message_sender);}}
const EffectNested* EffectSequence::Nested(std::size_t i)const{return impl_->objects.at(i).nested.get();}
const EffectSound* EffectSequence::Sound(std::size_t i)const{return impl_->objects.at(i).sound.get();}
const EffectBillboard* EffectSequence::Billboard(std::size_t i)const{return impl_->objects.at(i).billboard.get();}
const EffectSequenceAnim* EffectSequence::SequenceAnim(std::size_t i)const{return impl_->objects.at(i).sequence_anim.get();}
const EffectClump* EffectSequence::Clump(std::size_t i)const{return impl_->objects.at(i).clump.get();}
void EffectSequence::EnsureObject(std::size_t i){impl_->Create(i);}
void EffectSequence::ReleaseObject(std::size_t i){Require(!HasTasks(),"destroy effect tasks before releasing their target");auto& o=impl_->objects.at(i);o.camera_message.reset();if(o.camera)o.camera->Retire();o.camera.reset();o.camera_host.reset();o.particle_rotation.reset();o.particle_message.reset();o.particle.reset();o.cylinder_message.reset();o.shadows.clear();o.cylinder.reset();o.thunder.reset();o.revolution.reset();o.strip_message.reset();o.strip.reset();o.dynamic_strip.reset();o.billboard_rotation.reset();o.billboard_message.reset();o.billboard.reset();o.sequence_message.reset();o.sequence_anim.reset();o.clump_message.reset();o.clump.reset();o.sound.reset();o.nested.reset();o.dummy=false;}
bool EffectSequence::HasObject(std::size_t i) const{const auto& o=impl_->objects.at(i);return bool(o.particle)||bool(o.cylinder)||bool(o.thunder)||bool(o.strip)||bool(o.dynamic_strip)||bool(o.billboard)||bool(o.sequence_anim)||bool(o.clump)||bool(o.sound)||bool(o.nested)||bool(o.camera)||o.dummy;}
void EffectSequence::ClearTasks(){if(impl_->tasks)impl_->tasks->Stop();}
void EffectSequence::DestroyTasks(){
    if(!impl_->tasks)return;
    if(!impl_->last_tasks)impl_->last_tasks.emplace();
    impl_->tasks->CaptureReport(*impl_->last_tasks);
    impl_->tasks.reset();
}
bool EffectSequence::HasTasks() const{return bool(impl_->tasks);}
bool EffectSequence::TasksFinished() const{return !impl_->tasks || impl_->tasks->Finished();}
bool EffectSequence::ResetObject(std::size_t i){Require(HasObject(i),"effect object has been released");auto& o=impl_->objects.at(i);if(o.dummy)return true;if(o.nested)return o.nested->Reset();if(o.camera)return o.camera->Reset();if(o.particle)o.particle->Reset();else if(o.cylinder)o.cylinder->Reset();else if(o.thunder)o.thunder->Reset();else if(o.strip)o.strip->Reset();else if(o.dynamic_strip)o.dynamic_strip->Reset();else if(o.billboard)o.billboard->Reset();else if(o.sequence_anim)o.sequence_anim->Reset();else if(o.clump)o.clump->Reset();else o.sound->Reset();return true;}
void EffectSequence::PreRenderObject(std::size_t i){if(auto* p=impl_->objects.at(i).particle.get())p->PreRender();}
void EffectSequence::SetObjectMode(std::size_t i,bool mode){Require(HasObject(i),"effect object has been released");auto& o=impl_->objects.at(i);if(o.dummy)return;if(o.camera)o.camera->SetMode(mode);else if(o.particle)o.particle->SetTimedMode(mode);else if(o.cylinder)o.cylinder->SetTimedMode(mode);else if(o.thunder)o.thunder->SetTimedMode(mode);else if(o.strip)o.strip->SetTimedMode(mode);else if(o.dynamic_strip)o.dynamic_strip->SetTimedMode(mode);else if(o.billboard)o.billboard->SetTimedMode(mode);else if(o.sequence_anim)o.sequence_anim->SetTimedMode(mode);else if(o.clump)o.clump->SetTimedMode(mode);else if(o.sound)o.sound->SetTimedMode(mode);else o.nested->SetTimedMode(mode);}
void EffectSequence::HideObject(std::size_t i){auto& o=impl_->objects.at(i);if(o.sound)o.sound->StopSound();else if(o.nested)o.nested->ClearPlayback();else if(o.camera)o.camera->StopCamera();else if(!o.dummy)o.Target().Show(false);}
bool EffectSequence::IsDummy(std::size_t i) const{return impl_->objects.at(i).dummy;}
double EffectSequence::ObjectDuration(std::size_t i) const{Require(HasObject(i),"effect object has been released");const auto& o=impl_->objects.at(i);if(o.dummy||o.camera)return 0;if(o.nested)return o.nested->Duration();return o.particle?o.particle->Duration():o.cylinder?o.cylinder->Duration():o.thunder?o.thunder->Duration():o.strip?o.strip->Duration():o.dynamic_strip?o.dynamic_strip->Duration():o.billboard?o.billboard->Duration():o.sequence_anim?o.sequence_anim->Duration():o.clump?o.clump->Duration():o.sound->Duration();}
void EffectSequence::SetObjectParentTransform(std::size_t i,const std::array<float,16>& matrix){Require(HasObject(i),"effect object has been released");auto& o=impl_->objects.at(i);if(o.dummy)return;if(o.camera)o.camera->SetParentTransform(matrix);else if(o.particle)o.particle->SetParentTransform(matrix);else if(o.cylinder)o.cylinder->SetParentTransform(matrix);else if(o.thunder)o.thunder->SetParentTransform(matrix);else if(o.strip)o.strip->SetParentTransform(matrix);else if(o.dynamic_strip)o.dynamic_strip->SetParentTransform(matrix);else if(o.billboard)o.billboard->SetParentTransform(matrix);else if(o.sequence_anim)o.sequence_anim->SetParentTransform(matrix);else if(o.clump)o.clump->SetParentTransform(matrix);else if(o.sound)o.sound->SetParentTransform(matrix);else o.nested->SetParentTransform(matrix);}
float EffectSequence::TaskSeconds() const{return impl_->seconds;}
unsigned EffectSequence::TaskEpoch() const{return impl_->runs;}
std::size_t EffectSequence::ObjectCount() const{return impl_->objects.size();}
std::string_view EffectSequence::ObjectName(std::size_t i) const{return impl_->objects.at(i).name;}
const EffectParticle* EffectSequence::Particle(std::size_t i) const{return impl_->objects.at(i).particle.get();}
const EffectCylinder* EffectSequence::Cylinder(std::size_t i) const{return impl_->objects.at(i).cylinder.get();}
const EffectThunder* EffectSequence::Thunder(std::size_t i) const{return impl_->objects.at(i).thunder.get();}
const EffectStrip* EffectSequence::Strip(std::size_t i)const{return impl_->objects.at(i).strip.get();}
const EffectRumpShadow* EffectSequence::Shadow(std::size_t i)const{const auto& pools=impl_->objects.at(i).shadows;return pools.empty()?nullptr:pools.front().get();}
std::size_t EffectSequence::ShadowCount(std::size_t i)const{return impl_->objects.at(i).shadows.size();}
const EffectRumpShadow* EffectSequence::ShadowAt(std::size_t i,std::size_t pool)const{return impl_->objects.at(i).shadows.at(pool).get();}
void EffectSequence::BindShadowQueue(std::function<void(std::size_t,std::size_t,bool)> queue){Require(bool(queue) && !impl_->shadow_queue,"invalid Dialog shadow queue");impl_->shadow_queue=std::move(queue);}
const EffectDynamicStrip* EffectSequence::DynamicStrip(std::size_t i)const{return impl_->objects.at(i).dynamic_strip.get();}
const EffectCameraObject* EffectSequence::Camera(std::size_t i)const{return impl_->objects.at(i).camera.get();}
const std::array<float,16>& EffectSequence::ObjectTransform(std::size_t i)const{auto& o=impl_->objects.at(i);if(o.particle)return o.particle->Transform();if(o.cylinder)return o.cylinder->Transform();if(o.thunder)return o.thunder->Transform();if(o.billboard)return o.billboard->Transform();if(o.sequence_anim)return o.sequence_anim->Transform();if(o.clump)return o.clump->Transform();if(o.dynamic_strip)return o.dynamic_strip->Transform();if(o.sound)return o.sound->Transform();if(o.nested)return o.nested->Transform();if(o.camera){o.camera_transform=o.camera->Transform();return o.camera_transform;}Require(bool(o.strip),"effect object has no transform");return o.strip->Transform();}
void EffectSequence::WriteReport(std::ostream& out,bool include_particles) const{
    const auto& s=*impl_;out<<std::setprecision(9)<<"{\"seconds\":"<<s.seconds<<",\"frames\":"<<s.frames<<",\"runs\":"<<s.runs<<",\"stopped\":"<<(s.stopped?"true":"false")<<",\"scheduler\":";
    if(s.tasks)s.tasks->WriteReport(out);
    else if(!s.last_tasks)out<<"{\"finished\":true,\"tasks\":[]}";
    else {std::ostringstream report;s.last_tasks->WriteReport(report);out<<report.str();}
    out<<",\"objects\":[";
    for(std::size_t i=0;i<s.objects.size();++i){if(i)out<<',';const auto& o=s.objects[i];out<<"{\"name\":"<<std::quoted(o.name)<<",\"state\":";if(o.particle)o.particle->WriteReport(out,include_particles);else if(o.cylinder)o.cylinder->WriteReport(out);else if(o.thunder)o.thunder->WriteReport(out);else if(o.strip)o.strip->WriteReport(out);else if(o.dynamic_strip)o.dynamic_strip->WriteReport(out);else if(o.billboard)o.billboard->WriteReport(out);else if(o.sequence_anim)o.sequence_anim->WriteReport(out);else if(o.clump)o.clump->WriteReport(out);else if(o.sound)o.sound->WriteReport(out);else if(o.nested)o.nested->WriteReport(out,include_particles);else if(o.camera){const auto position=o.camera->Position(),rotation=o.camera->Rotation();out<<"{\"class\":\"CameraObject\",\"ready\":"<<(o.camera->Ready()?"true":"false")<<",\"inherit_current\":"<<(o.camera->InheritCurrent()?"true":"false")<<",\"source_frame\":"<<o.camera->SourceFrame()<<",\"position\":["<<position[0]<<','<<position[1]<<','<<position[2]<<"],\"rotation\":["<<rotation[0]<<','<<rotation[1]<<','<<rotation[2]<<"]}";}else if(o.dummy)out<<"{\"dummy\":true}";else out<<"null";out<<'}';}out<<"]}";
}
}
