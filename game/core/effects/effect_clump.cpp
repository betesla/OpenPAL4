#include "core/effects/effect_clump.h"
#include "core/effects/effect_transform.h"
#include "core/effects/image_texture.h"
#include "core/characters/original_actor.h"
#include "core/characters/original_animation.h"
#include "core/compat/rw_math_compat.h"
#include "core/scene/world.h"
#include "core/scene/clump_object_config.h"
#include "core/scene/clump_object_transform.h"
#include "core/scene/clump_object_frame.h"
#include "core/effects/local_revolution_frame.h"
#include "core/scene/clump_object_color.h"
#include "core/scene/clump_object_visibility.h"
#include "core/scene/clump_object_update.h"
#include "core/scene/clump_object_aim.h"
#include "core/scene/clump_task_slot_resolver.h"
#include "core/effects/effect_base_access.h"
#include "core/math/frame_rotation.h"
#include "core/math/game_vector_math.h"
#include "core/resources/xml_float_to_int.h"
#include <rw.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <ostream>
#include <stdexcept>

namespace pal4::portable {
namespace {
void Require(bool v,const char* m){if(!v)throw std::logic_error(m);}
const GameMathTables& Math(){static const auto tables=[] {GameMathTables t;t.InitializeConstants();(void)t.CalculateSquareRootTable();return t;}();return tables;}
void Finite(const std::array<float,3>& v){for(float x:v)Require(std::isfinite(x),"nonfinite ClumpObject transform");}
rw::V3d Vector(const std::array<float,3>& a){return {a[0],a[1],a[2]};}
}
struct EffectClump::Impl final:ClumpObjectConfigRuntimeStub,IClumpObjectRuntime,IClumpObjectPlaybackRuntime,IClumpObjectUpdateRuntime,IClumpObjectVisibilityRuntime {
    static constexpr unsigned system=0x1000,manager=0x2000,clump=0x3000,owner=0x4000,hierarchy=0x5000,interpolator=0x6000,animation=0x7000;
    std::string missing_model;
    BinaryXmlNode node;EffectTextures& assets;EffectObjectCounts& counts;ClumpObjectState state{};
    Actor actor;std::vector<std::uint8_t> dff_bytes;std::vector<std::uint32_t> hierarchy_frames;std::optional<AnimationClip> clip;std::vector<Matrix> frames;float animation_time{};unsigned hierarchy_flags{};bool constructed{},loaded{},registered{};std::uint32_t rgba{0xffffffffu};std::array<float,3> position{},rotation{},scale{1,1,1};
    EffectMatrix parent=IdentityEffectMatrix(),world=parent;rw::Matrix aim{};
    struct Transform final:IClumpObjectTransformRuntime {
        Impl& p;explicit Transform(Impl& v):p(v){}
        unsigned ReadWord(unsigned a)override{return p.ReadWord(a);}
        unsigned Translate(unsigned m,const std::array<float,3>& v,unsigned mode)override{p.Translate(m,v,mode);return 1;}
        std::uint8_t Rotate(unsigned m,const std::array<float,3>& v,unsigned mode)override{p.Rotate(m,v,mode);return 1;}
        unsigned Scale(unsigned m,const std::array<float,3>& v,unsigned mode)override{p.Scale(m,v,mode);return 1;}
    } transform{*this};
    struct Color final:IClumpObjectColorRuntime {Impl& p;explicit Color(Impl& v):p(v){}std::uintptr_t SetColor(unsigned m,unsigned c)override{p.SetColor(m,c);return 1;}} color{*this};
    Impl(const BinaryXmlNode& n,EffectTextures& a,EffectObjectCounts& c):node(n),assets(a),counts(c){
        Require(n.name=="ClumpObject","wrong ClumpObject configuration");
        Require(GetInt(1,"Attr_Dumy",0)<=0,"dummy ClumpObject requires the effect system flag");
        ClumpObject::Construct(state,0,*this);constructed=true;state.words[4]=owner;
        try{
            const auto configured=ClumpObject::LoadConfiguration(state,1,*this);
            if(!missing_model.empty()) throw MissingClumpModel(missing_model);
            Require(configured && loaded,"ClumpObject configuration failed");
            ++counts.created;
        }
        catch(...){ClumpObject::Destroy(state,*this);constructed=false;throw;}
    }
    ~Impl(){if(constructed)ClumpObject::Destroy(state,*this);}
    void Refresh(){auto m=InstanceMatrix(position,rotation);for(unsigned c=0;c<3;++c)for(unsigned r=0;r<3;++r)m[c*4+r]*=scale[c];world=MultiplyEffectMatrices(parent,m);}
    void CheckManager(unsigned m)const{Require(m==manager&&loaded,"foreign ClumpObject manager");}
    unsigned SystemInstance()override{return system;}
    // LoadConfiguration reads this first, but Attr_Dumy <= 0 makes its value irrelevant.
    std::uint8_t ReadByte(unsigned a)override{Require(a==system+1,"foreign ClumpObject system flag");return 0;}
    unsigned ReadWord(unsigned a)override{
        if(a==system+164)return counts.cylinders;
        if(a==hierarchy)return hierarchy_flags;
        if(a==hierarchy+32)return interpolator;
        if(a==interpolator)return animation;
        if(a==interpolator+4)return std::bit_cast<unsigned>(animation_time);
        if(a==animation+12&&clip)return std::bit_cast<unsigned>(clip->duration);
        if(a==manager+20)return clump;
        if(a==manager+40)return loaded?1:0;
        const auto read=[&](unsigned base,const auto& v)->std::optional<unsigned>{if(a>=manager+base&&a<manager+base+12 && (a-manager-base)%4==0)return std::bit_cast<unsigned>(v[(a-manager-base)/4]);return {};};
        if(auto v=read(160,rotation))return *v;
        if(auto v=read(172,position))return *v;
        if(auto v=read(184,scale))return *v;
        throw std::logic_error("foreign ClumpObject word");
    }
    void WriteWord(unsigned a,unsigned v)override{if(a==hierarchy){hierarchy_flags=v;return;}Require(a==system+164,"foreign ClumpObject counter");counts.cylinders=v;}
    void InitializeXml(ClumpObjectState&,unsigned)override{}void DestroyXml(ClumpObjectState&,unsigned)override{}
    void ReleaseText(ClumpObjectState&,unsigned)override{}void ReleaseBuffer(unsigned a)override{Require(!a,"unexpected ClumpObject buffer");}void SetErrorFlag(ClumpObjectState&,unsigned,std::uint8_t)override{}
    int GetInt(unsigned,std::string_view key,int fallback)override{const auto* a=node.FindAttribute(key);if(!a)return fallback;if(const auto* f=std::get_if<float>(&a->value))return XmlFloatToInt(std::bit_cast<unsigned>(*f));Require(!std::holds_alternative<std::string>(a->value),"ClumpObject numeric text");return std::bit_cast<int>(a->ToInt(std::bit_cast<unsigned>(fallback)));}
    float GetFloat(unsigned,std::string_view key,float fallback)override{const auto* a=node.FindAttribute(key);if(!a)return fallback;Require(!std::holds_alternative<std::string>(a->value),"ClumpObject numeric text");const float v=a->ToFloat(fallback);Require(std::isfinite(v),"nonfinite ClumpObject configuration");return v;}
    std::string GetString(unsigned,std::string_view key,std::string_view fallback)override{const auto* a=node.FindAttribute(key);if(!a)return std::string(fallback);const auto* s=std::get_if<std::string>(&a->value);Require(s,"ClumpObject text expected");return *s;}
    unsigned CreateManager(unsigned bytes)override{Require(bytes==0x170u&&!loaded,"ClumpObject manager allocation");return manager;}
    bool LoadClump(unsigned m,std::string_view name,std::string_view directory,unsigned world_id,unsigned first,unsigned second,unsigned third)override{
        Require(m==manager&&world_id==system+52&&!first&&!second&&third==1,"ClumpObject load parameters");constexpr std::string_view prefix="gamedata\\effect\\";Require(directory.starts_with(prefix),"foreign ClumpObject directory");
        const std::string base=std::string(directory.substr(prefix.size()))+std::string(name);const auto dff=assets.ReadClumpMember(base+".dff");
        if(!dff){missing_model=base+".dff";return false;}
        if(assets.ReadClumpMember(base+".uva"))throw std::logic_error("animated ClumpObject UV dictionary is not bound");
        const auto path=base.substr(0,base.find_last_of('\\')+1);
        actor=ReadOriginalActor(*dff,[&](std::string_view name){
            // DFF texture identifiers may end in a numeric variant (443_1.1).
            // Only remove an actual image suffix, never the variant itself.
            std::string stem(name);
            if (stem.size() >= 4) {
                auto ext = stem.substr(stem.size()-4);
                for (char& c : ext) if (c >= 'A' && c <= 'Z') c += 'a'-'A';
                if (ext == ".dds" || ext == ".png") stem.resize(stem.size()-4);
            }
            auto bytes=assets.ReadClumpMember(path+stem+".dds");
            const bool dds=bool(bytes);
            if(!bytes)bytes=assets.ReadClumpMember(path+stem+".png");
            if(!bytes)throw std::runtime_error("original ClumpObject texture missing: "+path+stem);
            return DecodeOriginalTexture(*bytes,dds);
        },{},{},false,nullptr,{},ActorDffGeometryPolicy::effect_clump);
        // The ClumpObject manager replaces the DFF root with its instance
        // transform. Do not apply the artist's bind root a second time in
        // the render palette (its translation would also be scaled).
        actor.frames.at(0).local=IdentityEffectMatrix();
        dff_bytes=*dff;loaded=true;Refresh();return true;
    }
    void DestroyManager(unsigned m,unsigned flag)override{
        // LoadConfiguration owns the manager before opening its DFF and
        // destroys it on a failed open. Only live operations require loaded.
        Require(m==manager && state.words[18u]==m,"foreign ClumpObject manager");
        Require(flag==1,"invalid ClumpObject deletion");
        actor={};loaded=false;
    }
    unsigned ReadAnimation(std::string_view path)override{constexpr std::string_view prefix="gamedata\\effect\\";Require(path.starts_with(prefix),"foreign ClumpObject animation");auto bytes=assets.ReadClumpMember(path.substr(prefix.size()));if(!bytes)return 0;hierarchy_frames=ReadDffAnimationHierarchy(dff_bytes);Require(!hierarchy_frames.empty(),"animated ClumpObject has no hierarchy");const auto slash=path.find_last_of("/\\");const auto dot=path.find_last_of('.');Require(dot!=path.npos&&dot>(slash==path.npos?0:slash+1),"invalid ClumpObject animation name");clip=ReadOriginalAnimation(*bytes,path.substr(slash==path.npos?0:slash+1,dot-(slash==path.npos?0:slash+1)),hierarchy_frames);return animation;}
    unsigned FindHierarchy(unsigned c)override{Require(c==clump,"foreign ClumpObject hierarchy");return clip?hierarchy:0;}
    unsigned FindSkinHierarchy(unsigned c)override{return FindHierarchy(c);}
    void AttachHierarchy(unsigned h)override{Require(h==hierarchy&&clip.has_value(),"foreign ClumpObject hierarchy attachment");}
    void SetSkinHierarchy(unsigned c,unsigned h)override{Require(c==clump&&h==hierarchy&&clip.has_value(),"foreign ClumpObject skin hierarchy");}
    void SetCurrentAnimation(unsigned i,unsigned a)override{Require(i==interpolator&&a==animation&&clip.has_value(),"foreign ClumpObject animation");}
    void SetCurrentTime(unsigned i,float t)override{SetAnimationTime(i,t);}
    void Rotate(unsigned m,const std::array<float,3>& v,unsigned mode)override{CheckManager(m);Finite(v);Require(mode<=1,"invalid ClumpObject rotation mode");for(unsigned i=0;i<3;++i)rotation[i]=mode?rotation[i]+v[i]:v[i];Refresh();}
    void Scale(unsigned m,const std::array<float,3>& v,unsigned mode)override{CheckManager(m);Finite(v);Require(mode<=1,"invalid ClumpObject scale mode");for(unsigned i=0;i<3;++i)scale[i]=mode?scale[i]+v[i]:v[i];Refresh();}
    void Translate(unsigned m,const std::array<float,3>& v,unsigned mode)override{CheckManager(m);Finite(v);Require(mode<=1,"invalid ClumpObject position mode");for(unsigned i=0;i<3;++i)position[i]=mode?position[i]+v[i]:v[i];Refresh();}
    void SetColor(unsigned m,unsigned value)override{CheckManager(m);rgba=value;}
    void CleanupTexture(unsigned m)override{CheckManager(m);}void SetTexture(unsigned m,unsigned t)override{CheckManager(m);Require(!t,"unsupported ClumpObject MatFX texture");}
    void LoadDualTexture(unsigned,std::string_view,unsigned,unsigned)override{throw std::logic_error("ClumpObject dual texture is not bound");}
    void LoadReflectionAndNormal(unsigned,std::string_view,std::string_view,unsigned,unsigned,unsigned,float,float)override{throw std::logic_error("ClumpObject reflection/normal is not bound");}
    void LoadReflection(unsigned,std::string_view,float,unsigned)override{throw std::logic_error("ClumpObject reflection is not bound");}
    void LoadNormal(unsigned,std::string_view,float)override{throw std::logic_error("ClumpObject normal map is not bound");}
    void AssignXml(ClumpObjectState&,unsigned,unsigned)override{}
    void QueryTaskValues(ClumpObjectState& s,unsigned offset,std::array<int,4>& v)override{Require(&s==&state&&offset==36,"ClumpObject playback color facet");std::array<std::uint8_t,4> c{};(void)ClumpObject::GetColor(s,c);for(unsigned i=0;i<4;++i)v[i]=c[i];}
    double Duration(ClumpObjectState&)override{return EffectBaseAccess::DefaultFactor();}
    std::array<std::uint8_t,4> QueryTimedFacet(ClumpObjectState& s,unsigned offset)override{Require(&s==&state&&offset==36,"ClumpObject timed color facet");std::array<std::uint8_t,4> c{};(void)ClumpObject::GetColor(s,c);return c;}
    int Ftol(double v)override{return !std::isfinite(v)||v<-2147483648.0||v>=2147483648.0?std::numeric_limits<int>::min():static_cast<int>(v);}
    void ApplyTimedFacet(ClumpObjectState& s,unsigned offset,const std::array<std::uint8_t,4>& c)override{Require(&s==&state&&offset==36,"ClumpObject timed color owner");(void)ClumpObject::SetColor(s,c,color);}
    void UpdateManager(unsigned m,float)override{CheckManager(m);}float ReadFloat(unsigned a)override{return std::bit_cast<float>(ReadWord(a));}
    void AddAnimationTime(unsigned i,float t)override{Require(i==interpolator&&clip.has_value()&&std::isfinite(t),"foreign ClumpObject animation time");animation_time+=t;}
    void SetAnimationTime(unsigned i,float t)override{Require(i==interpolator&&clip.has_value()&&std::isfinite(t),"foreign ClumpObject animation time");animation_time=t;}
    void UpdateHierarchyMatrices(unsigned h)override{Require(h==hierarchy&&clip.has_value(),"foreign ClumpObject hierarchy update");SampleActorClipFrames(actor,&*clip,animation_time,AnimationTimeMode::clamp,frames);}
    unsigned EffectManager()override{return system;}
    void RemoveClumpAndProcessAtomics(unsigned s,unsigned c)override{Require(s==system&&c==clump,"foreign ClumpObject render registration");registered=false;}
    void PerformOwnerAction2(unsigned o,unsigned c)override{Require(o==owner&&c==clump,"foreign ClumpObject owner");}
    unsigned WorldForClump(unsigned c)override{Require(c==clump,"foreign ClumpObject world");return 0;}
    std::uint8_t RemoveClump(unsigned,unsigned)override{throw std::logic_error("ClumpObject world is not bound");}
    bool OwnerAllowsClump(unsigned o,unsigned c)override{Require(o==owner&&c==clump,"foreign ClumpObject owner");return false;}
    void PerformOwnerAction(unsigned o,unsigned c)override{Require(o==owner&&c==clump,"foreign ClumpObject owner");}
    std::uint8_t HandleEffectAddition(unsigned s,unsigned c)override{Require(s==system&&c==clump,"foreign ClumpObject render registration");registered=true;return 1;}
};
EffectClump::EffectClump(const BinaryXmlNode& n,EffectTextures& a,EffectObjectCounts& c):impl_(std::make_unique<Impl>(n,a,c)){}
EffectClump::~EffectClump()=default;
void EffectClump::Show(bool v){if(v)(void)ClumpObjectVisibilityFacet::Activate(impl_->state,*impl_);else (void)ClumpObjectVisibilityFacet::Deactivate(impl_->state,*impl_);}
std::array<float,3> EffectClump::Scale()const{std::array<unsigned,3> v{};(void)ClumpObject::GetScale(impl_->state,v,*impl_);return std::bit_cast<std::array<float,3>>(v);}
void EffectClump::SetScale(std::array<float,3> v,bool relative){Finite(v);(void)ClumpObject::SetScale(impl_->state,v,relative,impl_->transform);}
std::array<float,3> EffectClump::Rotation()const{std::array<unsigned,3> v{};(void)ClumpObject::GetRotation(impl_->state,v,*impl_);return std::bit_cast<std::array<float,3>>(v);}
void EffectClump::SetRotation(std::array<float,3> v,bool relative){Finite(v);(void)ClumpObject::SetRotation(impl_->state,v,relative,impl_->transform);}
std::array<float,3> EffectClump::Position()const{std::array<unsigned,3> v{};(void)ClumpObject::GetPosition(impl_->state,v,*impl_);return std::bit_cast<std::array<float,3>>(v);}
void EffectClump::SetPosition(std::array<float,3> v,bool relative){Finite(v);(void)ClumpObject::SetPosition(impl_->state,v,relative,impl_->transform);}
void EffectClump::ApplyRevolution(const std::array<float,3>& origin,const std::array<float,6>& motion){
    Finite(origin);
    for(float v:motion)Require(std::isfinite(v),"nonfinite ClumpObject revolution");
    // 0x60b050 operates on the clump frame, then writes the resulting
    // position through its manager. The parent attachment is not a pivot.
    struct Runtime final:LocalRevolutionFrame<IClumpObjectFrameRuntime> {
        Impl& owner;
        explicit Runtime(Impl& p):LocalRevolutionFrame(Impl::clump,p.position),owner(p){}
        std::uint32_t GetFrame(const ClumpObjectState& state)override{
            Require(&state==&owner.state && owner.loaded,"missing ClumpObject revolution frame");
            return Impl::clump;
        }
        unsigned SetPosition(unsigned manager,const std::array<float,3>& v,unsigned mode)override{
            owner.Translate(manager,v,mode);
            return 1;
        }
    } runtime(*impl_);
    (void)ClumpObject::ApplyFrameTransform(impl_->state,origin,
        {motion[0],motion[1],motion[2]},{motion[3],motion[4],motion[5]},runtime);
}
unsigned EffectClump::TaskFacet(unsigned owner,std::string_view task)const{unsigned facet{};(void)ClumpTaskSlotResolver::Resolve(owner,task,facet);return facet;}
void EffectClump::QueueMessage(std::uint32_t id,std::uint32_t opaque,IEffectSystemObjectFQueueRuntime& runtime){
    (void)ClumpObjectQueue::Add(impl_->state,id,opaque,runtime);
}
std::array<std::uint8_t,4> EffectClump::Color()const{std::array<std::uint8_t,4> v{};(void)ClumpObject::GetColor(impl_->state,v);return v;}
void EffectClump::SetColor(std::array<std::uint8_t,4> v){(void)ClumpObject::SetColor(impl_->state,v,impl_->color);}
void EffectClump::SetColorMode(std::uint8_t){}
void EffectClump::SetFaceTarget(const std::array<float,3>& v){Finite(v);(void)ClumpObjectAimFacet::SetTarget(impl_->state,std::bit_cast<std::array<unsigned,3>>(v));}
void EffectClump::SetFaceRotation(const std::array<float,3>& v){Finite(v);(void)ClumpObjectAimFacet::SetRotationOffset(impl_->state,std::bit_cast<std::array<unsigned,3>>(v));}
void EffectClump::ActivateFace(){
    struct Aim final:IClumpObjectAimRuntime {
        Impl& p;explicit Aim(Impl& v):p(v){}
        unsigned ReadWord(unsigned a)override{return p.ReadWord(a);}
        void Normalize(std::array<float,3>& v)override{const auto input=v;(void)rw_math::Normalize(v,input);}
        void UpdateMatrix(ClumpAimMatrix& value)override{auto m=std::bit_cast<rw::Matrix>(value);m.update();value=std::bit_cast<ClumpAimMatrix>(m);}
        unsigned GetFrame(const ClumpObjectState&)override{return Impl::clump;}
        void SetFrameIdentity(unsigned f)override{Require(f==Impl::clump,"foreign ClumpObject aim frame");p.aim.setIdentity();}
        void ScaleFrame(unsigned,const std::array<unsigned,3>& b,unsigned mode)override{const auto v=Vector(std::bit_cast<std::array<float,3>>(b));p.aim.scale(&v,static_cast<rw::CombineOp>(mode));}
        void ApplyMatrix(unsigned,const ClumpAimMatrix& value,unsigned mode)override{const auto m=std::bit_cast<rw::Matrix>(value);p.aim.transform(&m,static_cast<rw::CombineOp>(mode));}
        void TranslateFrame(unsigned,const std::array<unsigned,3>& b,unsigned mode)override{const auto v=Vector(std::bit_cast<std::array<float,3>>(b));p.aim.translate(&v,static_cast<rw::CombineOp>(mode));}
        void UpdateFrameRotation(unsigned,const std::array<unsigned,3>& bits,std::array<float,3>& output)override{
            struct Rotation final:IFrameRotationRuntime {
                rw::Matrix& matrix;explicit Rotation(rw::Matrix& m):matrix(m){}
                void Read(FrameRotationState& s){std::memcpy(s.words.data()+4,&matrix,60);}
                void Store(const FrameRotationState& s){std::memcpy(&matrix,s.words.data()+4,60);matrix.update();}
                void ClampAxis(float* axis)override{GameVector3 v{axis[0],axis[1],axis[2]};GameVectorMath::NormalizeAndClamp(v,Math());std::copy(v.begin(),v.end(),axis);}
                void Translate(FrameRotationState& s,const std::array<float,3>& a,unsigned mode)override{Store(s);const auto v=Vector(a);matrix.translate(&v,static_cast<rw::CombineOp>(mode));Read(s);}
                void Rotate(FrameRotationState& s,float* a,float degrees,unsigned mode)override{Store(s);const rw::V3d axis{a[0],a[1],a[2]};matrix.rotate(&axis,degrees,static_cast<rw::CombineOp>(mode));Read(s);}
                void UpdateObjects(FrameRotationState& s)override{Store(s);Read(s);}
                int CalculateAngles(const float* a,std::array<float,3>& out)override{std::array<float,11> b{};std::copy_n(a,b.size(),b.begin());GameVectorMath::CalculateAngles(b,out,Math());return 1;}
            } rotation(p.aim);FrameRotationState frame{};rotation.Read(frame);(void)FrameRotation::Update(frame,std::bit_cast<std::array<float,3>>(bits),output,rotation);
        }
        std::uint8_t SetRotation(ClumpObjectState& s,const std::array<float,3>& v,unsigned mode)override{return ClumpObject::SetRotation(s,v,mode!=0,p.transform);}
    } aim(*impl_);
    (void)ClumpObjectAimFacet::UpdateFrame(impl_->state,1,aim);
}
void EffectClump::SetShadowCopy(){
    // ClumpObjectCollectionFacet::Update marks the clone at byte 168.
    impl_->state.words[42] |= 1u;
}
void EffectClump::SetTimedMode(bool v){ClumpObject::SetTimedMode(impl_->state,v,*impl_);}
void EffectClump::Reset(){(void)ClumpObject::Reset(impl_->state,*impl_);}
void EffectClump::Advance(double d){Require(std::isfinite(d)&&d>=0,"invalid ClumpObject delta");ClumpObject::Update(impl_->state,d,*impl_);}
void EffectClump::SetParentTransform(const std::array<float,16>& m){ValidateEffectMatrix(m);impl_->parent=m;impl_->Refresh();}
void EffectClump::SetDetachedRootTransform(const std::array<float,16>& matrix){ValidateEffectMatrix(matrix);impl_->world=matrix;}
bool EffectClump::Visible()const{return impl_->registered&&(impl_->state.words[1]&255u)&&((impl_->state.words[1]>>24u)&255u);}
double EffectClump::Duration()const{return EffectBaseAccess::DefaultFactor();}
const Actor& EffectClump::Model()const{return impl_->actor;}
const std::vector<Matrix>& EffectClump::Frames()const{return impl_->frames;}
const std::array<float,16>& EffectClump::Transform()const{return impl_->world;}
std::uint32_t EffectClump::MaterialColor()const{return impl_->rgba;}
void EffectClump::WriteReport(std::ostream& out)const{out<<"{\"class\":\"ClumpObject\",\"visible\":"<<(Visible()?"true":"false")<<",\"atomics\":"<<impl_->actor.atomic_spheres.size()<<'}';}
}
