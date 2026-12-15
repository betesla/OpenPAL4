#include "core/effects/effect_rump_shadow.h"
#include "core/effects/effect_transform.h"
#include "core/effects/effect_clump.h"
#include "core/effects/effect_cylinder.h"
#include "core/tasks/rump_shahdow_task.h"
#include "core/resources/xml_float_to_int.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <variant>
#include <vector>

namespace pal4::portable {
namespace {
void Require(bool v,const char* m){if(!v)throw std::logic_error(m);}
constexpr std::uint32_t owner=0x1000,first_child=0x2000,stride=0x100;
}
struct EffectRumpShadow::Impl final:IRumpShahdowTaskRuntime,IRumpShahdowConfigRuntime {
    using Visual=std::variant<EffectStrip*,EffectBillboard*,EffectClump*,EffectCylinder*>;
    struct Slot {
        std::variant<std::unique_ptr<EffectStrip>,std::unique_ptr<EffectBillboard>,std::unique_ptr<EffectClump>,std::unique_ptr<EffectCylinder>> visual;
        std::array<float,16> matrix=IdentityEffectMatrix();
        bool queued{};
    };
    Visual source;BinaryXmlNode source_config,task_config;EffectTextures& textures;EffectObjectCounts& counts;QueueChild queue;
    std::optional<RenderCamera> camera;
    RumpShahdowTaskState state{};std::vector<Slot> children;std::vector<std::uint32_t> order;std::map<std::uint32_t,RumpShahdowRecord> records;
    std::uint32_t next_record=1;bool configured{},initialized{};
    template<class T>
    Impl(T& s,const BinaryXmlNode& config,EffectTextures& t,EffectObjectCounts& c,QueueChild q):source(&s),source_config(config),textures(t),counts(c),queue(std::move(q)){
        Require(source_config.name==(std::is_same_v<T,EffectStrip>?"StripObject":std::is_same_v<T,EffectBillboard>?"BillBordObject":std::is_same_v<T,EffectCylinder>?"CylinderObject":"ClumpObject") && bool(queue),
                "shadow source or Dialog queue missing");
        RumpShahdowTask::Construct(state,0,*this);state.words[16]=owner;
    }
    ~Impl(){if(initialized)(void)RumpShahdowTask::Stop(state,*this);(void)RumpShahdowTask::Destroy(state,*this);}
    std::size_t Index(std::uint32_t token)const{Require(token>=first_child&&(token-first_child)%stride==0,"invalid shadow child");const auto i=(token-first_child)/stride;Require(i<children.size(),"unknown shadow child");return i;}
    Visual GetVisual(std::uint32_t token){
        if(token==owner)return source;
        return std::visit([](auto& visual)->Visual{return visual.get();},children.at(Index(token)).visual);
    }
    std::uint32_t ObjectForFacet(std::uint32_t facet,std::string_view name){
        if(ResolveFacet(owner,name)==facet)return owner;
        for(std::size_t i=0;i<children.size();++i){const auto id=first_child+static_cast<unsigned>(i)*stride;if(ResolveFacet(id,name)==facet)return id;}
        throw std::logic_error("unknown shadow facet");
    }
    void ConstructBase(RumpShahdowTaskState&)override{} void DestroyBase(RumpShahdowTaskState&)override{}
    void FreeCollectionStorage(RumpShahdowTaskState&)override{Require(order.empty()&&records.empty(),"shadow records still live");}
    std::uint32_t ResolveFacet(std::uint32_t o,std::string_view n)override{return std::visit([&](auto* visual){return visual->TaskFacet(o,n);},GetVisual(o));}
    void PrepareOwner(std::uint32_t o)override{Require(o==owner,"foreign shadow source");}
    RumpShahdowColor ReadColor(std::uint32_t f)override{return std::visit([](auto* visual){return visual->Color();},GetVisual(ObjectForFacet(f,"ChangeColorTask")));}
    void WriteColor(std::uint32_t f,const RumpShahdowColor& c)override{std::visit([&](auto* visual){visual->SetColor(c);},GetVisual(ObjectForFacet(f,"ChangeColorTask")));}
    bool ValidateCount(std::uint32_t f,std::int32_t n)override{
        Require(f==ResolveFacet(owner,"RumpShahdowTask")&&n>=0&&n<=1024,"invalid shadow pool request");
        if(children.empty()){
            std::vector<Slot> created;
            for(int i=0;i<n;++i){
                Slot slot;
                if(std::holds_alternative<EffectStrip*>(source))
                    slot.visual=std::make_unique<EffectStrip>(source_config,textures,counts);
                else if(std::holds_alternative<EffectCylinder*>(source))
                    slot.visual=std::make_unique<EffectCylinder>(source_config,textures,counts);
                else if(std::holds_alternative<EffectClump*>(source)){
                    auto clump=std::make_unique<EffectClump>(source_config,textures,counts);
                    clump->SetShadowCopy();
                    slot.visual=std::move(clump);
                }else {
                    auto billboard=std::make_unique<EffectBillboard>(source_config,textures,counts);
                    if(camera)billboard->SetSceneCamera(*camera);
                    slot.visual=std::move(billboard);
                }
                created.push_back(std::move(slot));
            }
            children=std::move(created);
        }
        return true;
    }
    std::uint32_t CreateChild(std::uint32_t f,std::int32_t i)override{Require(f==ResolveFacet(owner,"RumpShahdowTask"),"foreign shadow pool");return i>=0&&static_cast<std::size_t>(i)<children.size()?first_child+static_cast<unsigned>(i)*stride:0;}
    std::uint32_t AllocateRecord(std::uint32_t bytes)override{Require(bytes==sizeof(RumpShahdowRecord),"invalid shadow record size");const auto id=next_record++;records.emplace(id,RumpShahdowRecord{});return id;}
    void FreeRecord(std::uint32_t p)override{Require(records.erase(p)==1,"unknown shadow record");}
    RumpShahdowRecord ReadRecord(std::uint32_t p)override{return records.at(p);}
    void WriteRecord(std::uint32_t p,const RumpShahdowRecord& r)override{records.at(p)=r;}
    void AppendRecord(RumpShahdowTaskState&,std::uint32_t p)override{order.push_back(p);}
    std::uint32_t RecordCount(const RumpShahdowTaskState&)override{return static_cast<std::uint32_t>(order.size());}
    std::uint32_t RecordAt(const RumpShahdowTaskState&,std::uint32_t i)override{return order.at(i);}
    std::uint32_t MoveLastRecordToFront(RumpShahdowTaskState&)override{Require(!order.empty(),"empty shadow pool");std::rotate(order.begin(),order.end()-1,order.end());return order.front();}
    void ClearRecords(RumpShahdowTaskState&)override{order.clear();}
    void SetShowFacet(std::uint32_t f,bool v)override{std::visit([&](auto* visual){visual->Show(v);},GetVisual(ObjectForFacet(f,"ShowobjTask")));}
    void DispatchChildEvent(std::uint32_t c,bool retiring)override{const auto i=Index(c);queue(i,!retiring);children[i].queued=!retiring;}
    RumpShahdowTransform ReadOwnerTransform(std::uint32_t o)override{
        Require(o==owner,"foreign shadow source");
        if(auto** billboard=std::get_if<EffectBillboard*>(&source))return (*billboard)->RootTransform();
        return std::visit([](const auto* visual){return visual->Transform();},source);
    }
    std::uint32_t ChildFrame(std::uint32_t c)override{(void)Index(c);return c;}
    bool FrameHasParent(std::uint32_t c)override{(void)Index(c);return false;}
    void RemoveFrameChild(std::uint32_t)override{throw std::logic_error("shadow frame is not parented");}
    void FrameSetIdentity(std::uint32_t c)override{children.at(Index(c)).matrix=IdentityEffectMatrix();}
    void FrameApplyTransform(std::uint32_t c,const RumpShahdowTransform& m)override{children.at(Index(c)).matrix=m;}
    void FrameUpdateObjects(std::uint32_t c)override{
        auto& slot=children.at(Index(c));
        if(auto* billboard=std::get_if<std::unique_ptr<EffectBillboard>>(&slot.visual))
            (*billboard)->SetDetachedRootTransform(slot.matrix);
        if(auto* clump=std::get_if<std::unique_ptr<EffectClump>>(&slot.visual))
            (*clump)->SetDetachedRootTransform(slot.matrix);
    }
    std::int32_t FloatToInt(double v)override{return !std::isfinite(v)||v<-2147483648.0||v>=2147483648.0?std::numeric_limits<std::int32_t>::min():static_cast<std::int32_t>(v);}
    float ReadFloat(std::uint32_t,std::string_view k,float fallback)override{const auto* a=task_config.FindAttribute(k);return a?a->ToFloat(fallback):fallback;}
    std::int32_t ReadInt(std::uint32_t,std::string_view k,std::int32_t fallback)override{const auto* a=task_config.FindAttribute(k);if(!a)return fallback;if(const auto* f=std::get_if<float>(&a->value))return XmlFloatToInt(std::bit_cast<unsigned>(*f));return std::bit_cast<std::int32_t>(a->ToInt(std::bit_cast<unsigned>(fallback)));}
};
EffectRumpShadow::EffectRumpShadow(EffectStrip& s,const BinaryXmlNode& n,EffectTextures& t,EffectObjectCounts& c,QueueChild q):impl_(std::make_unique<Impl>(s,n,t,c,std::move(q))){}
EffectRumpShadow::EffectRumpShadow(EffectBillboard& s,const BinaryXmlNode& n,EffectTextures& t,EffectObjectCounts& c,QueueChild q):impl_(std::make_unique<Impl>(s,n,t,c,std::move(q))){}
EffectRumpShadow::EffectRumpShadow(EffectCylinder& s,const BinaryXmlNode& n,EffectTextures& t,EffectObjectCounts& c,QueueChild q):impl_(std::make_unique<Impl>(s,n,t,c,std::move(q))){}
EffectRumpShadow::EffectRumpShadow(EffectClump& s,const BinaryXmlNode& n,EffectTextures& t,EffectObjectCounts& c,QueueChild q):impl_(std::make_unique<Impl>(s,n,t,c,std::move(q))){}
EffectRumpShadow::~EffectRumpShadow()=default;
void EffectRumpShadow::Configure(const BinaryXmlNode& n){Require(!impl_->initialized&&n.name=="RumpShahdowTask","invalid shadow task configuration");impl_->task_config=n;impl_->configured=RumpShahdowTask::LoadConfig(impl_->state,1,*impl_);Require(impl_->configured,"shadow configuration failed");}
void EffectRumpShadow::Initialize(){
    Require(impl_->configured&&!impl_->initialized,"invalid shadow initialization");
    try{(void)RumpShahdowTask::InitializeShadows(impl_->state,*impl_);impl_->initialized=true;}
    catch(...){impl_->order.clear();impl_->records.clear();impl_->state.words[18]=0;throw;}
}
void EffectRumpShadow::Activate(){Require(impl_->initialized,"shadow task not initialized");(void)RumpShahdowTask::ActivateShadows(impl_->state,*impl_);}
void EffectRumpShadow::Advance(float elapsed){Require(impl_->initialized&&std::isfinite(elapsed)&&elapsed>=0,"invalid shadow update");(void)RumpShahdowTask::Update(impl_->state,elapsed,*impl_);}
void EffectRumpShadow::AdvanceChildren(double elapsed){
    Require(std::isfinite(elapsed)&&elapsed>=0,"invalid shadow object update");
    for(auto& child:impl_->children)if(child.queued)
        std::visit([&](auto& visual){visual->Advance(elapsed);},child.visual);
}
void EffectRumpShadow::SetSceneCamera(const RenderCamera& camera){
    if(!std::holds_alternative<EffectBillboard*>(impl_->source))return;
    impl_->camera=camera;
    for(auto& child:impl_->children)std::get<std::unique_ptr<EffectBillboard>>(child.visual)->SetSceneCamera(camera);
}
void EffectRumpShadow::Stop(){if(impl_->initialized){(void)RumpShahdowTask::Stop(impl_->state,*impl_);impl_->initialized=false;}}
std::size_t EffectRumpShadow::ChildCount()const{return impl_->children.size();}
EffectRumpShadow::ChildVisual EffectRumpShadow::Child(std::size_t i)const{
    const auto& slot=impl_->children.at(i);
    if(const auto* billboard=std::get_if<std::unique_ptr<EffectBillboard>>(&slot.visual)){
        const auto& v=**billboard;
        return {v.Mesh(),v.Transform(),v.RenderState(),v.Appearance(),v.Visible()};
    }
    if(const auto* cylinder=std::get_if<std::unique_ptr<EffectCylinder>>(&slot.visual)){
        const auto& v=**cylinder;
        EffectRenderState state;
        state.destination=v.Additive()?EffectBlendFactor::one:EffectBlendFactor::inverse_source_alpha;
        return {v.Mesh(),slot.matrix,state,v.Appearance(),v.Visible()};
    }
    const auto& v=*std::get<std::unique_ptr<EffectStrip>>(slot.visual);
    return {v.Mesh(),slot.matrix,v.RenderState(),v.Appearance(),v.Visible()};
}
const EffectClump* EffectRumpShadow::ClumpChild(std::size_t i)const{
    const auto* clump=std::get_if<std::unique_ptr<EffectClump>>(&impl_->children.at(i).visual);
    return clump?clump->get():nullptr;
}
bool EffectRumpShadow::ChildQueued(std::size_t i)const{return impl_->children.at(i).queued;}
}
