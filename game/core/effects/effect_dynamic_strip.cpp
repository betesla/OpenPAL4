#include "core/effects/effect_dynamic_strip.h"
#include "core/effects/effect_transform.h"
#include "core/objects/object_memory.h"
#include "core/scene/world.h"
#include "core/effects/dynamic_strip_object.h"
#include "core/effects/dynamic_strip_object_config.h"
#include "core/effects/dynamic_strip_object_facets.h"
#include "core/effects/dynamic_strip_object_update.h"
#include "core/effects/dynamic_strip_object_render.h"
#include "core/tasks/dynamic_strip_task_slot_resolver.h"
#include "core/effects/dynamic_strip_revolute_frame.h"
#include "core/resources/xml_float_to_int.h"
#include <bit>
#include <cmath>
#include <map>
#include <stdexcept>

namespace pal4::portable {
namespace {
void Require(bool v,const char* message){if(!v)throw std::logic_error(message);}
void Finite(const std::array<float,3>& v){for(float n:v)Require(std::isfinite(n),"nonfinite DynamicStrip transform");}
}
struct EffectDynamicStrip::Impl final:IDynamicStripObjectRuntime,IDynamicStripObjectConfigRuntime,
    IStripVisualBlockRuntime,IDynamicStripCleanupRuntime,IDynamicStripObjectUpdateRuntime,
    IDynamicStripVisualUpdateRuntime,IDynamicStripTransformRuntime,IDynamicStripVisibilityRuntime,
    IDynamicStripVisualRenderRuntime {
    struct Frame{EffectMatrix local=IdentityEffectMatrix();std::uint32_t parent{};};
    ObjectMemory memory;DynamicStripObjectState state{};EffectTextures& textures;EffectObjectCounts& counts;
    BinaryXmlNode document;std::shared_ptr<const EffectTexture> texture;std::map<std::uint32_t,Frame> frames;
    std::uint32_t next_frame{0x70000000u},counter{};EffectMatrix parent=IdentityEffectMatrix(),world=IdentityEffectMatrix();
    mutable Scene mesh;mutable std::vector<DynamicStripIm3DVertex> vertices;bool constructed{};
    static constexpr std::uint32_t system=0x80000000u;
    Impl(const BinaryXmlNode& n,EffectTextures& t,EffectObjectCounts& c):textures(t),counts(c),document(n){
        Require(n.name=="DynamicStripObject","wrong DynamicStrip configuration");
        (void)DynamicStripObject::Construct(state,0u,0u,*this);constructed=true;
        try{Require(DynamicStripObjectConfiguration::Load(state,1u,*this)!=0 && (state.words[1]&255u),"DynamicStrip setup failed");++counts.cylinders;++counts.created;}
        catch(...){DynamicStripObject::Destroy(state,*this);constructed=false;throw;}
    }
    ~Impl(){if(constructed){DynamicStripObject::Destroy(state,*this);--counts.cylinders;}}
    StripVisualBlockView Block(){return {std::span{state.words}.subspan<13,34>()};}
    StripVisualBlockConstView Block()const{return {std::span{state.words}.subspan<13,34>()};}
    std::uint32_t Allocate(std::uint32_t n)override{return memory.Allocate(n);}
    std::uint32_t SystemInstance()override{return system;}
    std::uint32_t ReadWord(std::uint32_t a)override{return a==system+164u?counter:memory.ReadDword(a);}
    void WriteWord(std::uint32_t a,std::uint32_t v)override{if(a==system+164u)counter=v;else memory.WriteDword(a,v);}
    void Free(std::uint32_t a)override{if(a)(void)memory.Free(a);}
    void ReleaseRange(std::uint32_t,std::uint32_t)override{}
    void CleanupConfig(DynamicStripObjectState&)override{Free(state.words[41]);}
    void FreeObject(DynamicStripObjectState&)override{throw std::logic_error("DynamicStrip owned by sequence");}
    void CleanupResources(DynamicStripObjectState&)override{(void)DynamicStripObjectConfiguration::CleanupVisual(Block(),*this);}
    void CleanupResources(StripVisualBlockView b)override{(void)DynamicStripObjectConfiguration::CleanupVisual(b,*this);}
    const BinaryXmlAttribute* Attribute(std::uint32_t d,std::string_view name)const{Require(d==1u,"foreign DynamicStrip document");return document.FindAttribute(name);}
    std::string_view ReadTextureName(std::uint32_t d,std::string_view name,std::uint32_t)override{const auto* a=Attribute(d,name);if(!a)return {};const auto* s=std::get_if<std::string>(&a->value);Require(s!=nullptr,"invalid DynamicStrip texture name");return *s;}
    std::int32_t ReadInt(std::uint32_t d,std::string_view name,std::int32_t fallback)override{const auto* a=Attribute(d,name);if(!a)return fallback;if(const auto* f=std::get_if<float>(&a->value))return XmlFloatToInt(std::bit_cast<std::uint32_t>(*f));return std::bit_cast<std::int32_t>(a->ToInt(std::bit_cast<std::uint32_t>(fallback)));}
    float ReadFloat(std::uint32_t d,std::string_view name,float fallback)override{const auto* a=Attribute(d,name);return a?a->ToFloat(fallback):fallback;}
    std::uint32_t FindTexture(std::string_view)override{return 0u;}
    std::uint32_t LoadTexture(std::string_view path)override{constexpr std::string_view prefix="gamedata\\effect\\tex\\";Require(path.starts_with(prefix),"foreign DynamicStrip texture path");texture=textures.Load(path);return texture?1u:0u;}
    void ReleaseTexture(std::uint32_t t)override{Require(t==1u && bool(texture),"foreign DynamicStrip temporary texture");}
    void ReleaseTexturePath(std::string_view)override{}
    void UpdateFrameProperties(DynamicStripObjectState&)override{DynamicStripObjectConfiguration::UpdateFrameProperties(Block(),*this);}
    void UpdateFrameProperties(StripVisualBlockView b)override{DynamicStripObjectConfiguration::UpdateFrameProperties(b,*this);}
    void CleanupCollection(DynamicStripObjectState&)override{DynamicStripObjectConfiguration::ClearNonHookSegments(Block(),*this);}
    bool VisualSetup(DynamicStripObjectState&,std::uint32_t t,float width,float life)override{return DynamicStripObjectConfiguration::VisualSetup(Block(),t,width,life,*this)!=0;}
    void TextureSize(std::uint32_t t,std::uint32_t& w,std::uint32_t& h)override{Require(t==1u && bool(texture),"DynamicStrip texture absent");w=texture->image.width;h=texture->image.height;}
    void AddTextureReference(std::uint32_t t)override{Require(t==1u && bool(texture),"foreign DynamicStrip texture");}
    std::uint32_t CreateFrame()override{const auto id=next_frame++;frames.emplace(id,Frame{});return id;}
    void SetFrameIdentity(std::uint32_t f)override{frames.at(f).local=IdentityEffectMatrix();}
    void Combine(std::uint32_t f,const EffectMatrix& m,int mode){Require(mode==0 || mode==2,"DynamicStrip frame combine");auto& v=frames.at(f).local;v=mode==0?m:MultiplyEffectMatrices(m,v);}
    void ScaleFrame(std::uint32_t f,DynamicStripVector v,int mode)override{auto m=IdentityEffectMatrix();m[0]=v.x;m[5]=v.y;m[10]=v.z;Combine(f,m,mode);}
    void RotateFrame(std::uint32_t f,DynamicStripVector axis,float angle,int mode)override{std::array<float,3> v{axis.x*angle,axis.y*angle,axis.z*angle};Combine(f,InstanceMatrix({0,0,0},v),mode);}
    void TranslateFrame(std::uint32_t f,DynamicStripVector v,int mode)override{auto m=IdentityEffectMatrix();m[12]=v.x;m[13]=v.y;m[14]=v.z;Combine(f,m,mode);}
    void UpdateFrameObjects(std::uint32_t f)override{(void)frames.at(f);if(f==state.words[27])world=FrameWorld(f);}
    void AddChildFrame(std::uint32_t p,std::uint32_t c)override{(void)frames.at(p);frames.at(c).parent=p;}
    EffectMatrix FrameWorld(std::uint32_t f)const{const auto& frame=frames.at(f);return frame.parent?MultiplyEffectMatrices(FrameWorld(frame.parent),frame.local):MultiplyEffectMatrices(parent,frame.local);}
    std::array<float,3> FramePosition(std::uint32_t f)override{const auto m=FrameWorld(f);return {m[12],m[13],m[14]};}
    std::uint32_t FirstNode(std::uint32_t s)override{return ReadWord(s);}
    std::uint32_t NextNode(std::uint32_t n)override{return ReadWord(n);}
    void UnlinkNode(std::uint32_t n)override{const auto next=ReadWord(n),prev=ReadWord(n+4u);WriteWord(prev,next);WriteWord(next+4u,prev);}
    void FreeNode(std::uint32_t n)override{Free(n);}
    std::uint32_t DestroyTexture(std::uint32_t t)override{Require(t==1u,"foreign DynamicStrip texture");texture.reset();return 1u;}
    std::uint32_t DestroyFrame(std::uint32_t f)override{Require(frames.erase(f)==1u,"foreign DynamicStrip frame");return 1u;}
    float RemainingLife(std::uint32_t n)override{return std::bit_cast<float>(ReadWord(n+32u));}
    void SetRemainingLife(std::uint32_t n,float f)override{WriteWord(n+32u,std::bit_cast<std::uint32_t>(f));}
    void RemoveNode(std::uint32_t n)override{UnlinkNode(n);FreeNode(n);}
    void InsertFront(std::uint32_t s,const DynamicStripSegment& segment)override{
        const auto first=ReadWord(s),previous=ReadWord(first+4u),n=Allocate(36u);WriteWord(n,first);WriteWord(n+4u,previous);WriteWord(first+4u,n);WriteWord(previous,n);
        const auto words=std::bit_cast<std::array<std::uint32_t,7>>(segment);for(unsigned i=0;i<7u;++i)WriteWord(n+8u+i*4u,words[i]);
    }
    std::uint8_t UpdateVisual(DynamicStripObjectState&,double d,std::uint8_t mode)override{return DynamicStripObjectUpdater::UpdateVisual(Block(),d,mode,*this);}
    std::uint8_t UpdateFrame(DynamicStripObjectState& s)override{UpdateFrameProperties(s);return 1u;}
    void Deactivate(DynamicStripObjectState& s)override{(void)DynamicStripVisibilityFacet::Deactivate(s);}
    std::vector<DynamicStripSegment> Segments(std::uint32_t s)override{std::vector<DynamicStripSegment> out;for(auto n=FirstNode(s);n!=s;n=NextNode(n)){std::array<std::uint32_t,7> words{};for(unsigned i=0;i<7;++i)words[i]=ReadWord(n+8u+i*4u);out.push_back(std::bit_cast<DynamicStripSegment>(words));}return out;}
    std::uint32_t TextureRaster(std::uint32_t t)override{Require(t==1u,"foreign DynamicStrip raster");return t;}
    std::uint32_t GetRenderState(std::uint32_t)override{return 0u;}
    void SetRenderState(std::uint32_t,std::uint32_t)override{}
    std::uint32_t GetDeviceState(std::uint32_t)override{return 0u;}
    void SetDeviceState(std::uint32_t,std::uint32_t)override{}
    void Transform(const std::vector<DynamicStripIm3DVertex>& v,std::uint32_t flags)override{Require(flags==29u,"DynamicStrip vertex flags");vertices=v;}
    void RenderIndexed(std::uint32_t primitive,const std::vector<std::uint16_t>& indices)override{
        Require(primitive==3u,"DynamicStrip primitive");mesh.vertices.clear();for(auto i:indices){const auto& v=vertices.at(i);mesh.vertices.push_back({{v.x,v.y,v.z},{v.u,v.v},{0,0},{float((v.color>>16)&255u)/255.f,float((v.color>>8)&255u)/255.f,float(v.color&255u)/255.f,float(v.color>>24)/255.f}});}mesh.draws.clear();if(!mesh.vertices.empty())mesh.draws.push_back({0,static_cast<unsigned>(mesh.vertices.size()),0,-1,{1,1,1,1}});
    }
    void End()override{}
};
EffectDynamicStrip::EffectDynamicStrip(const BinaryXmlNode& n,EffectTextures& t,EffectObjectCounts& c):impl_(std::make_unique<Impl>(n,t,c)){}
EffectDynamicStrip::~EffectDynamicStrip()=default;
void EffectDynamicStrip::Show(bool value){if(value)(void)DynamicStripVisibilityFacet::Activate(impl_->state,*impl_);else(void)DynamicStripVisibilityFacet::Deactivate(impl_->state);}
std::array<float,3> EffectDynamicStrip::Scale()const{std::array<std::uint32_t,3> v{};(void)DynamicStripTransformFacet::GetScale(impl_->state,v);return std::bit_cast<std::array<float,3>>(v);}
void EffectDynamicStrip::SetScale(std::array<float,3> v,bool relative){Finite(v);(void)DynamicStripTransformFacet::SetScale(impl_->state,v,relative,*impl_);}
std::array<float,3> EffectDynamicStrip::Position()const{std::array<std::uint32_t,3> v{};(void)DynamicStripTransformFacet::GetPosition(impl_->state,v);return std::bit_cast<std::array<float,3>>(v);}
void EffectDynamicStrip::SetPosition(std::array<float,3> v,bool relative){Finite(v);(void)DynamicStripTransformFacet::SetPosition(impl_->state,v,relative,*impl_);}
void EffectDynamicStrip::SetTrackPosition(std::array<float,3> v){
    Finite(v);
    (void)DynamicStripTransformFacet::SetTrackPosition(impl_->state,std::bit_cast<std::array<std::uint32_t,3>>(v),*impl_);
}
std::array<float,3> EffectDynamicStrip::Rotation()const{std::array<std::uint32_t,3> v{};(void)DynamicStripTransformFacet::GetRotation(impl_->state,v);return std::bit_cast<std::array<float,3>>(v);}
void EffectDynamicStrip::SetRotation(std::array<float,3> v,bool relative){Finite(v);(void)DynamicStripTransformFacet::SetRotation(impl_->state,v,relative,*impl_);}
std::uint32_t EffectDynamicStrip::TaskFacet(std::uint32_t owner,std::string_view name)const{std::uint32_t facet{};(void)DynamicStripTaskSlotResolver::Resolve(owner,name,facet);return facet;}
std::array<std::uint8_t,4> EffectDynamicStrip::Color()const{std::array<std::uint8_t,4> c{};(void)DynamicStripColorFacet::Get(impl_->state,c);return c;}
void EffectDynamicStrip::SetColor(std::array<std::uint8_t,4> c){(void)DynamicStripColorFacet::Set(impl_->state,c);}
void EffectDynamicStrip::SetColorMode(std::uint8_t){}
void EffectDynamicStrip::SetTimedMode(bool mode){(void)DynamicStripObject::SetModeByte(impl_->state,mode?1u:0u);}
void EffectDynamicStrip::Reset(){(void)DynamicStripObjectConfiguration::Reset(impl_->state,*impl_);}
void EffectDynamicStrip::Advance(double d){Require(std::isfinite(d) && d>=0,"invalid DynamicStrip delta");(void)DynamicStripObjectUpdater::Update(impl_->state,d,*impl_);}
void EffectDynamicStrip::SetParentTransform(const std::array<float,16>& m){ValidateEffectMatrix(m);impl_->parent=m;if(impl_->state.words[27])impl_->world=impl_->FrameWorld(impl_->state.words[27]);}
void EffectDynamicStrip::ApplyRevolution(const std::array<float,3>& origin,const std::array<float,6>& motion){
    Finite(origin);for(float v:motion)Require(std::isfinite(v),"nonfinite DynamicStrip revolution");
    struct Runtime final:IDynamicStripRevoluteFrameRuntime {
        Impl& p;explicit Runtime(Impl& value):p(value){}
        std::uint32_t GetFrame(const DynamicStripObjectState& s)override{const auto f=DynamicStripObject::ResourceHandle(s);Require(f&&p.frames.contains(f),"DynamicStrip revolution frame missing");return f;}
        void TranslateMatrix(std::uint32_t matrix,const std::array<float,3>& v,std::uint32_t mode)override{p.TranslateFrame(matrix-16u,{v[0],v[1],v[2]},static_cast<int>(mode));}
        void RotateMatrix(std::uint32_t matrix,const std::array<float,3>& axis,float angle,std::uint32_t mode)override{p.RotateFrame(matrix-16u,{axis[0],axis[1],axis[2]},angle,static_cast<int>(mode));}
        void UpdateFrameObjects(std::uint32_t frame)override{p.UpdateFrameObjects(frame);}
        float ReadFloat(std::uint32_t address)override{const auto frame=p.state.words[27];Require(address>=frame+64u && address<=frame+72u && (address-frame-64u)%4u==0u,"DynamicStrip revolution coordinate");return p.frames.at(frame).local[12u+(address-frame-64u)/4u];}
        std::uint32_t SetPosition(DynamicStripObjectState& s,const std::array<float,3>& v,std::uint32_t mode)override{return DynamicStripTransformFacet::SetPosition(s,v,mode!=0,p);}
    } runtime(*impl_);
    (void)DynamicStripRevoluteFrame::Apply(impl_->state,origin,{motion[0],motion[1],motion[2]},{motion[3],motion[4],motion[5]},runtime);
}
bool EffectDynamicStrip::Visible()const{return (impl_->state.words[1]&255u) && (impl_->state.words[1]>>24u);}
double EffectDynamicStrip::Duration()const{return DynamicStripObject::GetLife(impl_->state);}
const std::array<float,16>& EffectDynamicStrip::Transform()const{return impl_->world;}
Scene EffectDynamicStrip::Mesh()const{auto& p=*impl_;p.mesh.vertices.clear();p.mesh.draws.clear();p.mesh.textures.clear();if(p.texture)p.mesh.textures.push_back(p.texture->image);if(Visible())DynamicStripObjectRenderer::RenderVisual(static_cast<const Impl&>(p).Block(),p);return p.mesh;}
EffectRenderState EffectDynamicStrip::RenderState()const{EffectRenderState value;value.destination=((impl_->state.words[13]>>8u)&255u)?EffectBlendFactor::one:EffectBlendFactor::inverse_source_alpha;value.cull=EffectCullMode::none;return value;}
void EffectDynamicStrip::WriteReport(std::ostream& out)const{out<<"{\"class\":\"DynamicStripObject\",\"visible\":"<<(Visible()?"true":"false")<<",\"segments\":"<<impl_->state.words[42]<<'}';}
}
