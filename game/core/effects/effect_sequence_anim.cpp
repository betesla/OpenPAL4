#include "core/effects/effect_sequence_anim.h"
#include "core/tasks/sequence_anim_configuration.h"
#include "core/tasks/sequence_anim_control.h"
#include "core/tasks/sequence_anim_properties.h"
#include "core/tasks/sequence_anim_updater.h"
#include "core/tasks/sequence_anim_playback_facet.h"
#include "core/tasks/sequence_anim_playback_mode.h"
#include "core/tasks/sequence_anim_queue.h"
#include "core/tasks/sequence_anim_task_slot_resolver.h"
#include "core/effects/rtk_prt_std_atomic_control.h"
#include "core/effects/effect_base_access.h"
#include "core/effects/effect_visual_object.h"
#include "core/resources/xml_float_to_int.h"
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <ostream>
#include <stdexcept>

namespace pal4::portable {
namespace { void Require(bool v,const char* m){if(!v)throw std::logic_error(m);} }
struct EffectSequenceAnim::Impl final : ISequenceAnimObjectRuntime,ISequenceAnimConfigurationRuntime,
    ISequenceAnimUpdateRuntime,ISequenceAnimControlRuntime,ISequenceAnimPlaybackFacetRuntime,ISequenceAnimPlaybackModeRuntime {
    static constexpr unsigned system=0x10000,resource=0x20000,geometry=0x2000;
    BinaryXmlNode node; EffectTextures& textures; EffectObjectCounts& counts;
    SequenceAnimObjectState state{}; EffectVisualObjectState staging{};
    std::shared_ptr<const EffectTexture> texture; std::unique_ptr<EffectBillboard> board;
    bool constructed{},camera_bound{};
    struct Properties final:ISequenceAnimPropertiesRuntime {
        Impl& p;explicit Properties(Impl& v):p(v){}
        unsigned ReadWord(unsigned a)override{return p.ReadWord(a);}
        void WriteWord(unsigned a,unsigned v)override{p.WriteWord(a,v);}
        unsigned InitializeTransform(unsigned a)override{p.InitializeTransform(a);return 1;}
        std::uint8_t SetGeometryColor(unsigned g,unsigned c)override{p.SetColor(g,c);return 1;}
    } properties{*this};
    Impl(const BinaryXmlNode& n,EffectTextures& t,EffectObjectCounts& c):node(n),textures(t),counts(c){
        SequenceAnimObject::Construct(state,*this);constructed=true;state.words[4]=system;++counts.created;
        try {Require(SequenceAnimConfiguration::Load(state,1,*this),"sequence animation configuration failed");}
        catch(...){board.reset();SequenceAnimObject::Destroy(state,*this);constructed=false;throw;}
    }
    ~Impl(){board.reset();if(constructed)SequenceAnimObject::Destroy(state,*this);}
    unsigned SystemInstance()override{return system;}
    unsigned ReadWord(unsigned a)override{
        if(a==system+164)return counts.cylinders;
        if(a>=resource&&a<resource+sizeof(staging)){unsigned o=a-resource,v{};if(board)return board->VisualWord(o);std::memcpy(&v,reinterpret_cast<char*>(&staging)+o,4);return v;}
        if(a==geometry+28)return std::bit_cast<unsigned>(board->CollectionColor());
        if(a==geometry+8)return 0;
        throw std::logic_error("sequence animation invalid read");
    }
    void WriteWord(unsigned a,unsigned v)override{if(a==system+164){counts.cylinders=v;return;}WriteResourceWord(a,v);}
    int ReadInt(unsigned,std::string_view k,int f)override{const auto* a=node.FindAttribute(k);if(!a)return f;if(const auto* v=std::get_if<float>(&a->value))return XmlFloatToInt(std::bit_cast<unsigned>(*v));Require(!std::holds_alternative<std::string>(a->value),"sequence numeric attribute is text");return std::bit_cast<int>(a->ToInt(std::bit_cast<unsigned>(f)));}
    float ReadFloat(unsigned,std::string_view k,float f)override{const auto* a=node.FindAttribute(k);if(!a)return f;Require(!std::holds_alternative<std::string>(a->value),"sequence numeric attribute is text");const auto v=a->ToFloat(f);Require(std::isfinite(v),"sequence numeric attribute is nonfinite");return v;}
    std::string ReadString(unsigned,std::string_view k,std::string_view f)override{const auto* a=node.FindAttribute(k);if(!a)return std::string(f);const auto* s=std::get_if<std::string>(&a->value);Require(s!=nullptr,"sequence string attribute is numeric");return *s;}
    unsigned FindTexture(std::string_view)override{return 0;}
    unsigned LoadTexture(std::string_view p)override{texture=textures.Load(p);return texture?1:0;}
    int TextureWidth(unsigned)override{return static_cast<int>(texture->image.width);}
    int TextureHeight(unsigned)override{return static_cast<int>(texture->image.height);}
    int Ftol(float v)override{return Ftol(double(v));}
    int Ftol(double v)override{return !std::isfinite(v)||v<-2147483648.0||v>=2147483648.0?std::numeric_limits<int>::min():static_cast<int>(v);}
    unsigned AllocateResource(unsigned bytes)override{Require(bytes==sizeof(staging)&&!board,"sequence resource allocation");return resource;}
    void WriteResourceWord(unsigned a,unsigned v)override{Require(a>=resource&&a+4<=resource+sizeof(staging)&&!(a%4),"sequence resource word");if(board)board->SetVisualWord(a-resource,v);else std::memcpy(reinterpret_cast<char*>(&staging)+a-resource,&v,4);}
    void WriteResourceByte(unsigned a,std::uint8_t v)override{Require(!board&&a>=resource&&a<resource+sizeof(staging),"sequence resource byte");reinterpret_cast<std::uint8_t*>(&staging)[a-resource]=v;}
    bool InitializeResource(unsigned a,unsigned t,float w,float h,bool blend,bool axis,bool center)override{Require(a==resource&&t&&texture&&w>0&&h>0,"sequence visual initialization");board=std::make_unique<EffectBillboard>(texture,textures,counts,std::array<float,2>{w,h},blend,axis,center);return true;}
    void InitializeTransform(unsigned a)override{Require(a==resource&&board,"sequence transform owner");board->InitializeVisualTransform();}
    unsigned Geometry(unsigned a)override{Require(a==resource&&board,"sequence geometry owner");return board->VisualWord(48);}
    void SetColor(unsigned g,unsigned c)override{Require(g==geometry&&board,"sequence color geometry");board->SetCollectionColor(std::bit_cast<std::array<std::uint8_t,4>>(c));}
    void UpdateGeometry(unsigned g,const std::array<unsigned,4>& uv)override{Require(g==geometry&&board,"sequence UV geometry");board->SetVisualUV(uv);}
    void DeinitializeResource(unsigned)override{board.reset();}
    void FreeResource(unsigned)override{}
    unsigned ReadColor(const SequenceAnimObjectState& s)override{std::array<std::uint8_t,4> c{};(void)SequenceAnimProperties::GetColor(s,c,properties);return std::bit_cast<unsigned>(c);}
    void SetColor(SequenceAnimObjectState& s,unsigned c)override{(void)SequenceAnimProperties::SetColor(s,std::bit_cast<std::array<std::uint8_t,4>>(c),properties);}
    unsigned SystemResource(unsigned owner)override{Require(owner==state.words[4],"sequence system owner");return camera_bound?1:0;}
    void UpdateState(unsigned a,double dt,unsigned)override{Require(a==resource&&board,"sequence update owner");board->UpdateVisual(dt);}
    void StopPlaybackFacet(SequenceAnimObjectState& s)override{(void)SequenceAnimPlaybackFacet::Stop(s,*this);}
    unsigned WorldForClump(unsigned)override{return 0;}
    std::uint8_t RemoveClump(unsigned,unsigned)override{throw std::logic_error("sequence world is not bound");}
    void QueryPlayback(unsigned v,unsigned o,int& r,int& g,int& b,int& a)override{Require(v==state.words[9]&&o==36,"sequence playback facet");auto c=std::bit_cast<std::array<std::uint8_t,4>>(ReadColor(state));r=c[0];g=c[1];b=c[2];a=c[3];}
    double Duration(const SequenceAnimObjectState&)override{return EffectBaseAccess::DefaultFactor();}
    void ProcessEvent(unsigned,SequenceAnimObjectState&)override{throw std::logic_error("sequence retirement queue is not bound");}
    unsigned DeletingDestroy(SequenceAnimObjectState&,unsigned)override{throw std::logic_error("sequence deletion queue is not bound");}
};
EffectSequenceAnim::EffectSequenceAnim(const BinaryXmlNode& n,EffectTextures& t,EffectObjectCounts& c):impl_(std::make_unique<Impl>(n,t,c)){}
EffectSequenceAnim::~EffectSequenceAnim()=default;
void EffectSequenceAnim::Show(bool v){if(v)(void)RtkPrtStdAtomicControl::EnablePlaybackStatus(impl_->state.words[1]);else (void)SequenceAnimPlaybackFacet::Stop(impl_->state,*impl_);}
std::array<float,3> EffectSequenceAnim::Scale()const{std::array<unsigned,3> b{};(void)SequenceAnimProperties::GetScale(impl_->state,b,impl_->properties);return std::bit_cast<std::array<float,3>>(b);}
void EffectSequenceAnim::SetScale(std::array<float,3> v,bool r){(void)SequenceAnimProperties::SetScale(impl_->state,v[0],v[1],r,0,impl_->properties);}
std::array<float,3> EffectSequenceAnim::Position()const{std::array<unsigned,3> b{};(void)SequenceAnimProperties::GetPosition(impl_->state,b,impl_->properties);return std::bit_cast<std::array<float,3>>(b);}
void EffectSequenceAnim::SetPosition(std::array<float,3> v,bool r){(void)SequenceAnimProperties::SetPosition(impl_->state,v,r,0,impl_->properties);}
std::array<float,3> EffectSequenceAnim::Rotation()const{std::array<unsigned,3> b{};(void)SequenceAnimProperties::GetRotation(impl_->state,b,0,impl_->properties);return std::bit_cast<std::array<float,3>>(b);}
void EffectSequenceAnim::SetRotation(std::array<float,3> v,bool r){(void)SequenceAnimProperties::SetRotation(impl_->state,v[0],r,0,impl_->properties);}
unsigned EffectSequenceAnim::TaskFacet(unsigned owner,std::string_view task)const{unsigned facet{};(void)SequenceAnimTaskSlotResolver::Resolve(owner,task,facet);return facet;}
void EffectSequenceAnim::BindMessageParent(std::uint32_t owner){
    Require(owner!=0,"sequence animation message parent is missing");
    impl_->state.words[4]=owner;
}
void EffectSequenceAnim::QueueMessage(std::uint32_t id,std::uint32_t opaque,ISequenceAnimQueueRuntime& queue){
    (void)SequenceAnimQueue::Add(impl_->state,id,opaque,queue);
}
std::array<std::uint8_t,4> EffectSequenceAnim::Color()const{std::array<std::uint8_t,4> c{};(void)SequenceAnimProperties::GetColor(impl_->state,c,impl_->properties);return c;}
void EffectSequenceAnim::SetColor(std::array<std::uint8_t,4> c){(void)SequenceAnimProperties::SetColor(impl_->state,c,impl_->properties);}
void EffectSequenceAnim::SetColorMode(std::uint8_t){}
void EffectSequenceAnim::Reset(){(void)SequenceAnimControl::Reset(impl_->state,*impl_);}
void EffectSequenceAnim::Advance(double dt){SequenceAnimUpdater::Update(impl_->state,dt,*impl_);}
void EffectSequenceAnim::SetTimedMode(bool v){SequenceAnimPlaybackMode::Set(impl_->state,v,*impl_);}
void EffectSequenceAnim::SetSceneCamera(const RenderCamera& c){impl_->board->SetSceneCamera(c);impl_->camera_bound=true;}
void EffectSequenceAnim::SetParentTransform(const std::array<float,16>& m){impl_->board->SetParentTransform(m);}
bool EffectSequenceAnim::Visible()const{return (impl_->state.words[1]&255)&&(impl_->state.words[1]>>24);}
double EffectSequenceAnim::Duration()const{return EffectBaseAccess::DefaultFactor();}
const Scene& EffectSequenceAnim::Mesh()const{return impl_->board->Mesh();}
const std::array<float,16>& EffectSequenceAnim::Transform()const{return impl_->board->Transform();}
EffectRenderState EffectSequenceAnim::RenderState()const{return impl_->board->RenderState();}
std::vector<DrawAppearance> EffectSequenceAnim::Appearance()const{const auto c=Color();std::array<float,4> rgba{};for(unsigned i=0;i<4;++i)rgba[i]=float(c[i])/255.f;return std::vector<DrawAppearance>(Mesh().draws.size(),{Visible(),rgba});}
void EffectSequenceAnim::WriteReport(std::ostream& o)const{o<<"{\"class\":\"SequnceAnimObject\",\"visible\":"<<(Visible()?"true":"false")<<'}';}
}
