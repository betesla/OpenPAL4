#include "core/effects/effect_tasks.h"
#include "core/effects/effect_rump_shadow.h"
#include "core/tasks/rump_shahdow_task.h"
#include "core/effects/dialog_object.h"
#include "core/tasks/gom_task_container.h"
#include "core/effects/effect_system_task_object.h"
#include "core/tasks/showobj_task.h"
#include "core/tasks/hideobj_task.h"
#include "core/tasks/scale_task.h"
#include "core/tasks/change_color_task.h"
#include "core/tasks/decress_task.h"
#include "core/tasks/play_sound3d_task.h"
#include "core/tasks/play_effect_task.h"
#include "core/tasks/stop_effect_task.h"
#include "core/events/message_task.h"
#include "core/effects/effect_system_task_variants.h"
#include "media/audio/sound3d_task_slot_resolver.h"
#include "core/scene/position_task.h"
#include "core/effects/effect_rotate_task.h"
#include "core/tasks/revolute_task.h"
#include "core/tasks/start_camera_task.h"
#include "core/tasks/stop_camera_task.h"
#include "core/tasks/wobble_task.h"
#include "core/resources/xml_float_to_int.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <span>
#include <stdexcept>
#include <type_traits>
namespace pal4::portable {
namespace {
using namespace pal4;
void Require(bool v,const char* message){if(!v)throw std::logic_error(message);}
// 基类始终是真实C++对象；派生处理器通过memcpy副本访问其数值，不强转对象类型。
constexpr auto task_image_size=std::max({sizeof(ChangeColorTaskState),sizeof(PositionTaskState),sizeof(PlayEffectTaskState),sizeof(StopEffectTaskState),sizeof(MessageTaskState),sizeof(RevoluteTaskState),sizeof(WobbleTaskState)});
struct TaskImage {GomTaskBaseState base;std::array<std::byte,task_image_size-sizeof(GomTaskBaseState)> tail{};};
static_assert(sizeof(TaskImage)==task_image_size && sizeof(TaskImage)<=0x100 && std::is_trivially_copyable_v<TaskImage>);
template<class To,class From> void CopyPrefix(To& target,const From& source,std::size_t count){
    static_assert(std::is_trivially_copyable_v<To> && std::is_trivially_copyable_v<From>);
    auto to=std::as_writable_bytes(std::span(&target,1));const auto from=std::as_bytes(std::span(&source,1));
    Require(count<=to.size() && count<=from.size(),"effect task representation bounds");std::copy_n(from.begin(),count,to.begin());
}
}
struct EffectTasks::Impl final:IGomTaskBaseRuntime,IGomTaskContainerRuntime,IDialogObjectTaskRuntime,
    IShowobjTaskRuntime,IHideobjTaskRuntime,IHideobjFacetRuntime,IScaleTaskRuntime,IScaleTaskConfigRuntime,
    IChangeColorTaskRuntime,IChangeColorConfigRuntime,IChangeColorProgressRuntime,IChangeColorAnimationRuntime,
    IDecressTaskRuntime,IDecressTaskConfigRuntime,IDecressTaskFacetRuntime,
    IPlaySound3DTaskRuntime,IPlaySound3DConfigRuntime,IPositionTaskRuntime,IPositionTaskConfigRuntime,
    IEffectRotateTaskRuntime,IEffectRotateConfigRuntime,IRevoluteTaskRuntime,IRevoluteConfigRuntime,IWobbleTaskRuntime,IWobbleTaskConfigRuntime,
    IPlayEffectTaskRuntime,IPlayEffectConfigRuntime,
    IStopEffectTaskRuntime,IStopEffectConfigRuntime,IMessageTaskRuntime,IStartCameraTaskRuntime,IStopCameraTaskRuntime {
    static constexpr unsigned records=0x10000,xml_slots=0x20000,effects=0x30000,task_start=0x100000,memory_start=0x10000000;
    static constexpr unsigned position_objects=0x40000,rotation_objects=0x50000,revolution_objects=0x60000;
    static constexpr unsigned message_text_start=0x20000000;
    static constexpr unsigned camera_objects=0x30000000;
    enum class Kind {show,hide,scale,color,decress,sound,position,rotate,revolute,wobble,play_effect,stop_effect,message,start_camera,stop_camera,shadow};
    struct Task {TaskImage image;Kind kind{};std::string name;std::string message_text;unsigned binding{};unsigned message_address{};bool live{};};
    struct NestedFacet {EffectNestedTarget* target{};};
    struct RevolutionFacet {EffectRevolutionTarget* target{};unsigned binding{};};
    std::vector<EffectTaskBinding> bindings;std::function<int()> random;
    std::function<double(float,float)> range_random;
    std::function<std::uint32_t()> tick_ms;
    std::vector<Task> entries;std::map<unsigned,std::vector<std::byte>> allocations;
    std::map<unsigned,NestedFacet> nested_facets;
    std::map<unsigned,RevolutionFacet> revolution_facets,camera_target_facets;
    unsigned next_memory=memory_start,started{},completed{},deleted{},frames{};float seconds{};
    GomTaskBase base{*this};EffectSystemTaskObject common{base,*this};
    GomTaskContainer container{*this,base};GomTaskContainerState queue{};DialogObjectState dialog{};
    explicit Impl(std::vector<EffectTaskBinding> b,std::function<int()> r,std::function<double(float,float)> ranges,std::function<std::uint32_t()> tick):bindings(std::move(b)),random(std::move(r)),range_random(std::move(ranges)),tick_ms(std::move(tick)) {
        Require(!bindings.empty() && bindings.size()<=1024,"effect task count limit");
        for(auto& binding:bindings){
            if(binding.camera){
                Require((!binding.position || binding.position==binding.camera) &&
                        (!binding.rotation || binding.rotation==binding.camera),"effect camera facets use different owners");
                binding.position=binding.camera;binding.rotation=binding.camera;
            }
            Require(binding.target || binding.sound || binding.position || binding.rotation || binding.nested || binding.camera || binding.revolution || binding.dummy,"effect task target is missing");
        }
        entries.reserve(bindings.size());(void)container.Initialize(queue,0);
    }
    ~Impl() override {if(queue.sentinel)(void)container.Destroy(queue);for(auto& e:entries)if(e.live){(void)base.Destroy(e.image.base);e.live=false;}}
    void Initialize(){
        dialog.words[2]=1;dialog.words[24]=records;dialog.words[25]=records+static_cast<unsigned>(bindings.size())*8;
        dialog.words[28]=effects;dialog.words[32]=xml_slots;
        (void)DialogObject::InitializeTasks(dialog,1,*this);
    }
    Task& Entry(unsigned t){Require(t>=task_start && (t-task_start)%0x100==0 && (t-task_start)/0x100<entries.size(),"invalid effect task handle");return entries[(t-task_start)/0x100];}
    template<class S,class F> auto With(unsigned t,F operation){
        auto& entry=Entry(t);S state{};static_assert(std::is_trivially_copyable_v<S> && sizeof(S)<=sizeof(TaskImage));
        CopyPrefix(state,entry.image,sizeof(S));auto result=operation(state);CopyPrefix(entry.image,state,sizeof(S));return result;
    }
    std::span<std::byte> Memory(unsigned a,std::size_t n){
        if(a>=task_start && a<memory_start){const auto token=task_start+((a-task_start)/0x100)*0x100;auto& e=Entry(token);auto bytes=std::as_writable_bytes(std::span(&e.image,1));Require(a-token<=bytes.size() && n<=bytes.size()-(a-token),"effect task field bounds");return bytes.subspan(a-token,n);}
        auto it=allocations.upper_bound(a);Require(it!=allocations.begin(),"unknown effect task allocation");--it;const auto offset=a-it->first;
        Require(offset<=it->second.size() && n<=it->second.size()-offset,"effect task allocation bounds");return std::span(it->second).subspan(offset,n);
    }
    unsigned AllocateMemory(unsigned bytes) override{Require(bytes>0 && bytes<0x1000 && next_memory<0xf0000000,"effect task allocation limit");const auto t=next_memory;next_memory+=0x1000;allocations.emplace(t,std::vector<std::byte>(bytes));return t;}
    unsigned FreeMemory(unsigned a) override{if(a)Require(allocations.erase(a)==1,"invalid effect task free");return 0;}
    unsigned ReadWord(unsigned a) override{auto bytes=Memory(a,4);unsigned value;std::memcpy(&value,bytes.data(),4);return value;}
    void WriteWord(unsigned a,unsigned v) override{auto bytes=Memory(a,4);std::memcpy(bytes.data(),&v,4);}
    void CopyCString(unsigned a,const char* s,unsigned n) override{auto bytes=Memory(a,n);std::memcpy(bytes.data(),s,n);}
    GomTaskBaseState& TaskAt(unsigned t) override{return Entry(t).image.base;}
    void DeleteTask(unsigned t,unsigned flags) override{
        auto& e=Entry(t);Require(e.live && flags==1,"invalid effect task deletion");
        switch(e.kind){
        case Kind::shadow:bindings[e.binding].shadow->Stop();(void)With<RumpShahdowTaskState>(t,[&](auto& s){Destroy(s);return 0;});break;
        case Kind::play_effect:(void)With<PlayEffectTaskState>(t,[&](auto& s){return PlayEffectTask::Destroy(s,*this);});break;
        case Kind::stop_effect:(void)With<StopEffectTaskState>(t,[&](auto& s){return StopEffectTask::Destroy(s,*this);});break;
        case Kind::revolute:(void)With<RevoluteTaskState>(t,[&](auto& s){RevoluteTask::Destroy(s,*this);return 0;});break;
        case Kind::wobble:(void)With<WobbleTaskState>(t,[&](auto& s){WobbleTask::Destroy(s,*this);return 0;});break;
        case Kind::message:(void)With<MessageTaskState>(t,[&](auto& s){(void)MessageTask::Reset(s);Destroy(s);return 0;});break;
        case Kind::start_camera:(void)With<StartCameraTaskState>(t,[&](auto& s){StartCameraTask::Destroy(s,*this);return 0;});break;
        case Kind::stop_camera:(void)With<StopCameraTaskState>(t,[&](auto& s){StopCameraTask::Destroy(s,*this);return 0;});break;
        default:(void)base.Destroy(e.image.base);break;
        }
        e.live=false;++deleted;
    }
    bool IsWaitComplete(unsigned t) override{return base.IsWaitComplete(TaskAt(t));}
    bool IsDurationComplete(unsigned t) override{
        switch(Entry(t).kind){
        case Kind::scale:return With<ScaleTaskState>(t,[&](auto& s){return ScaleTask::IsDurationComplete(s,*this);});
        case Kind::color:return With<ChangeColorTaskState>(t,[&](auto& s){return ChangeColorTask::IsComplete(s,*this);});
        case Kind::rotate:return With<EffectRotateTaskState>(t,[&](auto& s){return EffectRotateTask::IsDurationComplete(s,*this);});
        case Kind::revolute:return GomTaskBase::IsDurationComplete(TaskAt(t));
        case Kind::position:return With<PositionTaskState>(t,[&](auto& s){return PositionTask::IsDurationComplete(s,*this);});
        case Kind::stop_effect:return With<StopEffectTaskState>(t,[&](auto& s){return StopEffectTask::IsDurationComplete(s,*this);});
        default:return GomTaskBase::IsDurationComplete(TaskAt(t));}
    }
    void BeginRun(unsigned t) override{
        switch(Entry(t).kind){
        case Kind::show:(void)With<ShowobjTaskState>(t,[&](auto& s){return ShowobjTask::Start(s,*this);});break;
        case Kind::hide:(void)With<HideobjTaskState>(t,[&](auto& s){return HideobjTask::Start(s,*this);});break;
        case Kind::scale:(void)With<ScaleTaskState>(t,[&](auto& s){return ScaleTask::Start(s,*this);});break;
        case Kind::color:(void)With<ChangeColorTaskState>(t,[&](auto& s){return ChangeColorTask::InitializeProgress(s,*this);});break;
        case Kind::decress:(void)With<DecressTaskState>(t,[&](auto& s){return DecressTask::Start(s,*this);});break;
        case Kind::sound:(void)With<PlaySound3DTaskState>(t,[&](auto& s){return PlaySound3DTask::Start(s,*this);});break;
        case Kind::position:(void)With<PositionTaskState>(t,[&](auto& s){return PositionTask::Start(s,*this);});break;
        case Kind::rotate:(void)With<EffectRotateTaskState>(t,[&](auto& s){return EffectRotateTask::Start(s,*this);});break;
        case Kind::revolute:(void)With<RevoluteTaskState>(t,[&](auto& s){return RevoluteTask::Start(s,*this);});break;
        case Kind::wobble:(void)With<WobbleTaskState>(t,[&](auto& s){return WobbleTask::Start(s,*this);});break;
        case Kind::play_effect:(void)With<PlayEffectTaskState>(t,[&](auto& s){return PlayEffectTask::Start(s,*this);});break;
        case Kind::stop_effect:(void)With<StopEffectTaskState>(t,[&](auto& s){return StopEffectTask::Start(s,*this);});break;
        case Kind::message:(void)With<MessageTaskState>(t,[&](auto& s){return MessageTask::Start(s,*this);});break;
        case Kind::start_camera:(void)With<StartCameraTaskState>(t,[&](auto& s){return StartCameraTask::Start(s,*this);});break;
        case Kind::stop_camera:(void)With<StopCameraTaskState>(t,[&](auto& s){return StopCameraTask::Start(s,*this);});break;
        case Kind::shadow:bindings[Entry(t).binding].shadow->Activate();break;
        }++started;
    }
    void Tick(unsigned t,float delta) override{
        if(Entry(t).kind==Kind::shadow)bindings[Entry(t).binding].shadow->Advance(delta);
        if(Entry(t).kind==Kind::rotate)(void)With<EffectRotateTaskState>(t,[&](auto& s){return EffectRotateTask::Update(s,delta,*this);});
        if(Entry(t).kind==Kind::revolute)(void)With<RevoluteTaskState>(t,[&](auto& s){return RevoluteTask::Update(s,delta,*this);});
        if(Entry(t).kind==Kind::wobble)(void)With<WobbleTaskState>(t,[&](auto& s){return WobbleTask::Update(s,*this);});
        if(Entry(t).kind==Kind::scale)(void)With<ScaleTaskState>(t,[&](auto& s){return ScaleTask::Update(s,delta,*this);});
        if(Entry(t).kind==Kind::color)(void)With<ChangeColorTaskState>(t,[&](auto& s){return ChangeColorTask::UpdateAnimation(s,delta,*this);});
        if(Entry(t).kind==Kind::position)(void)With<PositionTaskState>(t,[&](auto& s){return PositionTask::Update(s,delta,*this);});
        if(Entry(t).kind==Kind::stop_effect)(void)With<StopEffectTaskState>(t,[&](auto& s){return StopEffectTask::Update(s,delta,*this);});
    }
    void Finish(unsigned t) override{
        if(Entry(t).kind==Kind::shadow)bindings[Entry(t).binding].shadow->Stop();
        if(Entry(t).kind==Kind::rotate)(void)With<EffectRotateTaskState>(t,[&](auto& s){return EffectRotateTask::Stop(s,*this);});
        if(Entry(t).kind==Kind::revolute)(void)With<RevoluteTaskState>(t,[&](auto& s){return RevoluteTask::StopAndCorrect(s,*this);});
        if(Entry(t).kind==Kind::wobble)(void)With<WobbleTaskState>(t,[](auto& s){return WobbleTask::Stop(s);});
        if(Entry(t).kind==Kind::scale)(void)With<ScaleTaskState>(t,[&](auto& s){return ScaleTask::Stop(s,*this);});
        if(Entry(t).kind==Kind::color)(void)With<ChangeColorTaskState>(t,[&](auto& s){return ChangeColorTask::FinishAnimation(s,*this);});
        if(Entry(t).kind==Kind::decress)(void)With<DecressTaskState>(t,[](auto& s){return DecressTask::Reset(s);});
        if(Entry(t).kind==Kind::position)(void)With<PositionTaskState>(t,[&](auto& s){return PositionTask::Stop(s,*this);});
        if(Entry(t).kind==Kind::play_effect)(void)With<PlayEffectTaskState>(t,[](auto& s){return PlayEffectTask::Reset(s);});
        if(Entry(t).kind==Kind::stop_effect)(void)With<StopEffectTaskState>(t,[&](auto& s){return StopEffectTask::Stop(s,*this);});
        if(Entry(t).kind==Kind::message)(void)With<MessageTaskState>(t,[](auto& s){return MessageTask::Reset(s);});
        ++completed;
    }
    const BinaryXmlNode& Node(unsigned n) const{Require(n>0 && n<=bindings.size(),"invalid effect task XML handle");return bindings[n-1].configuration;}
    static bool HasCapability(const EffectNestedTarget& target,EffectNestedCapability capability){return (target.Capabilities()&static_cast<std::uint8_t>(capability))!=0;}
    EffectNestedTarget& NestedTargetForOwner(unsigned owner)const{
        Require(owner>0&&owner<=bindings.size(),"invalid nested effect task owner");
        auto* target=bindings[owner-1].nested;
        if(!target){
            const auto* attribute=bindings[owner-1].configuration.FindAttribute("Attr_Class_Name");
            const auto* name=attribute?std::get_if<std::string>(&attribute->value):nullptr;
            throw std::logic_error("nested effect target is not bound: task="+(name?*name:std::string("<unknown>"))+" owner="+std::to_string(owner));
        }
        return *target;
    }
    EffectNestedTarget& NestedForOwner(unsigned owner,EffectNestedCapability capability)const{
        auto& target=NestedTargetForOwner(owner);
        Require(HasCapability(target,capability),capability==EffectNestedCapability::Message?"nested effect message consumer is not bound":"nested effect playback capability is not bound");
        return target;
    }
    unsigned ResolveNestedFacet(unsigned owner,std::string_view name,EffectNestedCapability capability,bool require_capability=true){
        auto& target=NestedTargetForOwner(owner);
        if(require_capability)Require(HasCapability(target,capability),capability==EffectNestedCapability::Message?"nested effect message consumer is not bound":"nested effect playback capability is not bound");
        const auto facet=target.TaskFacet(owner,name);
        Require(facet!=0,"original nested effect task facet is absent");
        const auto [found,inserted]=nested_facets.emplace(facet,NestedFacet{&target});
        Require(inserted||found->second.target==&target,"nested task facet aliases another owner");
        return facet;
    }
    EffectNestedTarget& NestedForFacet(unsigned facet,EffectNestedCapability capability)const{
        const auto found=nested_facets.find(facet);Require(found!=nested_facets.end()&&found->second.target,"unknown nested effect task facet");
        Require(HasCapability(*found->second.target,capability),capability==EffectNestedCapability::Message?"nested effect message consumer is not bound":"nested effect playback capability is not bound");
        return *found->second.target;
    }
    static void Numeric(const BinaryXmlAttribute& a){Require(std::holds_alternative<std::int8_t>(a.value)||std::holds_alternative<std::int32_t>(a.value)||std::holds_alternative<float>(a.value),"effect task XML text-number conversion is not bound");}
    std::optional<int> IntAttribute(unsigned n,std::string_view key,bool) override{const auto* a=Node(n).FindAttribute(key);if(!a)return {};Numeric(*a);if(const auto* f=std::get_if<float>(&a->value))return XmlFloatToInt(std::bit_cast<unsigned>(*f));return std::bit_cast<int>(a->ToInt(0));}
    std::optional<float> FloatAttribute(unsigned n,std::string_view key) override{const auto* a=Node(n).FindAttribute(key);if(!a)return {};Numeric(*a);const auto v=a->ToFloat(0);Require(std::isfinite(v),"nonfinite effect task parameter");return v;}
    std::optional<std::string_view> StringAttribute(unsigned n,std::string_view key) override{const auto* a=Node(n).FindAttribute(key);if(!a)return {};const auto* s=std::get_if<std::string>(&a->value);Require(s!=nullptr,"effect task class must be text");return *s;}
    int ReadInt(unsigned n,std::string_view key,int fallback) override{return IntAttribute(n,key,false).value_or(fallback);}
    float ReadFloat(unsigned n,std::string_view key,float fallback) override{return FloatAttribute(n,key).value_or(fallback);}
    std::int32_t ReadConfiguredId(unsigned owner,std::string_view key,std::int32_t fallback) override{return NestedForOwner(owner,EffectNestedCapability::Message).ReadConfiguredId(owner,key,fallback);}
    void Send(unsigned facet,std::int32_t id,unsigned text) override{
        auto& target=NestedForFacet(facet,EffectNestedCapability::Message);
        std::string_view value;
        if(text!=MessageTask::kEmptyTextAddress){
            const auto found=std::find_if(entries.begin(),entries.end(),[&](const auto& entry){return entry.live&&entry.kind==Kind::message&&entry.message_address==text;});
            Require(found!=entries.end(),"MessageTask text does not belong to a live task");value=found->message_text;
        }
        target.SendMessage(facet,id,value);
    }
    bool EffectsEnabled() override{return false;} // Retail system byte+1: skip editor-only dummy objects.
    bool EffectIsActive(unsigned e) override{Require(e>0 && e<=bindings.size(),"invalid effect task object");return bindings[e-1].dummy;}
    unsigned ReadWord(unsigned a,unsigned offset) override{
        a+=offset;
        if(a>=records && a<records+bindings.size()*8){Require((a-records)%8==0,"invalid effect task record read");return (a-records)/8;}
        if(a>=xml_slots && a<xml_slots+bindings.size()*4){Require((a-xml_slots)%4==0,"invalid effect task XML slot");return 1+(a-xml_slots)/4;}
        if(a>=effects && a<effects+bindings.size()*20){Require((a-effects)%20==16,"invalid effect task target record");return 1+(a-effects)/20;}
        return ReadWord(a);
    }
    void WriteWord(unsigned a,unsigned offset,unsigned v) override{a+=offset;if(a>=records && a<records+bindings.size()*8){Require((a-records)%8==4,"invalid effect task record write");return;}WriteWord(a,v);}
    unsigned CreateTask(unsigned n) override{
        const auto name=StringAttribute(n,"Attr_Class_Name").value_or("");Kind kind;
        if(name=="ShowobjTask")kind=Kind::show;else if(name=="HideobjTask")kind=Kind::hide;
        else if(name=="ScaleTask")kind=Kind::scale;else if(name=="ChangeColorTask")kind=Kind::color;
        else if(name=="DecressTask"){Require(bindings.at(n-1).target&&bindings.at(n-1).target->HasEmissionFacet(),"Decress target has no emission facet");kind=Kind::decress;}
        else if(name=="PlaySound3DTask"){Require(bindings.at(n-1).sound!=nullptr,"PlaySound3D target has no sound facet");kind=Kind::sound;}
        else if(name=="RotateTask"){Require(bindings.at(n-1).rotation!=nullptr,"RotateTask target rotation facet is not bound");kind=Kind::rotate;}
        else if(name=="RumpShahdowTask"){Require(bindings.at(n-1).shadow!=nullptr,"RumpShahdowTask target is not bound");kind=Kind::shadow;}
        else if(name=="RevoluteTask"){Require(bindings.at(n-1).revolution!=nullptr,"RevoluteTask target is not bound");kind=Kind::revolute;}
        else if(name=="WobbleTask"){Require(bindings.at(n-1).position!=nullptr,"WobbleTask target position facet is not bound");kind=Kind::wobble;}
        else if(name=="StartCameraTask" || name=="StopCameraTask"){
            Require(bindings.at(n-1).camera!=nullptr,"camera task target is not bound");
            kind=name=="StartCameraTask"?Kind::start_camera:Kind::stop_camera;
        }
        else if(name=="PositionTask"){Require(bindings.at(n-1).position!=nullptr,"PositionTask target position facet is not bound");kind=Kind::position;}
        else if(name=="PlayEffectTask"){(void)NestedForOwner(n,EffectNestedCapability::Playback);kind=Kind::play_effect;}
        else if(name=="StopEffectTask"){(void)NestedForOwner(n,EffectNestedCapability::Playback);kind=Kind::stop_effect;}
        else if(name=="MessageTask"){(void)ResolveNestedFacet(n,name,EffectNestedCapability::Message,false);kind=Kind::message;}
        else throw std::logic_error("effect task factory is not bound: "+std::string(name));
        const auto t=task_start+static_cast<unsigned>(entries.size())*0x100;Task e{};e.kind=kind;e.name=name;e.binding=n-1;e.live=true;
        if(kind==Kind::message)e.message_text=StringAttribute(n,"Attr_Task_Message_What").value_or("");
        entries.push_back(std::move(e));
        switch(kind){
        case Kind::shadow:(void)With<RumpShahdowTaskState>(t,[&](auto& s){Construct(s);s.words[0]=RumpShahdowTask::kVtable;bindings[n-1].shadow->Configure(Node(n));return 0;});break;
        case Kind::show:(void)With<ShowobjTaskState>(t,[&](auto& s){ShowobjTask::Construct(s,*this);return 0;});break;
        case Kind::hide:(void)With<HideobjTaskState>(t,[&](auto& s){HideobjTask::Construct(s,*this);return 0;});break;
        case Kind::scale:(void)With<ScaleTaskState>(t,[&](auto& s){ScaleTask::Construct(s,*this);return ScaleTask::LoadConfig(s,n,*this);});break;
        case Kind::color:(void)With<ChangeColorTaskState>(t,[&](auto& s){ChangeColorTask::Construct(s,*this);return ChangeColorTask::LoadConfig(s,n,*this);});break;
        case Kind::decress:(void)With<DecressTaskState>(t,[&](auto& s){DecressTask::Construct(s,*this);return DecressTask::LoadConfig(s,n,*this);});break;
        case Kind::sound:(void)With<PlaySound3DTaskState>(t,[&](auto& s){PlaySound3DTask::Construct(s,*this);return PlaySound3DTask::LoadConfig(s,n,*this);});break;
        case Kind::position:(void)With<PositionTaskState>(t,[&](auto& s){PositionTask::Construct(s,*this);return PositionTask::LoadConfig(s,n,*this);});break;
        case Kind::rotate:(void)With<EffectRotateTaskState>(t,[&](auto& s){EffectRotateTask::Construct(s,*this);return EffectRotateTask::LoadConfig(s,n,*this);});break;
        case Kind::revolute:(void)With<RevoluteTaskState>(t,[&](auto& s){RevoluteTask::Construct(s,*this);return RevoluteTask::LoadConfig(s,n,*this);});break;
        case Kind::wobble:(void)With<WobbleTaskState>(t,[&](auto& s){WobbleTask::Construct(s,*this);return WobbleTask::LoadConfig(s,n,*this);});break;
        case Kind::start_camera:(void)With<StartCameraTaskState>(t,[&](auto& s){StartCameraTask::Construct(s,*this);return 0;});break;
        case Kind::stop_camera:(void)With<StopCameraTaskState>(t,[&](auto& s){StopCameraTask::Construct(s,*this);return 0;});break;
        case Kind::play_effect:(void)With<PlayEffectTaskState>(t,[&](auto& s){PlayEffectTask::Construct(s,*this);return PlayEffectTask::LoadConfig(s,n,*this);});break;
        case Kind::stop_effect:(void)With<StopEffectTaskState>(t,[&](auto& s){StopEffectTask::Construct(s,*this);return StopEffectTask::LoadConfig(s,n,*this);});break;
        case Kind::message:(void)With<MessageTaskState>(t,[&](auto& s){
            Construct(s);s.words[0]=EffectSystemTaskVariants::kMessageVtable;
            auto& entry=Entry(t);entry.message_address=message_text_start+((t-task_start)/0x100+1u)*4u;
            s.words[19]=entry.message_address;s.words[20]=static_cast<unsigned>(entry.message_text.size());
            s.words[21]=static_cast<unsigned>(entry.message_text.capacity());s.words[22]=0u;return 1;
        });break;
        }return t;
    }
    void AddTaskAndInitialize(unsigned manager,unsigned t,std::string_view name,const DialogTaskTiming& timing) override{
        Require(manager==1 && name==Entry(t).name,"invalid effect task manager");
        Require(timing.wait_mode>=1 && timing.wait_mode<=3 && std::isfinite(timing.wait_time) && std::isfinite(timing.expected_time),"unsupported effect task timing");
        (void)container.AddTaskAndInitialize(queue,1,TaskAt(t),t,Entry(t).name.c_str(),{static_cast<unsigned>(timing.wait_mode),timing.wait_time,timing.expected_time});
    }
    void BindDialogObject(unsigned t,unsigned owner) override{Require(owner==1,"invalid effect task Dialog");WriteWord(t+68,owner);}
    void PrepareTask(unsigned t) override{(void)With<EffectSystemTaskObjectState>(t,[&](auto& s){return common.SetupState(s);});}
    void StartTask(unsigned t) override{auto& entry=Entry(t);if(entry.kind==Kind::shadow)bindings[entry.binding].shadow->Initialize();}
    template<class S> void Construct(S& s){EffectSystemTaskObjectState state{};(void)common.Construct(state);CopyPrefix(s,state,sizeof(state));}
    template<class S> void Destroy(S& s){EffectSystemTaskObjectState state{};CopyPrefix(state,s,sizeof(state));(void)common.Cleanup(state);CopyPrefix(s,state,sizeof(state));}
    void ConstructBase(ShowobjTaskState& s) override{Construct(s);}void DestroyBase(ShowobjTaskState& s) override{Destroy(s);}
    void ConstructBase(HideobjTaskState& s) override{Construct(s);}void DestroyBase(HideobjTaskState& s) override{Destroy(s);}
    void ConstructBase(ScaleTaskState& s) override{Construct(s);}void DestroyBase(ScaleTaskState& s) override{Destroy(s);}
    void ConstructBase(ChangeColorTaskState& s) override{Construct(s);}void DestroyBase(ChangeColorTaskState& s) override{Destroy(s);}
    void ConstructBase(DecressTaskState& s) override{Construct(s);}void DestroyBase(DecressTaskState& s) override{Destroy(s);}
    void ConstructBase(PlaySound3DTaskState& s) override{Construct(s);}void DestroyBase(PlaySound3DTaskState& s) override{Destroy(s);}
    void ConstructBase(PlayEffectTaskState& s) override{Construct(s);}void DestroyBase(PlayEffectTaskState& s) override{Destroy(s);}
    void ConstructBase(StopEffectTaskState& s) override{Construct(s);}void DestroyBase(StopEffectTaskState& s) override{Destroy(s);}
    void ConstructBase(PositionTaskState& s)override{Construct(s);}void DestroyBase(PositionTaskState& s)override{Destroy(s);}
    void ConstructBase(WobbleTaskState& s)override{Construct(s);}void DestroyBase(WobbleTaskState& s)override{Destroy(s);}
    void ConstructBase(StartCameraTaskState& s)override{Construct(s);}void DestroyBase(StartCameraTaskState& s)override{Destroy(s);}
    void ConstructBase(StopCameraTaskState& s)override{Construct(s);}void DestroyBase(StopCameraTaskState& s)override{Destroy(s);}
    void FreeObject(PositionTaskState&)override{throw std::logic_error("PositionTask lifetime belongs to the real task container");}
    bool BaseDurationComplete(const PositionTaskState& s)override{GomTaskBaseState b{};CopyPrefix(b,s,sizeof(b));return GomTaskBase::IsDurationComplete(b);}
    unsigned PositionObject(unsigned binding)const{Require(binding>0&&binding<=bindings.size()&&bindings[binding-1].position,"position target owner is not bound");return position_objects+binding*0x100;}
    EffectPositionTarget& PositionFacetTarget(unsigned facet,std::string_view name)const{Require(facet>=position_objects,"invalid position facet");const auto binding=(facet-position_objects)/0x100;const auto object=PositionObject(binding);auto& target=*bindings[binding-1].position;Require(target.TaskFacet(object,name)==facet,"position facet does not belong to target");return target;}
    EffectPositionTarget& PositionTarget(unsigned facet)const{return PositionFacetTarget(facet,"PositionTask");}
    unsigned ResolvePositionFacet(unsigned owner,std::string_view name)override{const auto object=PositionObject(owner);const auto facet=bindings[owner-1].position->TaskFacet(object,name);Require(facet!=0,"original target has no position facet");return facet;}
    PositionVector GetPosition(unsigned facet)override{return PositionTarget(facet).Position();}
    void Move(unsigned facet,const PositionVector& v,bool relative)override{PositionTarget(facet).SetPosition(v,relative);}
    std::uint32_t TickCountMilliseconds()override{return tick_ms?tick_ms():EffectPlatformTickMilliseconds();}
    void MovePosition(std::uint32_t facet,float x,float y,float z,bool incremental)override{PositionTarget(facet).SetPosition({x,y,z},incremental);}
    unsigned ResolveFaceFacet(unsigned owner)override{return bindings.at(owner-1).position->TaskFacet(PositionObject(owner),"MoveToTargetTask");}
    unsigned ResolveControlFacet(unsigned owner)override{return bindings.at(owner-1).position->TaskFacet(PositionObject(owner),"LocalModelTask");}
    void Face(unsigned facet,const PositionVector& value)override{PositionFacetTarget(facet,"MoveToTargetTask").SetFaceTarget(value);}
    void SetRotation(unsigned facet,const PositionVector& value)override{PositionFacetTarget(facet,"MoveToTargetTask").SetFaceRotation(value);}
    void ActivateFace(unsigned facet)override{PositionFacetTarget(facet,"MoveToTargetTask").ActivateFace();}
    std::uint8_t ControlEnabled(unsigned facet)override{return PositionFacetTarget(facet,"LocalModelTask").ControlEnabled();}
    void SetControlEnabled(unsigned facet,std::uint8_t enabled)override{PositionFacetTarget(facet,"LocalModelTask").SetControlEnabled(enabled);}
    float RandomFloat(float minimum,float maximum)override{Require(bool(range_random),"original effect range random service is not bound");return static_cast<float>(range_random(minimum,maximum));}
    EffectVisualTarget& Target(unsigned f){Require(f>0 && f<=bindings.size()&&bindings[f-1].target,"invalid effect visual facet");return *bindings[f-1].target;}
    void ConstructBase(EffectRotateTaskState& s)override{Construct(s);}void DestroyBase(EffectRotateTaskState& s)override{Destroy(s);}
    void Free(EffectRotateTaskState&)override{throw std::logic_error("RotateTask lifetime belongs to the task container");}
    bool BaseDurationComplete(const EffectRotateTaskState& s)override{GomTaskBaseState b{};CopyPrefix(b,s,sizeof(b));return GomTaskBase::IsDurationComplete(b);}
    void ConstructBase(RevoluteTaskState& s)override{Construct(s);}void DestroyBase(RevoluteTaskState& s)override{Destroy(s);}
    unsigned RotationObject(unsigned binding)const{Require(binding>0&&binding<=bindings.size()&&bindings[binding-1].rotation,"rotation target is not bound");return rotation_objects+binding*0x100;}
    EffectRotationTarget& RotationTarget(unsigned facet)const{Require(facet>=rotation_objects,"invalid rotation facet");const auto binding=(facet-rotation_objects)/0x100;const auto object=RotationObject(binding);auto& target=*bindings[binding-1].rotation;Require(target.TaskFacet(object,"RotateTask")==facet,"foreign rotation facet");return target;}
    void ReadRotation(unsigned facet,std::array<float,3>& value)override{value=RotationTarget(facet).Rotation();}
    void ApplyRotation(unsigned facet,const std::array<float,3>& value,bool relative)override{RotationTarget(facet).SetRotation(value,relative);}
    unsigned RevolutionObject(unsigned binding)const{Require(binding>0&&binding<=bindings.size()&&bindings[binding-1].revolution,"RevoluteTask target is not bound");return revolution_objects+binding*0x100;}
    EffectRevolutionTarget& RevolutionTarget(unsigned binding)const{return *bindings.at(binding-1).revolution;}
    void RememberRevolutionFacet(std::map<unsigned,RevolutionFacet>& facets,unsigned facet,unsigned binding){
        auto& target=RevolutionTarget(binding);const auto [found,inserted]=facets.emplace(facet,RevolutionFacet{&target,binding});
        Require(inserted||(found->second.target==&target&&found->second.binding==binding),"RevoluteTask facet aliases another owner");
    }
    RevolutionFacet& ResolveRevolutionFacet(std::map<unsigned,RevolutionFacet>& facets,unsigned facet){
        const auto found=facets.find(facet);Require(found!=facets.end()&&found->second.target,"foreign RevoluteTask facet");return found->second;
    }
    EffectCameraTaskTarget& CameraOwner(unsigned owner) const {
        Require(owner>0 && owner<=bindings.size() && bindings[owner-1].camera,"camera task owner is not bound");
        return *bindings[owner-1].camera;
    }
    unsigned CameraFacet(unsigned owner,std::string_view task) const {
        const auto object_base=camera_objects+owner*0x100;
        const auto facet=CameraOwner(owner).TaskFacet(object_base,task);
        Require(facet>=object_base && facet-object_base<0x100,"invalid camera task facet");
        return facet;
    }
    EffectCameraTaskTarget& CameraForFacet(unsigned facet,std::string_view task) const {
        Require(facet>=camera_objects,"invalid camera task handle");
        const auto owner=(facet-camera_objects)/0x100;
        Require(CameraFacet(owner,task)==facet,"foreign camera task facet");
        return CameraOwner(owner);
    }
    void StartCamera(unsigned facet) override {CameraForFacet(facet,"StartCameraTask").StartCamera();}
    void StopCamera(unsigned facet) override {CameraForFacet(facet,"StopCameraTask").StopCamera();}
    void SetCameraLockedLookAt(unsigned facet,bool locked) override {CameraForFacet(facet,"StartCameraTask").SetLockedLookAt(locked);}
    unsigned GetOwnerFrame(unsigned owner) override {(void)CameraOwner(owner);return owner;}
    unsigned GetFrameParent(unsigned frame) override {return CameraOwner(frame).HasSourceFrameParent()?1u:0u;}
    void RemoveFrameChild(unsigned frame) override {CameraOwner(frame).DetachSourceFrame();}
    unsigned ResolveFacet(unsigned owner,std::string_view name) override{
        if(name=="RevoluteTask"){
            auto& target=RevolutionTarget(owner);const auto facet=target.TaskFacet(RevolutionObject(owner),name);
            Require(facet!=0,"original RevoluteTask facet is absent");RememberRevolutionFacet(revolution_facets,facet,owner);return facet;
        }
        if(name=="PlayEffectTask"||name=="StopEffectTask")return ResolveNestedFacet(owner,name,EffectNestedCapability::Playback);
        if(name=="MessageTask")return ResolveNestedFacet(owner,name,EffectNestedCapability::Message);
        if(name=="StopCameraTask")return CameraFacet(owner,name);
        if(name=="StartCameraTask" && owner>0 && owner<=bindings.size() && bindings[owner-1].camera){
            const auto facet=CameraFacet(owner,name);
            if(bindings[owner-1].revolution)RememberRevolutionFacet(camera_target_facets,facet,owner);
            return facet;
        }
        if(name=="StartCameraTask"&&owner>0&&owner<=bindings.size()&&bindings[owner-1].revolution){
            auto& target=RevolutionTarget(owner);const auto facet=target.TaskFacet(RevolutionObject(owner),name);
            if(facet)RememberRevolutionFacet(camera_target_facets,facet,owner);
            return facet;
        }
        if(name=="RotateTask"||name=="StartCameraTask"){const auto object=RotationObject(owner);const auto facet=bindings[owner-1].rotation->TaskFacet(object,name);if(name=="RotateTask")Require(facet!=0,"original rotation facet absent");return facet;}
        if(name=="PlaySound3DTask"){Require(owner>0&&owner<=bindings.size()&&bindings[owner-1].sound,"invalid effect sound facet");unsigned result{};Require(Sound3DTaskSlotResolver::Resolve(owner,name,result),"unresolved original sound facet");return result;}
        (void)Target(owner);return owner;
    }
    // The shared task runtime's historical method names obscure the native
    // CameraObject vtable slots: +12 is InheritCurrent and +16 is LockLookAt.
    bool CameraIsActive(unsigned facet)override{return ResolveRevolutionFacet(camera_target_facets,facet).target->CameraInheritsCurrent(facet);}
    bool CameraHasTarget(unsigned facet)override{return ResolveRevolutionFacet(camera_target_facets,facet).target->CameraHasLockedLookAt(facet);}
    void ReadCameraTarget(unsigned facet,std::array<float,3>& target)override{ResolveRevolutionFacet(camera_target_facets,facet).target->ReadCameraTarget(facet,target);}
    void ApplyRevolution(unsigned facet,const std::array<float,3>& origin,const std::array<float,6>& motion)override{ResolveRevolutionFacet(revolution_facets,facet).target->ApplyRevolution(facet,origin,motion);}
    void StartSound(unsigned f,std::uint8_t once)override{Require(f>28&&f-28<=bindings.size()&&bindings[f-29].sound,"invalid original sound playback facet");bindings[f-29].sound->PlaySound(once!=0);}
    void SetLoop(unsigned facet,std::uint8_t loop)override{NestedForFacet(facet,EffectNestedCapability::Playback).PlayEffect(facet,loop);}
    float RemainingEffectTime(unsigned facet)override{return NestedForFacet(facet,EffectNestedCapability::Playback).RemainingEffectTime(facet);}
    void StopEffect(unsigned facet)override{NestedForFacet(facet,EffectNestedCapability::Playback).StopEffect(facet);}
    bool BaseDurationComplete(const StopEffectTaskState& s)override{GomTaskBaseState b{};CopyPrefix(b,s,sizeof(b));return GomTaskBase::IsDurationComplete(b);}
    unsigned ResolveColorFacet(unsigned owner,std::string_view name) override{return ResolveFacet(owner,name);}
    void Show(unsigned f) override{Target(f).Show(true);}void Hide(unsigned f) override{Target(f).Show(false);}
    void StopFacet(unsigned f) override{Target(f).StopEmission();}
    void StartFacet(unsigned f,float duration,std::uint8_t increase) override{Target(f).SetEmissionTime(duration,increase!=0);}
    void ReadScale(unsigned f,std::array<float,3>& v) override{v=Target(f).Scale();}
    void SetScale(unsigned f,const std::array<float,3>& v,unsigned mode) override{Require(mode<=1,"invalid effect scale mode");Target(f).SetScale(v,mode!=0);}
    bool BaseDurationComplete(const ScaleTaskState& s) override{GomTaskBaseState b{};CopyPrefix(b,s,sizeof(b));return GomTaskBase::IsDurationComplete(b);}
    bool DurationComplete(const ChangeColorTaskState& s) override{GomTaskBaseState b{};CopyPrefix(b,s,sizeof(b));return GomTaskBase::IsDurationComplete(b);}
    int RandomInt() override{Require(bool(random),"effect random service is not bound");const auto r=random();Require(r>=0 && r<=32767,"invalid effect random15 value");return r;}
    void SetColorFacetEnabled(unsigned f,std::uint8_t mode) override{Target(f).SetColorMode(mode);}
    void ReadColor(unsigned f,std::array<std::uint8_t,4>& v) override{v=Target(f).Color();}
    unsigned WriteColor(unsigned f,const std::array<std::uint8_t,4>& v) override{Target(f).SetColor(v);return 1;}
};
EffectTasks::EffectTasks(std::vector<EffectTaskBinding> b,std::function<int()> r,bool waiting,std::function<double(float,float)> ranges,std::function<std::uint32_t()> tick):impl_(std::make_unique<Impl>(std::move(b),std::move(r),std::move(ranges),std::move(tick))){impl_->Initialize();if(waiting)BeginWaiting();}
EffectTasks::~EffectTasks()=default;
void EffectTasks::Advance(float elapsed){Require(std::isfinite(elapsed) && elapsed>=0,"invalid effect task delta");if(Finished())return;(void)impl_->container.Update(impl_->queue,elapsed);impl_->seconds+=elapsed;++impl_->frames;}
void EffectTasks::Stop(){(void)impl_->container.CleanupAndReady(impl_->queue);}
void EffectTasks::BeginWaiting(){(void)impl_->container.BeginWaiting(impl_->queue);}
bool EffectTasks::Finished() const{return impl_->queue.ready!=0;}
void EffectTasks::WriteReport(std::ostream& out) const{
    const auto& s=*impl_;out<<std::setprecision(9)<<"{\"finished\":"<<(Finished()?"true":"false")<<",\"seconds\":"<<s.seconds<<",\"frames\":"<<s.frames<<",\"started\":"<<s.started<<",\"completed\":"<<s.completed<<",\"deleted\":"<<s.deleted<<",\"tasks\":[";
    for(std::size_t i=0;i<s.entries.size();++i){if(i)out<<',';const auto& e=s.entries[i];const auto& b=e.image.base;out<<"{\"name\":"<<std::quoted(e.name)<<",\"phase\":"<<b.phase<<",\"wait_mode\":"<<b.wait_mode<<",\"wait_time\":"<<b.wait_time<<",\"expect_time\":"<<b.expect_time<<",\"run_elapsed\":"<<b.run_elapsed<<",\"finish_latch\":"<<b.finish_latch<<",\"live\":"<<(e.live?"true":"false")<<'}';}out<<"]}";
}
}
