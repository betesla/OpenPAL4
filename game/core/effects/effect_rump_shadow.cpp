#include "core/effects/effect_rump_shadow.h"
#include "core/effects/effect_transform.h"
#include "core/tasks/rump_shahdow_task.h"
#include "core/resources/xml_float_to_int.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
namespace {
void Require(bool v,const char* m){if(!v)throw std::logic_error(m);}
constexpr std::uint32_t owner=0x1000,first_child=0x2000,stride=0x100;
}
struct EffectRumpShadow::Impl final:IRumpShahdowTaskRuntime,IRumpShahdowConfigRuntime {
    struct Slot {std::unique_ptr<EffectStrip> strip;std::array<float,16> matrix=IdentityEffectMatrix();bool queued{};};
    EffectStrip& source;BinaryXmlNode source_config,task_config;EffectTextures& textures;EffectObjectCounts& counts;QueueChild queue;
    RumpShahdowTaskState state{};std::vector<Slot> children;std::vector<std::uint32_t> order;std::map<std::uint32_t,RumpShahdowRecord> records;
    std::uint32_t next_record=1;bool configured{},initialized{};
    Impl(EffectStrip& s,const BinaryXmlNode& config,EffectTextures& t,EffectObjectCounts& c,QueueChild q):source(s),source_config(config),textures(t),counts(c),queue(std::move(q)){
        Require(source_config.name=="StripObject"&&bool(queue),"shadow source or Dialog queue missing");RumpShahdowTask::Construct(state,0,*this);state.words[16]=owner;
    }
    ~Impl(){if(initialized)(void)RumpShahdowTask::Stop(state,*this);(void)RumpShahdowTask::Destroy(state,*this);}
    std::size_t Index(std::uint32_t token)const{Require(token>=first_child&&(token-first_child)%stride==0,"invalid shadow child");const auto i=(token-first_child)/stride;Require(i<children.size(),"unknown shadow child");return i;}
    EffectStrip& Strip(std::uint32_t token){return token==owner?source:*children.at(Index(token)).strip;}
    std::uint32_t ObjectForFacet(std::uint32_t facet,std::string_view name){
        if(source.TaskFacet(owner,name)==facet)return owner;
        for(std::size_t i=0;i<children.size();++i){const auto id=first_child+static_cast<unsigned>(i)*stride;if(children[i].strip->TaskFacet(id,name)==facet)return id;}
        throw std::logic_error("unknown shadow facet");
    }
    void ConstructBase(RumpShahdowTaskState&)override{} void DestroyBase(RumpShahdowTaskState&)override{}
    void FreeCollectionStorage(RumpShahdowTaskState&)override{Require(order.empty()&&records.empty(),"shadow records still live");}
    std::uint32_t ResolveFacet(std::uint32_t o,std::string_view n)override{return Strip(o).TaskFacet(o,n);}
    void PrepareOwner(std::uint32_t o)override{Require(o==owner,"foreign shadow source");}
    RumpShahdowColor ReadColor(std::uint32_t f)override{return Strip(ObjectForFacet(f,"ChangeColorTask")).Color();}
    void WriteColor(std::uint32_t f,const RumpShahdowColor& c)override{Strip(ObjectForFacet(f,"ChangeColorTask")).SetColor(c);}
    bool ValidateCount(std::uint32_t f,std::int32_t n)override{
        Require(f==source.TaskFacet(owner,"RumpShahdowTask")&&n>=0&&n<=1024,"invalid shadow pool request");
        if(children.empty()){
            std::vector<Slot> created;
            for(int i=0;i<n;++i){Slot slot;slot.strip=std::make_unique<EffectStrip>(source_config,textures,counts);created.push_back(std::move(slot));}
            children=std::move(created);
        }
        return true;
    }
    std::uint32_t CreateChild(std::uint32_t f,std::int32_t i)override{Require(f==source.TaskFacet(owner,"RumpShahdowTask"),"foreign shadow pool");return i>=0&&static_cast<std::size_t>(i)<children.size()?first_child+static_cast<unsigned>(i)*stride:0;}
    std::uint32_t AllocateRecord(std::uint32_t bytes)override{Require(bytes==sizeof(RumpShahdowRecord),"invalid shadow record size");const auto id=next_record++;records.emplace(id,RumpShahdowRecord{});return id;}
    void FreeRecord(std::uint32_t p)override{Require(records.erase(p)==1,"unknown shadow record");}
    RumpShahdowRecord ReadRecord(std::uint32_t p)override{return records.at(p);}
    void WriteRecord(std::uint32_t p,const RumpShahdowRecord& r)override{records.at(p)=r;}
    void AppendRecord(RumpShahdowTaskState&,std::uint32_t p)override{order.push_back(p);}
    std::uint32_t RecordCount(const RumpShahdowTaskState&)override{return static_cast<std::uint32_t>(order.size());}
    std::uint32_t RecordAt(const RumpShahdowTaskState&,std::uint32_t i)override{return order.at(i);}
    std::uint32_t MoveLastRecordToFront(RumpShahdowTaskState&)override{Require(!order.empty(),"empty shadow pool");std::rotate(order.begin(),order.end()-1,order.end());return order.front();}
    void ClearRecords(RumpShahdowTaskState&)override{order.clear();}
    void SetShowFacet(std::uint32_t f,bool v)override{Strip(ObjectForFacet(f,"ShowobjTask")).Show(v);}
    void DispatchChildEvent(std::uint32_t c,bool retiring)override{const auto i=Index(c);queue(i,!retiring);children[i].queued=!retiring;}
    RumpShahdowTransform ReadOwnerTransform(std::uint32_t o)override{Require(o==owner,"foreign shadow source");return source.Transform();}
    std::uint32_t ChildFrame(std::uint32_t c)override{(void)Index(c);return c;}
    bool FrameHasParent(std::uint32_t c)override{(void)Index(c);return false;}
    void RemoveFrameChild(std::uint32_t)override{throw std::logic_error("shadow frame is not parented");}
    void FrameSetIdentity(std::uint32_t c)override{children.at(Index(c)).matrix=IdentityEffectMatrix();}
    void FrameApplyTransform(std::uint32_t c,const RumpShahdowTransform& m)override{children.at(Index(c)).matrix=m;}
    void FrameUpdateObjects(std::uint32_t c)override{(void)Index(c);}
    std::int32_t FloatToInt(double v)override{return !std::isfinite(v)||v<-2147483648.0||v>=2147483648.0?std::numeric_limits<std::int32_t>::min():static_cast<std::int32_t>(v);}
    float ReadFloat(std::uint32_t,std::string_view k,float fallback)override{const auto* a=task_config.FindAttribute(k);return a?a->ToFloat(fallback):fallback;}
    std::int32_t ReadInt(std::uint32_t,std::string_view k,std::int32_t fallback)override{const auto* a=task_config.FindAttribute(k);if(!a)return fallback;if(const auto* f=std::get_if<float>(&a->value))return XmlFloatToInt(std::bit_cast<unsigned>(*f));return std::bit_cast<std::int32_t>(a->ToInt(std::bit_cast<unsigned>(fallback)));}
};
EffectRumpShadow::EffectRumpShadow(EffectStrip& s,const BinaryXmlNode& n,EffectTextures& t,EffectObjectCounts& c,QueueChild q):impl_(std::make_unique<Impl>(s,n,t,c,std::move(q))){}
EffectRumpShadow::~EffectRumpShadow()=default;
void EffectRumpShadow::Configure(const BinaryXmlNode& n){Require(!impl_->initialized&&n.name=="RumpShahdowTask","invalid shadow task configuration");impl_->task_config=n;impl_->configured=RumpShahdowTask::LoadConfig(impl_->state,1,*impl_);Require(impl_->configured,"shadow configuration failed");}
void EffectRumpShadow::Initialize(){
    Require(impl_->configured&&!impl_->initialized,"invalid shadow initialization");
    try{(void)RumpShahdowTask::InitializeShadows(impl_->state,*impl_);impl_->initialized=true;}
    catch(...){impl_->order.clear();impl_->records.clear();impl_->state.words[18]=0;throw;}
}
void EffectRumpShadow::Activate(){Require(impl_->initialized,"shadow task not initialized");(void)RumpShahdowTask::ActivateShadows(impl_->state,*impl_);}
void EffectRumpShadow::Advance(float elapsed){Require(impl_->initialized&&std::isfinite(elapsed)&&elapsed>=0,"invalid shadow update");(void)RumpShahdowTask::Update(impl_->state,elapsed,*impl_);}
void EffectRumpShadow::AdvanceChildren(double elapsed){Require(std::isfinite(elapsed)&&elapsed>=0,"invalid shadow object update");for(auto& child:impl_->children)if(child.queued)child.strip->Advance(elapsed);}
void EffectRumpShadow::Stop(){if(impl_->initialized){(void)RumpShahdowTask::Stop(impl_->state,*impl_);impl_->initialized=false;}}
std::size_t EffectRumpShadow::ChildCount()const{return impl_->children.size();}
const EffectStrip& EffectRumpShadow::Child(std::size_t i)const{return *impl_->children.at(i).strip;}
const std::array<float,16>& EffectRumpShadow::ChildTransform(std::size_t i)const{return impl_->children.at(i).matrix;}
bool EffectRumpShadow::ChildQueued(std::size_t i)const{return impl_->children.at(i).queued;}
}
