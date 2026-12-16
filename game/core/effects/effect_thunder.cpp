#include "core/effects/effect_thunder.h"
#include "core/effects/effect_base_access.h"
#include "core/effects/effect_transform.h"
#include "core/effects/render_device.h"
#include "core/effects/thunder_color.h"
#include "core/effects/thunder_configuration.h"
#include "core/effects/thunder_control.h"
#include "core/effects/thunder_properties.h"
#include "core/effects/thunder_task_slot_resolver.h"
#include "core/effects/thunder_updater.h"
#include "core/effects/thunder_visual_path.h"
#include "core/effects/thunder_visual_storage.h"
#include "core/scene/world.h"
#include "core/resources/xml_float_to_int.h"
#include <limits>
#include <algorithm>
#include <bit>
#include <cmath>
#include <iomanip>
#include <stdexcept>

namespace pal4::portable {
namespace {
void Need(bool v,const char* message){if(!v)throw std::logic_error(message);}
using Vec=std::array<float,3>;
Vec Add(Vec a,Vec b){return {a[0]+b[0],a[1]+b[1],a[2]+b[2]};}
Vec Sub(Vec a,Vec b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
Vec Mul(Vec a,float b){return {a[0]*b,a[1]*b,a[2]*b};}
Vec Cross(Vec a,Vec b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
float Length(Vec v){return std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);}
Vec Unit(Vec v){const float length=Length(v);return length>1e-7f?Mul(v,1.f/length):Vec{};}
Vec Point(const EffectMatrix& m,Vec p){return {m[0]*p[0]+m[4]*p[1]+m[8]*p[2]+m[12],m[1]*p[0]+m[5]*p[1]+m[9]*p[2]+m[13],m[2]*p[0]+m[6]*p[1]+m[10]*p[2]+m[14]};}
Vec Triple(const pal4::ThunderObjectState& s,unsigned word){return {std::bit_cast<float>(s.words[word]),std::bit_cast<float>(s.words[word+1]),std::bit_cast<float>(s.words[word+2])};}
void Finite(Vec p){for(auto v:p)Need(std::isfinite(v),"nonfinite Thunder transform");}
}
struct EffectThunder::Impl final : pal4::IThunderObjectRuntime,pal4::IThunderConfigurationRuntime,
    pal4::IThunderResetRuntime,pal4::IThunderVisualPathRuntime,pal4::IThunderUpdateRuntime,
    pal4::IThunderObjectPlaybackRuntime {
    BinaryXmlNode document;EffectTextures& textures;ParticleRandom& random;EffectObjectCounts& counts;
    pal4::ThunderObjectState state{};std::shared_ptr<const EffectTexture> texture;
    std::vector<pal4::ThunderVisualSegment> segments;Scene mesh;EffectMatrix parent=IdentityEffectMatrix(),matrix=IdentityEffectMatrix();
    RenderCamera camera{};std::string target_name;bool camera_ready{},visible{};
    IEffectCameraObjectHost::LiveTargetReader live_target,stored_target;
    Impl(const BinaryXmlNode& n,EffectTextures& t,ParticleRandom& r,EffectObjectCounts& c):document(n),textures(t),random(r),counts(c){
        (void)pal4::ThunderObject::Construct(state,*this);++counts.created;
        try{Need(pal4::ThunderConfiguration::Load(state,1,*this)!=0,"Thunder original configuration failed");}
        catch(...){pal4::ThunderObject::Destroy(state,*this);throw;}
    }
    ~Impl(){pal4::ThunderObject::Destroy(state,*this);}
    std::uint32_t SystemInstance()override{return 0x1000u;}
    std::uint32_t ReadWord(std::uint32_t a)override{Need(a==0x10a4u,"Thunder counter read");return counts.cylinders;}
    void WriteWord(std::uint32_t a,std::uint32_t v)override{Need(a==0x10a4u,"Thunder counter write");counts.cylinders=v;}
    std::uint8_t ConstructorStackByte()override{return 0;}
    void ResetErrorField(pal4::ThunderObjectState&,std::uint32_t)override{}
    void ResetProperties(pal4::ThunderObjectState&,std::uint32_t)override{texture.reset();mesh={};segments.clear();}
    void CleanupMemoryBlock(pal4::ThunderObjectState&,std::uint32_t)override{}
    const BinaryXmlAttribute* Attribute(std::uint32_t d,std::string_view key){Need(d==1,"foreign Thunder document");return document.FindAttribute(key);}
    std::string ReadString(std::uint32_t d,std::string_view key,std::string_view fallback)override{
        if(const auto* a=Attribute(d,key)){if(const auto* v=std::get_if<std::string>(&a->value))return *v;throw std::logic_error("Thunder text attribute type");}return std::string(fallback);
    }
    std::int32_t ReadInt(std::uint32_t d,std::string_view key,std::int32_t fallback)override{
        if(const auto* a=Attribute(d,key)){if(const auto* f=std::get_if<float>(&a->value))return pal4::XmlFloatToInt(std::bit_cast<std::uint32_t>(*f));return std::bit_cast<std::int32_t>(a->ToInt(std::bit_cast<std::uint32_t>(fallback)));}return fallback;
    }
    float ReadFloat(std::uint32_t d,std::string_view key,float fallback)override{if(const auto* a=Attribute(d,key))return a->ToFloat(fallback);return fallback;}
    void SetTargetName(pal4::ThunderObjectState&,std::string_view name)override{target_name=name;}
    void ResolveTargetPosition(std::uint32_t,std::string_view name,Vec& out)override{out=ReadTarget(name);}
    std::uint32_t FindTexture(std::string_view path)override{texture=textures.Load(path);return 1;}
    std::uint32_t LoadTexture(std::string_view path)override{return FindTexture(path);}
    bool InitializeVisual(pal4::ThunderObjectState& s,std::uint32_t id,float fps,std::uint8_t mode)override{
        Need(id==1&&texture&&std::isfinite(fps),"invalid Thunder texture or fps");s.words[29]=id;s.words[28]=1;s.words[34]=2;
        s.words[35]=std::bit_cast<std::uint32_t>(fps>0?1.f/fps:0.f);s.words[36]=0;
        s.words[15]=(s.words[15]&0xff00ff00u)|(std::uint32_t(mode)<<16)|1u;mesh.textures={texture->image};mesh.saturation={1,1,1};return true;
    }
    void UpdateFrame(pal4::ThunderObjectState&)override{}
    void DestroyTexture(std::uint32_t id)override{Need(id==1,"foreign Thunder texture");}
    void ReleaseTexturePath(std::string_view p)override{Need(p.starts_with("gamedata\\effect\\tex\\"),"foreign Thunder path");}
    void RefreshTarget(pal4::ThunderObjectState& s,std::uint32_t)override{
        const auto target=std::bit_cast<std::array<std::uint32_t,3>>(ReadTarget(target_name));
        std::copy(target.begin(),target.end(),s.words.begin()+70);
    }
    void ResolveTarget(pal4::ThunderObjectState&,std::uint32_t,std::array<std::uint32_t,3>& target)override{
        target=std::bit_cast<std::array<std::uint32_t,3>>(ReadTarget(target_name));
    }
    void ReadPlayback(pal4::ThunderObjectState& s,std::array<std::uint32_t,4>& output)override{
        std::array<std::uint8_t,4> rgba{};
        (void)pal4::ThunderColor::Get(s,rgba);
        std::copy(rgba.begin(),rgba.end(),output.begin());
    }
    void StartFacet(pal4::ThunderObjectState& s,std::array<std::uint32_t,4>& output)override{ReadPlayback(s,output);}
    double Duration(pal4::ThunderObjectState&)override{return pal4::EffectBaseAccess::DefaultFactor();}
    std::int32_t FloatToInt(double v)override{
        if(!std::isfinite(v)||v<-2147483648.0||v>=2147483648.0)return std::numeric_limits<std::int32_t>::min();
        return static_cast<std::int32_t>(v);
    }
    std::uint8_t StackByte()override{return 0;}
    void WritePlayback(pal4::ThunderObjectState& s,const std::array<std::uint8_t,4>& rgba)override{
        (void)pal4::ThunderColor::Set(s,rgba);
    }
    std::uint32_t AdvanceVisual(pal4::ThunderObjectState& s,double elapsed)override{
        return pal4::ThunderVisualStorage::AdvanceTimer(s,elapsed);
    }
    std::uint32_t Random()override{return static_cast<std::uint32_t>(random.Next15());}
    void WriteSegments(pal4::ThunderObjectState&,const std::vector<pal4::ThunderVisualSegment>& v)override{segments=v;}
    std::uint32_t CreateSpline(const std::vector<Vec>&,std::uint32_t)override{throw std::logic_error("Thunder original spline is not bound");}
    Vec SplinePosition(std::uint32_t,std::uint32_t,float)override{throw std::logic_error("Thunder original spline is not bound");}
    std::uint8_t DestroySpline(std::uint32_t)override{throw std::logic_error("Thunder original spline is not bound");}
    void Rebuild(){
        Need(camera_ready,"Thunder scene camera is not bound");
        const auto position=Triple(state,24),target=Triple(state,37);Finite(position);Finite(target);
        auto source=InstanceMatrix(position,Triple(state,21));const auto scale=Triple(state,18);
        for(unsigned row=0;row<3;++row)for(unsigned col=0;col<3;++col)source[row*4+col]*=scale[row];
        source=MultiplyEffectMatrices(parent,source);
        const Vec origin{source[12],source[13],source[14]},end=Point(source,target),delta=Sub(end,origin);const auto length=Length(delta);
        Need(std::isfinite(length),"invalid Thunder path length");state.words[30]=std::bit_cast<std::uint32_t>(length);
        const auto up=Unit(delta),at=Unit(Sub(camera.eye,origin)),right=Unit(Cross(up,at)),middle=Add(origin,Mul(delta,.5f));
        matrix=IdentityEffectMatrix();for(unsigned i=0;i<3;++i){matrix[i]=right[i];matrix[4+i]=up[i];matrix[8+i]=at[i];matrix[12+i]=middle[i];}
        (void)pal4::ThunderVisualPath::Build(state,*this);mesh.vertices.clear();mesh.draws.clear();
        const auto make_vertex=[](Vec p,float u,float v){return Vertex{{p[0],p[1],p[2]},{u,v},{0,0},{1,1,1,1}};};
        for(std::size_t i=1;i<segments.size();++i){const auto& a=segments[i-1];const auto& b=segments[i];
            const auto p0=make_vertex(a.first,0,0),p1=make_vertex(a.second,0,1),p2=make_vertex(b.first,1,0),p3=make_vertex(b.second,1,1);
            for(const auto& v:{p0,p1,p2,p2,p1,p3})mesh.vertices.push_back(v);
        }
        if(!mesh.vertices.empty()){
            for(unsigned axis=0;axis<3;++axis)mesh.minimum[axis]=mesh.maximum[axis]=mesh.vertices.front().position[axis];
            for(const auto& vertex:mesh.vertices)for(unsigned axis=0;axis<3;++axis){mesh.minimum[axis]=std::min(mesh.minimum[axis],vertex.position[axis]);mesh.maximum[axis]=std::max(mesh.maximum[axis],vertex.position[axis]);}
            mesh.draws.push_back({0,static_cast<std::uint32_t>(mesh.vertices.size()),0,-1,{1,1,1,1}});
        }
    }
    Vec ReadTarget(std::string_view name){
        std::optional<Vec> target;
        if(live_target)target=live_target(name);
        if(!target && stored_target)target=stored_target(name);
        const auto result=target.value_or(Vec{});Finite(result);return result;
    }
};
EffectThunder::EffectThunder(const BinaryXmlNode& n,EffectTextures& t,ParticleRandom& r,EffectObjectCounts& c):impl_(std::make_unique<Impl>(n,t,r,c)){}
EffectThunder::~EffectThunder()=default;
const Scene& EffectThunder::Mesh()const{return impl_->mesh;}
const std::array<float,16>& EffectThunder::Transform()const{return impl_->matrix;}
EffectRenderState EffectThunder::RenderState()const{EffectRenderState s;s.destination=(impl_->state.words[15]>>8)&255?EffectBlendFactor::one:EffectBlendFactor::inverse_source_alpha;return s;}
std::vector<DrawAppearance> EffectThunder::Appearance()const{const auto c=Color();return std::vector<DrawAppearance>(impl_->mesh.draws.size(),{Visible(),{c[0]/255.f,c[1]/255.f,c[2]/255.f,c[3]/255.f}});}
bool EffectThunder::Visible()const{return impl_->visible;}
double EffectThunder::Duration()const{return pal4::EffectBaseAccess::DefaultFactor();}
void EffectThunder::SetParentTransform(const std::array<float,16>& p){ValidateEffectMatrix(p);impl_->parent=p;}
void EffectThunder::SetSceneCamera(const RenderCamera& c){impl_->camera=c;impl_->camera_ready=true;}
void EffectThunder::BindLiveTargetReader(IEffectCameraObjectHost::LiveTargetReader read){
    impl_->live_target=std::move(read);
    impl_->state.words[3]=(impl_->live_target || impl_->stored_target)?1u:0u;
}
void EffectThunder::BindStoredTargetReader(IEffectCameraObjectHost::LiveTargetReader read){
    impl_->stored_target=std::move(read);
    impl_->state.words[3]=(impl_->live_target || impl_->stored_target)?1u:0u;
}
void EffectThunder::Show(bool v){impl_->visible=v;if(v)impl_->state.words[1]|=0x01010000u;else impl_->state.words[1]&=~0x01010000u;}
void EffectThunder::Reset(){(void)pal4::ThunderControl::Reset(impl_->state,*impl_);}
std::array<float,3> EffectThunder::Scale()const{return Triple(impl_->state,18);}
std::array<float,3> EffectThunder::Rotation()const{return Triple(impl_->state,21);}
std::array<float,3> EffectThunder::Position()const{return Triple(impl_->state,24);}
namespace { struct PropertyRuntime final:pal4::IThunderPropertyRuntime{std::uint32_t UpdateFrame(pal4::ThunderObjectState&)override{return 1;}}; }
void EffectThunder::SetScale(Vec v,bool relative){Finite(v);PropertyRuntime runtime;(void)pal4::ThunderProperties::SetScale(impl_->state,v,relative,runtime);}
void EffectThunder::SetRotation(Vec v,bool relative){Finite(v);PropertyRuntime runtime;(void)pal4::ThunderProperties::SetRotation(impl_->state,v,relative,runtime);}
void EffectThunder::SetPosition(Vec v,bool relative){Finite(v);PropertyRuntime runtime;(void)pal4::ThunderProperties::SetPosition(impl_->state,v,relative,runtime);}
std::uint32_t EffectThunder::TaskFacet(std::uint32_t owner,std::string_view task)const{std::uint32_t result{};(void)pal4::ThunderTaskSlotResolver::Resolve(owner,task,result);return result;}
void EffectThunder::SetColor(std::array<std::uint8_t,4> c){(void)pal4::ThunderColor::Set(impl_->state,c);}
std::array<std::uint8_t,4> EffectThunder::Color()const{std::array<std::uint8_t,4> c{};(void)pal4::ThunderColor::Get(impl_->state,c);return c;}
void EffectThunder::SetColorMode(std::uint8_t){}
void EffectThunder::SetTimedMode(bool v){
    pal4::ThunderObjectPlayback::SetEnabled(impl_->state,v?1u:0u,*impl_);
}
void EffectThunder::Advance(double elapsed){
    Need(std::isfinite(elapsed)&&elapsed>=0,"invalid Thunder elapsed");
    if(!impl_->visible)return;
    (void)pal4::ThunderUpdater::Update(impl_->state,elapsed,0,*impl_);
    // ThunderVisualRender waits for the timer to wrap, including the first
    // path. An empty mesh is not an extra emission; it consumes no CRT.
    if(impl_->camera_ready && impl_->state.words[36]==0)impl_->Rebuild();
}
void EffectThunder::WriteReport(std::ostream& o)const{o<<"{\"class\":\"ThunderObject\",\"visible\":"<<(Visible()?"true":"false")<<",\"segments\":"<<impl_->segments.size()<<",\"texture\":"<<std::quoted(impl_->texture?impl_->texture->member:std::string{})<<'}';}
}
