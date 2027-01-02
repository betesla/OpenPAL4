#include "core/effects/effect_particle.h"
#include "core/effects/effect_billboard.h"
#include "core/effects/hook_effect.h"
#include "core/effects/particle_buffer_heap.h"
#include "core/effects/particle_simulation_state.h"
#include "core/base/frame_profile.h"
#include "core/compat/rw_math_compat.h"
#include "core/effects/effect_transform.h"
#include "core/effects/local_revolution_frame.h"
#include "core/effects/rtk_prt_std_atomic_revolute_frame.h"
#include "core/scene/world.h"
#include "core/effects/particle_visual_object.h"
#include "core/effects/particle_frame_algorithms.h"
#include "core/effects/particle_preroll.h"
#include "core/effects/rtk_prt_std_atomic_configuration.h"
#include "core/effects/rtk_prt_std_atomic_control.h"
#include "core/effects/rtk_prt_std_atomic_properties.h"
#include "core/effects/rtk_prt_std_atomic_task_facets.h"
#include "core/effects/rtk_prt_std_atomic_task_slot_resolver.h"
#include "core/resources/xml_float_to_int.h"
#include <bit>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <limits>
#include <span>
#include <stdexcept>
namespace pal4::portable {
namespace {
using namespace pal4;
void Require(bool v,const char* message){if(!v)throw std::logic_error(message);}
[[noreturn]] void Unsupported(){throw std::logic_error("particle collection/skin service is not bound");}
}
struct EffectParticle::Impl final:IRtkPrtStdAtomicConfigurationRuntime,IRtkPrtStdAtomicObjectRuntime,
    IParticleVisualRuntime,IParticleTankRuntime,IParticleFrameTransformRuntime,IParticleVisualLifecycleRuntime,
    IParticleCollectionRuntime,IParticleCollectionStateRuntime,IParticleEmissionRuntime,
    IParticleSimulationRuntime,IParticleTankUpdateRuntime,IParticleVisualRenderRuntime,IRtkPrtStdAtomicUpdateRuntime {
    static constexpr unsigned resource=0x1000,tank=0x2000,plugin=0x3000,geometry=0x4000,
        materials=0x5000,material=0x6000,frame=0x7000,matrix_id=0x7100,system=0x8000;
    BinaryXmlNode document;EffectTextures& textures;ParticleRandom& random;ParticleCounts& counts;
    RtkPrtStdAtomicObjectState object{};ParticleVisualState state{};
    std::shared_ptr<const EffectTexture> texture;bool allocated{},constructed{},counted{},tank_live{},frame_live{};
    unsigned flags{},active_count{},src{},dst{},alpha{},held_texture{},locked{};
    ParticleBufferHeap heap;
    // Particle allocation tokens are never reused; cache only verified 92-byte
    // record pages. The byte allocations remain stable until FreeBuffer.
    std::vector<std::byte*> record_pages;
#if defined(__SWITCH__) && defined(__aarch64__)
    std::vector<particle_frame_detail::ParticleCurveRange> curve_ranges;
#endif
    void InvalidateCurve(unsigned address){
#if defined(__SWITCH__) && defined(__aarch64__)
        const auto page=(address-ParticleBufferHeap::base)/ParticleBufferHeap::page_size;
        if(page<curve_ranges.size())curve_ranges[page].Invalidate();
#else
        (void)address;
#endif
    }
    // Simulation already visits every slot in emission order. Keep only the
    // holes, so a nearly full emitter needn't chase thousands of live records
    // again to revive a handful. Never publish a partially simulated frame.
    std::vector<unsigned> inactive_particles;
    bool inactive_ready{};
    std::span<const unsigned> InactiveParticles() const override {
        if(!inactive_ready)return {};
        return inactive_particles;
    }
    std::map<unsigned,unsigned> streams;std::array<float,3> rotation{},scale{1,1,1},position{};
    EffectMatrix local_matrix=IdentityEffectMatrix(),matrix=IdentityEffectMatrix();double seconds{};unsigned updates{};
    EffectMatrix parent=IdentityEffectMatrix();
    EffectObjectCounts visual_counts;std::map<unsigned,std::unique_ptr<EffectBillboard>> collection;
    std::map<unsigned,unsigned> collection_properties;
    std::vector<std::array<float,3>> hook_vertices;
    Impl(const BinaryXmlNode& d,EffectTextures& t,ParticleRandom& r,ParticleCounts& c,
         std::span<const std::array<float,3>> vertices={}):document(d),textures(t),random(r),counts(c),
         hook_vertices(vertices.begin(),vertices.end()){
        Require(!hook_vertices.empty() || document.name=="RtkPrtStdAtomicObject","wrong particle class");
        (void)RtkPrtStdAtomicObject::Construct(object,*this);counted=true;++counts.created;
    }
    ~Impl() override{
        if(constructed)(void)ParticleVisualObject::Destruct(state,*this);
        if(counted)RtkPrtStdAtomicObject::Destroy(object,*this);
    }
    void Load(){object.words[4]=system;Require(RtkPrtStdAtomicConfiguration::Load(object,1,*this),"original particle configuration failed");}
    struct HookConfig final : IHookEffectConfigRuntime {
        Impl& owner;
        explicit HookConfig(Impl& p):owner(p){}
        static constexpr unsigned effect=0xa000, source=0xa100, source_frame=0xa200;
        void Reset(unsigned e) override{Require(e==effect,"invalid hook effect owner");}
        int ReadInt(unsigned d,std::string_view k,int fallback) override{return owner.ReadInt(d,k,fallback);}
        float ReadFloat(unsigned d,std::string_view k,float fallback) override{return owner.ReadFloat(d,k,fallback);}
        std::string ReadText(unsigned d,std::string_view k) override{return owner.ReadString(d,k,{});}
        unsigned CreateParticleObject(unsigned size) override{return owner.ConstructResource(owner.AllocateResource(size));}
        void DestroyParticleObject(unsigned r) override{owner.DestroyResource(r);owner.FreeResource(r);}
        void WriteByte(unsigned a,std::uint8_t v) override{owner.WriteByte(a,v);}
        void WriteWord(unsigned a,unsigned v) override{
            if(a==effect+8 || a==effect+12)return;
            owner.WriteWord(a,v);
        }
        void WriteFloat(unsigned a,float v) override{owner.WriteFloat(a,v);}
        unsigned ReadWord(unsigned a) override{return owner.ReadWord(a);}
        void UpdateParticleFrame(unsigned r) override{
            // The tank frame does not exist until SetupObject initializes it.
            owner.CheckResource(r);
            if(owner.frame_live)owner.UpdateFrame(r);
        }
        unsigned FindTexture(std::string_view path) override{return owner.FindTexture(path);}
        unsigned LoadTexture(std::string_view path) override{return owner.LoadTexture(path);}
        void DestroyTexture(unsigned t) override{owner.DestroyTexture(t);}
        void SetProperties(unsigned r,bool mode) override{owner.SetProperties(r,mode);}
        bool SetupObject(unsigned r,bool not_point,unsigned t,unsigned atomic,bool axis) override{
            owner.CheckResource(r);
            Require(atomic==source && owner.state.ReadWord(200)>0 && owner.state.ReadWord(200)<=4096,
                    "invalid rigid hook particle source or capacity");
            return ParticleVisualObject::InitializeWithFrame(owner.state,not_point,t,source,axis,owner)!=0;
        }
        void SetCollectionState(unsigned r,bool enabled) override{owner.SetCollectionState(r,enabled);}
        void Advance(unsigned r,double delta,unsigned argument) override{
            owner.CheckResource(r);
            Require(argument==0,"unexpected external hook camera handle");
            owner.Advance(delta,false);
        }
    };
    void LoadHook(const EffectMatrix& emitter_world){
        ValidateEffectMatrix(emitter_world);
        parent=emitter_world;
        HookConfig config(*this);
        Require(HookEffect::InitializeFromConfig(HookConfig::effect,1,HookConfig::source,system,config),
                "original rigid hook particle configuration failed");
    }
    void RefreshHookPoints(){
        // Native UpdateSkinAndBones's rigid branch samples the original atomic's
        // vertices in current frame space (or leaves them local for inheritance).
        const auto bytes=static_cast<unsigned>(hook_vertices.size()*sizeof(ParticleVisualPoint));
        auto begin=state.ReadWord(64);
        if(!begin){begin=Allocate(bytes);state.WriteWord(64,begin);state.WriteWord(72,begin+bytes);}
        auto output=Memory(begin,bytes);
        for(std::size_t i=0;i<hook_vertices.size();++i){
            const auto& v=hook_vertices[i];
            auto point=ParticleVisualPoint{v[0],v[1],v[2]};
            if(state.ReadByte(4)==0)point=TransformPosition(matrix_id,point);
            std::memcpy(output.data()+i*sizeof(point),&point,sizeof(point));
        }
        state.WriteWord(68,begin+bytes);
    }
    struct Facets final:IRtkPrtStdAtomicPropertiesRuntime,IRtkPrtStdAtomicTaskFacetRuntime {
        Impl& owner;explicit Facets(Impl& o):owner(o){}
        unsigned ReadWord(unsigned a) override{return owner.ReadWord(a);}
        float ReadFloat(unsigned a) override{return owner.ReadFloat(a);}
        std::uint8_t ReadByte(unsigned a) override{return owner.ReadByte(a);}
        void WriteWord(unsigned a,unsigned v) override{owner.WriteWord(a,v);}
        void WriteFloat(unsigned a,float v) override{owner.WriteFloat(a,v);}
        void WriteByte(unsigned a,std::uint8_t v) override{owner.WriteByte(a,v);}
        std::uint8_t UpdateFrame(unsigned r) override{owner.UpdateFrame(r);return 1;}
        int FloatToInt(double v) override{if(!std::isfinite(v)||v<-2147483648.0||v>=2147483648.0)return std::numeric_limits<int>::min();return static_cast<int>(v);}
    } facets{*this};
    struct Deactivation final:IParticleVisualUpdateRuntime {
        Impl& owner;explicit Deactivation(Impl& o):owner(o){}
        IParticleSkinRuntime& SkinRuntime() override{Unsupported();}
        IParticleTankUpdateRuntime& TankUpdateRuntime() override{Unsupported();}
        IParticleVisualRenderRuntime& VisualRenderRuntime() override{Unsupported();}
        IParticleEmissionRuntime& EmissionRuntime() override{Unsupported();}
        IParticleRenderStateRuntime& RenderStateRuntime() override{Unsupported();}
        void PrepareRender(double) override{Unsupported();}
        void RenderCollectionElement(unsigned,unsigned,ParticleVisualState&) override{Unsupported();}
        unsigned ReadExternalWord(unsigned a) override{return owner.ReadWord(a);}
        std::uint8_t ReadExternalByte(unsigned a) override{return owner.ReadByte(a);}
        void WriteExternalWord(unsigned a,unsigned v) override{owner.WriteWord(a,v);}
        void WriteExternalByte(unsigned a,std::uint8_t v) override{owner.WriteByte(a,v);}
    } deactivation{*this};
    struct ResetRuntime final:IRtkPrtStdAtomicResetRuntime {
        Impl& owner;explicit ResetRuntime(Impl& o):owner(o){}
        void ResetPlaybackFacet(unsigned f) override{Require(f==0x9014,"invalid particle reset facet");(void)RtkPrtStdAtomicControl::DisablePlayback(owner.object);}
        unsigned ReadWord(unsigned a) override{return owner.ReadWord(a);}
        void WriteWord(unsigned a,unsigned v) override{owner.WriteWord(a,v);}
        void WriteFloat(unsigned a,float v) override{owner.WriteFloat(a,v);}
        void UpdateFrame(unsigned r) override{owner.UpdateFrame(r);}
        void DeactivateResource(unsigned r) override{owner.CheckResource(r);(void)ParticleVisualObject::Deactivate(owner.state,owner.deactivation);}
    } reset_runtime{*this};
    unsigned SystemInstance() override{return system;}
    unsigned CurrentTime() override{return random.Time();}void SeedRandom(unsigned seed) override{random.Seed(seed);}
    int Random() override{const auto n=random.Next15();Require(n>=0 && n<=32767,"invalid particle random15 sample");return n;}
    unsigned AllocateResource(unsigned bytes) override{Require(!allocated && bytes==sizeof(state),"invalid particle resource allocation");allocated=true;return resource;}
    unsigned ConstructResource(unsigned r) override{CheckResource(r);(void)ParticleVisualObject::Construct(state,0,*this);constructed=true;return r;}
    void DestroyResource(unsigned r) override{CheckResource(r);if(constructed){(void)ParticleVisualObject::Destruct(state,*this);constructed=false;}}
    void FreeResource(unsigned r) override{CheckResource(r);allocated=false;}
    void CheckResource(unsigned r) const{Require(allocated && r==resource,"invalid particle resource owner");}
    const BinaryXmlAttribute* Attribute(unsigned d,std::string_view key){Require(d==1,"invalid particle XML handle");return document.FindAttribute(key);}
    int ReadInt(unsigned d,std::string_view key,int fallback) override{const auto* a=Attribute(d,key);if(!a)return fallback;if(const auto* f=std::get_if<float>(&a->value))return XmlFloatToInt(std::bit_cast<unsigned>(*f));Require(std::holds_alternative<std::int32_t>(a->value)||std::holds_alternative<std::int8_t>(a->value),"particle XML text-number conversion is not bound");return std::bit_cast<int>(a->ToInt(std::bit_cast<unsigned>(fallback)));}
    float ReadFloat(unsigned d,std::string_view key,float fallback) override{const auto* a=Attribute(d,key);if(!a)return fallback;Require(std::holds_alternative<float>(a->value)||std::holds_alternative<std::int32_t>(a->value)||std::holds_alternative<std::int8_t>(a->value),"particle XML text-number conversion is not bound");const auto v=a->ToFloat(fallback);Require(std::isfinite(v),"nonfinite particle configuration");return v;}
    std::string ReadString(unsigned d,std::string_view key,std::string_view fallback) override{const auto* a=Attribute(d,key);if(!a)return std::string(fallback);const auto* s=std::get_if<std::string>(&a->value);Require(s!=nullptr,"particle XML string conversion is not bound");return *s;}
    unsigned FindTexture(std::string_view path) override{Require(!held_texture,"particle texture reference already held");texture=textures.Load(path);held_texture=1;return 1;}
    unsigned LoadTexture(std::string_view path) override{return FindTexture(path);}
    void DestroyTexture(unsigned t) override{Require(t==1 && held_texture==1,"particle texture reference mismatch");held_texture=0;}
    void UpdateFrame(unsigned r) override{CheckResource(r);(void)ParticleVisualObject::UpdateFrameTransform(state,*this);}
    void SetProperties(unsigned r,bool mode) override{CheckResource(r);(void)ParticleVisualObject::SetProperties(state,mode);}
    bool InitializeResource(unsigned r,bool point,unsigned t,unsigned emitter,float x,float y,float z,bool axis) override{
        CheckResource(r);
        Require(state.ReadWord(200)>0 && state.ReadWord(200)<=4096,"particle capacity limit");
        // Retail H_TL01 stores a signed bias of -1. Both emission paths
        // accept either sign and bound the burst by the remaining capacity.
        const auto emit=std::bit_cast<std::int32_t>(state.ReadWord(260));
        const auto bias=std::bit_cast<std::int32_t>(state.ReadWord(264));
        Require(emit>=-4096 && emit<=4096 && bias>=-4096 && bias<=4096,"particle emission limit");
        // Retail H_081 uses life0.5/bias1 and life1/bias1. Original647450
        // samples those values as stored;645DC0 retires expired particles.
        // Requiring every possible sampled lifetime to be positive rejects
        // valid original assets and is not an original configuration rule.
        return ParticleVisualObject::Initialize(state,point,t,emitter,std::bit_cast<unsigned>(x),std::bit_cast<unsigned>(y),std::bit_cast<unsigned>(z),axis,*this)!=0;
    }
    void SetCollectionState(unsigned r,bool mode) override{CheckResource(r);(void)ParticleVisualObject::SetCollectionEnabled(state,mode,*this);}
    void SetElementEnabled(unsigned element,std::uint8_t enabled) override{collection.at(element)->SetCollectionEnabled(enabled);WriteByte(element+16u,enabled);}
    // PTank/材质仅映射本适配器实际拥有的语义属性，不分配或仿造SDK对象布局。
    unsigned CreateTank(unsigned capacity,unsigned format,unsigned data) override{Require(!tank_live && capacity==state.ReadWord(200) && format==0x100000a7 && data==1,"invalid particle tank creation");tank_live=true;return tank;}
    unsigned PluginOffset() override{return 0x80;}
    unsigned CreateFrame() override{Require(!frame_live,"particle frame already exists");frame_live=true;return frame;}
    void SetAtomicFrame(unsigned t,unsigned f) override{Require(t==tank && f==frame && tank_live && frame_live,"invalid particle frame binding");}
    void SetMaterialTexture(unsigned m,unsigned t) override{Require(m==material && t==1 && texture,"invalid particle material texture");}
    void SetFrameIdentity(unsigned f) override{SetIdentity(f);}void UpdateFrameObjects(unsigned f) override{(void)UpdateObjects(f);}
    IParticleFrameTransformRuntime& FrameTransformRuntime() override{return *this;}
    void CheckFrame(unsigned f) const{Require(f==frame && frame_live,"invalid particle frame");}
    void SetIdentity(unsigned f) override{CheckFrame(f);scale={1,1,1};rotation={};position={};}
    void Scale(unsigned f,ParticleVisualPoint v,unsigned combine) override{CheckFrame(f);Require(combine==0,"unsupported particle scale composition");scale={v.x,v.y,v.z};}
    void Rotate(unsigned f,ParticleVisualPoint axis,float degrees,unsigned combine) override{CheckFrame(f);Require(combine==2,"unsupported particle rotation composition");if(axis.x==1 && axis.y==0 && axis.z==0)rotation[0]=degrees;else if(axis.x==0 && axis.y==1 && axis.z==0)rotation[1]=degrees;else {Require(axis.x==0 && axis.y==0 && axis.z==1,"invalid particle rotation axis");rotation[2]=degrees;}}
    void Translate(unsigned f,ParticleVisualPoint v,unsigned combine) override{CheckFrame(f);Require(combine==2,"unsupported particle translation composition");position={v.x,v.y,v.z};}
    std::uint8_t UpdateObjects(unsigned f) override{
        CheckFrame(f);
        local_matrix=InstanceMatrix(position,rotation);
        for(unsigned col=0;col<3;++col)for(unsigned row=0;row<3;++row)local_matrix[col*4+row]*=scale[col];
        matrix=MultiplyEffectMatrices(parent,local_matrix);
        if(state.ReadByte(53u))for(const auto& [_,visual]:collection)visual->SetParentTransform(matrix);
        return 1;
    }
    unsigned ObjectTransform(unsigned f) override{CheckFrame(f);return matrix_id;}
    ParticleVisualPoint TransformVector(unsigned m,ParticleVisualPoint p) override{
        Require(m==matrix_id || m==frame+16u,"invalid particle matrix");
        const auto& transform=m==matrix_id?matrix:local_matrix;
        return {transform[0]*p.x+transform[4]*p.y+transform[8]*p.z,
                transform[1]*p.x+transform[5]*p.y+transform[9]*p.z,
                transform[2]*p.x+transform[6]*p.y+transform[10]*p.z};
    }
    ParticleVisualPoint TransformPosition(unsigned m,ParticleVisualPoint p) override{
        auto v=TransformVector(m,p);
        const auto& transform=m==matrix_id?matrix:local_matrix;
        return {v.x+transform[12],v.y+transform[13],v.z+transform[14]};
    }
    ParticleVisualPoint Normalize(ParticleVisualPoint p) override{std::array<float,3> value{p.x,p.y,p.z};(void)rw_math::Normalize(value,value);return {value[0],value[1],value[2]};}
    unsigned Allocate(unsigned bytes) override{return heap.Allocate(bytes);}
    void FreeBuffer(unsigned a) override{
        heap.Free(a);
        inactive_ready=false;
        if(a>=ParticleBufferHeap::base && (a-ParticleBufferHeap::base)%ParticleBufferHeap::page_size==0){
            const auto i=(a-ParticleBufferHeap::base)/ParticleBufferHeap::page_size;
            if(i<record_pages.size())record_pages[i]=nullptr;
        }
    }
    int Free(unsigned a) override{FreeBuffer(a);return 0;}
    std::span<std::byte> Memory(unsigned a,std::size_t bytes){return heap.Memory(a,bytes);}
    unsigned ReadWord(unsigned a) override{
        if(a>=ParticleBufferHeap::base){unsigned v;std::memcpy(&v,Memory(a,4).data(),4);return v;}
        if(a>=resource && a<=resource+sizeof(state)-4){Require((a-resource)%4==0,"unaligned particle resource field");return state.ReadWord(a-resource);}
        if(a==system+164)return counts.instances;
        if(a==system+48)return 0; // 此无骨骼PTank分支不消费相机参数。
        if(a>=matrix_id && a<matrix_id+64u && (a-matrix_id)%4u==0u)return std::bit_cast<unsigned>(matrix[(a-matrix_id)/4u]);
        if(a==tank+0x80)return plugin;
        if(a==tank+24)return geometry;
        if(a==geometry+32)return materials;
        if(a==materials)return material;
        if(a==plugin+64)return flags;
        if(a==plugin+4)return active_count;
        if(a==frame+4){CheckFrame(frame);return 0;}
        auto bytes=Memory(a,4);unsigned v;std::memcpy(&v,bytes.data(),4);return v;
    }
    void WriteWord(unsigned a,unsigned v) override{
        if(a>=ParticleBufferHeap::base){InvalidateCurve(a);std::memcpy(Memory(a,4).data(),&v,4);return;}
        if(a>=resource && a<=resource+sizeof(state)-4){Require((a-resource)%4==0,"unaligned particle resource field");state.WriteWord(a-resource,v);return;}
        if(a==system+164){counts.instances=v;return;}if(a==plugin+64){flags=v;return;}if(a==plugin+4){Require(v<=state.ReadWord(200),"particle stream capacity overflow");active_count=v;return;}
        if(a==plugin+164){src=v;return;}if(a==plugin+168){dst=v;return;}if(a==plugin+172){alpha=v;return;}
        auto bytes=Memory(a,4);std::memcpy(bytes.data(),&v,4);
    }
    std::uint8_t ReadByte(unsigned a) override{if(a>=resource && a<resource+sizeof(state))return state.ReadByte(a-resource);return std::to_integer<std::uint8_t>(Memory(a,1)[0]);}
    void WriteByte(unsigned a,std::uint8_t v) override{
        if(a>=resource && a<resource+sizeof(state)){state.WriteByte(a-resource,v);return;}
        // Deactivation and revival change live flags outside simulation.
        // Don't mutate the vector while emission is consuming its span.
        inactive_ready=false;
        InvalidateCurve(a);
        Memory(a,1)[0]=std::byte(v);
    }
    float ReadFloat(unsigned a) override{return std::bit_cast<float>(ReadWord(a));}
    void WriteFloat(unsigned a,float v) override{WriteWord(a,std::bit_cast<unsigned>(v));}
    unsigned ReadExternalWord(unsigned a) override{
        if(!hook_vertices.empty() && a==HookConfig::source+4)return HookConfig::source_frame;
        return ReadWord(a);
    }
    void RemoveFrameChild(unsigned) override{throw std::logic_error("particle parent attachment is not bound");}
    int DestroyAtomic(unsigned a) override{Require(a==tank && tank_live,"invalid particle tank destruction");tank_live=false;for(const auto& [_,address]:streams)FreeBuffer(address);streams.clear();return 1;}
    int DestroyFrame(unsigned f) override{CheckFrame(f);frame_live=false;return 1;}
    void DeinitializeElement(unsigned element) override{const auto property=ReadWord(element+48u);Require(collection.erase(element)==1u && collection_properties.erase(property)==1u,"foreign particle collection element");FreeBuffer(property);}
    IParticleTankRuntime& TankRuntime() override{return *this;}IParticleCollectionRuntime& CollectionRuntime() override{return *this;}
    void AddFrameChild(unsigned parent_frame,unsigned child) override{
        Require(!hook_vertices.empty() && parent_frame==HookConfig::source_frame && child==frame,
                "particle parent attachment is not bound");
        // The caller supplies this source frame's evaluated LTM each tick.
    }
    void InitializeFromAsset(unsigned element,unsigned asset,std::array<float,2> size,bool mode,std::uint8_t option,unsigned center) override{
        Require(asset==1u && texture,"unsupported particle collection asset");
        const bool strip=ReadByte(element+14u)!=0u;
        auto visual=std::make_unique<EffectBillboard>(texture,textures,visual_counts,size,mode,option!=0,center!=0,strip);
        const auto property=Allocate(84u);try{
            WriteWord(property+20u,std::bit_cast<unsigned>(size[0]));WriteWord(property+24u,std::bit_cast<unsigned>(size[1]));WriteWord(property+28u,0xffffffffu);
            WriteWord(element+40u,0x3f800000u);WriteWord(element+44u,0x3f800000u);WriteWord(element+48u,property);WriteByte(element+12u,1u);WriteByte(element+13u,1u);WriteByte(element+15u,option);
            if(strip)WriteWord(element+20u,element);
            collection.emplace(element,std::move(visual));collection_properties.emplace(property,element);
        }catch(...){FreeBuffer(property);throw;}
    }
    void InitializeFromObject(unsigned element,std::array<unsigned,3> source,unsigned asset,std::array<float,2> size,bool mode,std::uint8_t option,unsigned center) override{
        Require(asset==1u && texture,"unsupported particle collection object asset");
        const bool strip=ReadByte(element+14u)!=0u;
        auto visual=std::make_unique<EffectBillboard>(texture,textures,visual_counts,source,size,mode,option,center,strip);
        const auto property=Allocate(84u);try{
            WriteWord(property+20u,std::bit_cast<unsigned>(size[0]));WriteWord(property+24u,std::bit_cast<unsigned>(size[1]));WriteWord(property+28u,0xffffffffu);
            WriteWord(element+40u,0x3f800000u);WriteWord(element+44u,0x3f800000u);WriteWord(element+48u,property);WriteByte(element+12u,1u);WriteByte(element+13u,0u);WriteByte(element+15u,option);
            if(strip)WriteWord(element+20u,element);
            collection.emplace(element,std::move(visual));collection_properties.emplace(property,element);
        }catch(...){FreeBuffer(property);throw;}
    }
    void AttachElementFrame(unsigned parent_frame,unsigned child_frame) override{
        CheckFrame(parent_frame);
        Require(ReadByte(child_frame+14u)!=0u,"particle frame attachment requires a strip element");
        collection.at(child_frame)->SetParentTransform(matrix);
    }
    ParticleTankLock Lock(unsigned t,unsigned stream,unsigned access) override{
        Require(t==tank && tank_live && access==0x40000000,"invalid particle stream lock");unsigned stride;
        switch(stream){case 1:stride=12;break;case 2:stride=4;break;case 4:stride=8;break;case 128:stride=16;break;case 32:stride=4;break;default:throw std::logic_error("unsupported particle stream");}
        Require((locked&stream)==0,"particle stream already locked");locked|=stream;
        if(!streams.contains(stream))streams.emplace(stream,Allocate(state.ReadWord(200)*stride));
        return {streams.at(stream),stride};
    }
    int Unlock(unsigned t) override{Require(t==tank && locked==0xa7,"incomplete particle stream upload");locked=0;return 1;}
    void InitializeTransform(unsigned element)override{std::array<unsigned,4> words{};for(unsigned i=0;i<4u;++i)words[i]=ReadWord(element+24u+i*4u);collection.at(element)->InitializeCollectionTransform(words);}
    void SetColor(unsigned property,std::array<std::uint8_t,4> color)override{collection.at(collection_properties.at(property))->SetCollectionColor(color);WriteWord(property+28u,std::bit_cast<unsigned>(color));}
    void UpdateVisual(unsigned element,unsigned low,unsigned high,unsigned argument)override{
        Require(argument==0u,"particle collection external camera is not bound");std::array<unsigned,3> origin{};std::array<unsigned,4> collection_position{};std::array<unsigned,2> sizes{};
        for(unsigned i=0;i<3u;++i)origin[i]=ReadWord(element+i*4u);
        for(unsigned i=0;i<4u;++i)collection_position[i]=ReadWord(element+24u+i*4u);
        for(unsigned i=0;i<2u;++i)sizes[i]=ReadWord(element+40u+i*4u);
        collection.at(element)->UpdateCollection(origin,collection_position,sizes,low,high);
    }
    // Simulation and PTank algorithms read their object state explicitly;
    // their external scalar addresses are exclusively owned particle buffers.
    // Keep the generic resource/property decoder out of these inner loops.
    struct FrameAccess {
        Impl& owner;
        // The particle pointer array is immutable during simulation and tank
        // packing. Resolve its token page once instead of validating the same
        // page for every particle in both loops.
        unsigned pointer_begin{}, pointer_end{};
        std::span<std::byte> pointer_array{};
#if defined(__SWITCH__) && defined(__aarch64__)
        bool nearest_even{};
#endif
        explicit FrameAccess(Impl& value,bool collect=true):owner(value) {
            if(collect){
                owner.inactive_ready=false;
                owner.inactive_particles.clear();
                owner.inactive_particles.reserve(owner.state.ReadWord(200u));
            }
            pointer_begin=owner.state.ReadWord(160u);
            pointer_end=owner.state.ReadWord(164u);
            if(pointer_begin && pointer_end>pointer_begin)
                pointer_array=owner.heap.Memory(pointer_begin,pointer_end-pointer_begin);
#if defined(__SWITCH__) && defined(__aarch64__)
            std::uint64_t fpcr;
            asm volatile("mrs %0, fpcr" : "=r"(fpcr));
            nearest_even=(fpcr & (3ull<<22))==0;
#endif
        }
        void NoteInactive(unsigned item){owner.inactive_particles.push_back(item);}
        // Allocations are admitted once per record/stream. Their payloads stay
        // stable while simulation runs and lazy stream allocations complete.
        struct ParticleRecord {
            std::byte* data{};
            unsigned ReadWord(unsigned offset){unsigned v;std::memcpy(&v,data+offset,4);return v;}
            void WriteWord(unsigned offset,unsigned v){std::memcpy(data+offset,&v,4);}
            std::uint8_t ReadByte(unsigned offset){return std::to_integer<std::uint8_t>(data[offset]);}
            void WriteByte(unsigned offset,std::uint8_t v){data[offset]=std::byte(v);}
            float ReadFloat(unsigned offset){return std::bit_cast<float>(ReadWord(offset));}
            void WriteFloat(unsigned offset,float v){WriteWord(offset,std::bit_cast<unsigned>(v));}
        };
        struct ParticleStream {
            unsigned address{},stride{};
            std::byte* data{};
            void WriteWord(unsigned offset,unsigned v){std::memcpy(data+offset,&v,4);}
            void WriteByte(unsigned offset,std::uint8_t v){data[offset]=std::byte(v);}
            void Advance(){address+=stride;data+=stride;}
        };
        unsigned ReadWord(unsigned a){unsigned v;if(a>=pointer_begin && a<pointer_end && pointer_end-a>=4u && !pointer_array.empty())std::memcpy(&v,pointer_array.data()+(a-pointer_begin),4);else std::memcpy(&v,owner.heap.Memory(a,4).data(),4);return v;}
        void WriteWord(unsigned a,unsigned v){owner.InvalidateCurve(a);std::memcpy(owner.heap.Memory(a,4).data(),&v,4);}
        std::uint8_t ReadByte(unsigned a){return std::to_integer<std::uint8_t>(owner.heap.Memory(a,1)[0]);}
        void WriteByte(unsigned a,std::uint8_t v){owner.InvalidateCurve(a);owner.heap.Memory(a,1)[0]=std::byte(v);}
        auto OpenParticleCurve(unsigned address,std::size_t bytes) {
            // Emission has finished. Curve allocation and contents stay stable
            // until the next frame, so one bounds check covers all components.
            const auto data=owner.heap.Allocation(address);
            Require(data.size()==bytes,"invalid particle curve allocation");
            bool binary32=false;
#if defined(__SWITCH__) && defined(__aarch64__)
            // Each curve owns one complete, non-recycled allocation. Other
            // writable views (particle records and streams) cannot alias it.
            const auto page=(address-ParticleBufferHeap::base)/ParticleBufferHeap::page_size;
            auto& ranges=owner.curve_ranges;
            if(page>=ranges.size())ranges.resize(page+1);
            binary32=nearest_even && ranges[page].Bounded(data);
#endif
            return particle_frame_detail::ParticleCurveView{data.data(),binary32};
        }
#if defined(__SWITCH__) && defined(__aarch64__)
        float EvaluateParticleCurve(float start,float slope,float age,bool store_product_as_float) const {
            if(nearest_even)
                return particle_frame_detail::ParticleCurveValueBinary32(start,slope,age,store_product_as_float);
            return particle_frame_detail::ParticleCurveValue(start,slope,age,store_product_as_float);
        }
#endif
        ParticleRecord OpenParticleRecord(unsigned a){
            if(a>=ParticleBufferHeap::base && (a-ParticleBufferHeap::base)%ParticleBufferHeap::page_size==0){
                const auto index=(a-ParticleBufferHeap::base)/ParticleBufferHeap::page_size;
                if(index<owner.record_pages.size() && owner.record_pages[index])return {owner.record_pages[index]};
                const auto allocation=owner.heap.Allocation(a);
                Require(allocation.size()==92u,"invalid particle record allocation");
                if(index>=owner.record_pages.size())owner.record_pages.resize(index+1,nullptr);
                owner.record_pages[index]=allocation.data();
                return {allocation.data()};
            }
            const auto allocation=owner.heap.Allocation(a);
            Require(allocation.size()==92u,"invalid particle record allocation");
            return {allocation.data()};
        }
        unsigned ObjectTransform(unsigned f){return owner.ObjectTransform(f);}
        ParticleVisualPoint TransformVector(unsigned m,ParticleVisualPoint p){return owner.TransformVector(m,p);}
        ParticleVisualPoint TransformPosition(unsigned m,ParticleVisualPoint p){return owner.TransformPosition(m,p);}
        ParticleVisualPoint Normalize(ParticleVisualPoint p){return owner.Normalize(p);}
        ParticleStream Lock(unsigned t,unsigned stream,unsigned access){
            const auto capacity=owner.state.ReadWord(200u);
            Require(owner.state.ReadWord(204u)<=capacity,
                    "particle allocated slots exceed stream capacity");
            const auto lock=owner.Lock(t,stream,access);
            const auto allocation=owner.heap.Allocation(lock.address);
            Require(allocation.size()==capacity*lock.stride,
                    "invalid particle stream allocation");
            return {lock.address,lock.stride,allocation.data()};
        }
        int Unlock(unsigned t){return owner.Unlock(t);}
    };
    void BeginStep(double delta,bool skip){
        Require(allocated && state.ReadByte(0) && state.ReadWord(124)<=1u &&
                (state.ReadByte(55)==0 || !hook_vertices.empty()),"particle update prerequisites");
        if(!skip && !hook_vertices.empty())RefreshHookPoints();
        if(!skip && state.ReadByte(1)){profile::Scope timing("particles.emit");if(state.ReadWord(124)==0)(void)ParticleVisualObject::EmitTankParticles(state,delta,*this);else (void)ParticleVisualObject::EmitCollectionParticles(state,delta,*this);}
    }
    void Advance(double delta,bool skip){
        BeginStep(delta,skip);
        FrameAccess data{*this};
        {profile::Scope timing("particles.simulate");const auto start=profile::active?profile::Now():0.;ParticleSimulationStateView view(state);(void)particle_frame_detail::SimulateParticles(view,delta,data);if(profile::active){++profile::current.particle_updates;profile::current.particle_simulate_ms+=profile::Now()-start;}}
        inactive_ready=true;
        {profile::Scope timing("particles.stream");if(state.ReadWord(124)==0){const auto start=profile::active?profile::Now():0.;(void)particle_frame_detail::RenderTank(state,data);if(profile::active){++profile::current.particle_tank_packs;profile::current.particle_tank_pack_ms+=profile::Now()-start;}}else {if(profile::active)++profile::current.particle_collection_updates;const auto bits=std::bit_cast<std::uint64_t>(delta);(void)ParticleVisualObject::RenderCollection(state,static_cast<unsigned>(bits),static_cast<unsigned>(bits>>32u),0u,*this);}}
        seconds+=delta;++updates;
    }
    std::uint8_t UpdateState(unsigned r,double delta,unsigned argument,std::uint8_t skip) override{CheckResource(r);Require(argument==0,"particle external update context is not bound");Advance(delta,skip!=0);return 1;}
    // Only the portable, non-hook PTank has no visible side effects during
    // pre-roll. Leave the original 500 calls and all RNG draws in the owner.
    struct TankPreroll final:IRtkPrtStdAtomicUpdateRuntime {
        Impl& owner;
        std::vector<std::uint16_t> pending;
        double delta{};
        explicit TankPreroll(Impl& p):owner(p){}
        unsigned ReadWord(unsigned address) override{return owner.ReadWord(address);}
        std::uint8_t UpdateState(unsigned r,double dt,unsigned arg,std::uint8_t skip) override {
            if(pending.empty()){
                // First pack retains original lazy stream allocation order.
                const auto result=owner.UpdateState(r,dt,arg,skip);
                pending.resize(owner.state.ReadWord(200u));
                delta=dt;
                return result;
            }
            owner.CheckResource(r);
            Require(dt==delta && !arg && !skip,"particle warmup context changed");
            owner.BeginStep(dt,false);
            PrerollFrame<FrameAccess> data(owner,pending,dt);
            ParticleSimulationStateView view(owner.state);
            (void)particle_frame_detail::SimulateParticles(view,dt,data);
            owner.inactive_ready=true;
            owner.seconds+=dt;
            ++owner.updates;
            if(profile::active)++profile::current.particle_updates;
            return 1;
        }
        void Finish(){
            if(pending.empty())return;
            PrerollFrame<FrameAccess> data(owner,pending,delta,false);
            ParticleSimulationStateView view(owner.state);
            data.Finish(view);
            (void)particle_frame_detail::RenderTank(owner.state,data);
            if(profile::active)++profile::current.particle_tank_packs;
        }
    };
    std::vector<ParticleVertexData> snapshot_scratch;
    void SnapshotInto(std::vector<ParticleVertexData>& output){
        Require(!locked,"particle snapshot during stream update");
        if(streams.empty() || !active_count){output.clear();return;}
        // The PTank streams contain tightly packed native floats and RGBA bytes.
        // Check each active span once before gathering the interleaved snapshot.
        const auto positions=heap.Memory(streams.at(1),active_count*12u);
        const auto colors=heap.Memory(streams.at(2),active_count*4u);
        const auto sizes=heap.Memory(streams.at(4),active_count*8u);
        const auto rotations=heap.Memory(streams.at(32),active_count*4u);
        const auto uvs=heap.Memory(streams.at(128),active_count*16u);
        output.resize(active_count);
        for(std::size_t i=0;i<output.size();++i){
            auto& particle=output[i];
            std::memcpy(particle.position.data(),positions.data()+i*12u,12u);
            std::memcpy(particle.color.data(),colors.data()+i*4u,4u);
            std::memcpy(particle.size.data(),sizes.data()+i*8u,8u);
            std::memcpy(&particle.rotation,rotations.data()+i*4u,4u);
            std::memcpy(particle.uv.data(),uvs.data()+i*16u,16u);
        }
    }
};
EffectParticle::EffectParticle(const BinaryXmlNode& d,EffectTextures& t,ParticleRandom& r,ParticleCounts& c):impl_(std::make_unique<Impl>(d,t,r,c)){impl_->Load();}
EffectParticle::EffectParticle(const BinaryXmlNode& d,EffectTextures& t,ParticleRandom& r,ParticleCounts& c,
                               std::span<const std::array<float,3>> vertices,const EffectMatrix& emitter_world)
    :impl_(std::make_unique<Impl>(d,t,r,c,vertices)){
    Require(!vertices.empty() && vertices.size()<=std::numeric_limits<unsigned>::max()/sizeof(ParticleVisualPoint),
            "invalid original rigid hook emitter vertices");
    impl_->LoadHook(emitter_world);
}
EffectParticle::~EffectParticle()=default;
void EffectParticle::Advance(double elapsed,bool skip){Require(std::isfinite(elapsed) && elapsed>=0,"invalid particle delta");if(!impl_->hook_vertices.empty()){impl_->Advance(elapsed,skip);return;}const auto original=impl_->object.words[2];if(skip)impl_->object.words[2]|=0x01000000;try{(void)RtkPrtStdAtomicControl::Advance(impl_->object,elapsed,*impl_);}catch(...){impl_->object.words[2]=original;throw;}impl_->object.words[2]=original;}
void EffectParticle::SetEmission(bool enabled){impl_->state.WriteByte(1,enabled);}
void EffectParticle::Show(bool visible){if(visible)(void)RtkPrtStdAtomicControl::EnablePlayback(impl_->object);else (void)RtkPrtStdAtomicControl::DisablePlayback(impl_->object);}
bool EffectParticle::Visible() const{return !impl_->hook_vertices.empty()?impl_->state.ReadByte(0)!=0:(impl_->object.words[1]&0xff)!=0 && (impl_->object.words[1]>>24)!=0;}
void EffectParticle::Reset(){(void)RtkPrtStdAtomicControl::Reset(impl_->object,0x9000,impl_->reset_runtime);}
void EffectParticle::PreRender(){
    auto& p=*impl_;
    if(p.random.IsolatedDraws() && p.hook_vertices.empty() && !p.state.ReadWord(124u) &&
       p.state.ReadWord(200u)<=4096u){
        profile::Scope time("particles.preroll");
        Impl::TankPreroll warmup(p);
        (void)RtkPrtStdAtomicObject::Update(p.object,warmup);
        warmup.Finish();
    }else (void)RtkPrtStdAtomicObject::Update(p.object,p);
}
void EffectParticle::SetTimedMode(bool enabled){impl_->object.words[2]=(impl_->object.words[2]&0x00ffffff)|(unsigned(enabled)<<24);}
std::array<float,3> EffectParticle::Scale() const{std::array<unsigned,3> bits{};(void)RtkPrtStdAtomicProperties::GetScale(impl_->object,bits,impl_->facets);return std::bit_cast<std::array<float,3>>(bits);}
void EffectParticle::SetScale(std::array<float,3> scale,bool relative){for(float f:scale)Require(std::isfinite(f),"nonfinite particle scale");(void)RtkPrtStdAtomicProperties::SetScale(impl_->object,scale,relative,impl_->facets);}
std::array<float,3> EffectParticle::Rotation()const{std::array<unsigned,3> bits{};(void)RtkPrtStdAtomicProperties::GetRotation(impl_->object,bits,impl_->facets);return std::bit_cast<std::array<float,3>>(bits);}
void EffectParticle::SetRotation(std::array<float,3> rotation,bool relative){for(float f:rotation)Require(std::isfinite(f),"nonfinite particle rotation");(void)RtkPrtStdAtomicProperties::SetRotation(impl_->object,rotation,relative,impl_->facets);}
std::array<float,3> EffectParticle::Position()const{std::array<unsigned,3> bits{};(void)RtkPrtStdAtomicTaskFacets::GetPositionWords(impl_->object,bits,impl_->facets);return std::bit_cast<std::array<float,3>>(bits);}
void EffectParticle::SetPosition(std::array<float,3> position,bool relative){for(float f:position)Require(std::isfinite(f),"nonfinite particle position");(void)RtkPrtStdAtomicTaskFacets::SetPosition(impl_->object,position,relative,impl_->facets);}
std::uint32_t EffectParticle::TaskFacet(std::uint32_t owner,std::string_view task)const{unsigned facet{};(void)RtkPrtStdAtomicTaskSlotResolver::Resolve(owner,task,facet);return facet;}
std::uint32_t EffectParticle::RotationTaskFacet(std::uint32_t owner,std::string_view task)const{unsigned facet{};(void)RtkPrtStdAtomicTaskSlotResolver::Resolve(owner,task,facet);return facet;}
std::array<std::uint8_t,4> EffectParticle::Color() const{std::array<std::uint8_t,4> color{};const std::array<std::uint8_t*,4> output{&color[0],&color[1],&color[2],&color[3]};(void)RtkPrtStdAtomicProperties::GetColor(impl_->object,output,impl_->facets);return color;}
void EffectParticle::SetColor(std::array<std::uint8_t,4> color){(void)RtkPrtStdAtomicProperties::SetColor(impl_->object,color,impl_->facets);}
void EffectParticle::SetColorMode(std::uint8_t mode){(void)RtkPrtStdAtomicProperties::SetResourceMode(impl_->object,mode,impl_->facets);}
void EffectParticle::ApplyRevolution(const std::array<float,3>& origin,const std::array<float,6>& motion){
    struct Runtime final:LocalRevolutionFrame<IRtkPrtStdAtomicRevoluteRuntime> {
        EffectParticle& owner;
        explicit Runtime(EffectParticle& p):LocalRevolutionFrame(Impl::frame,p.impl_->position),owner(p){}
        unsigned GetFrame(RtkPrtStdAtomicObjectState& state)override{
            Require(&state==&owner.impl_->object,"foreign particle revolution frame");
            return Impl::frame;
        }
        unsigned SetPosition(RtkPrtStdAtomicObjectState& state,const Point3& v,unsigned mode)override{
            Require(&state==&owner.impl_->object && !mode,"invalid particle revolution position");
            owner.SetPosition(v,false);
            return 1;
        }
    } runtime(*this);
    (void)RtkPrtStdAtomicRevoluteFrame::Apply(impl_->object,origin,
        {motion[0],motion[1],motion[2]},{motion[3],motion[4],motion[5]},0,runtime);
}
void EffectParticle::StopEmission(){(void)RtkPrtStdAtomicTaskFacets::DisableResourceFlag(impl_->object,impl_->facets);}
void EffectParticle::SetEmissionTime(float seconds,bool increase){Require(std::isfinite(seconds) && seconds>0,"invalid particle emission interval");(void)RtkPrtStdAtomicTaskFacets::SetEmissionTime(impl_->object,seconds,increase,0,impl_->facets);}
std::vector<ParticleVertexData> EffectParticle::Snapshot() const{std::vector<ParticleVertexData> result;impl_->SnapshotInto(result);return result;}
std::span<const ParticleVertexData> EffectParticle::SnapshotView() const{impl_->SnapshotInto(impl_->snapshot_scratch);return impl_->snapshot_scratch;}
bool EffectParticle::IsCollection()const{return impl_->state.ReadWord(124u)==1u;}
std::vector<const EffectBillboard*> EffectParticle::CollectionVisuals()const{auto& p=*impl_;std::vector<const EffectBillboard*> result;for(unsigned i=0;i<p.state.ReadWord(204u);++i)result.push_back(p.collection.at(p.ReadWord(p.state.ReadWord(176u)+i*4u)).get());return result;}
const EffectBillboard& EffectParticle::CollectionTemplate()const{Require(!impl_->collection.empty(),"particle collection has no visual templates");return *impl_->collection.begin()->second;}
const EffectTexture& EffectParticle::Texture() const{Require(bool(impl_->texture),"particle texture is missing");return *impl_->texture;}
bool EffectParticle::RenderBeforeClump() const{return (impl_->object.words[2]&0xff00u)!=0;}
unsigned EffectParticle::SourceBlend() const{return IsCollection()?impl_->state.ReadWord(192u):impl_->src;}
const std::array<float,16>& EffectParticle::Transform() const{return impl_->matrix;}
unsigned EffectParticle::DestinationBlend() const{return IsCollection()?impl_->state.ReadWord(196u):impl_->dst;}
unsigned EffectParticle::Capacity() const{return impl_->state.ReadWord(200);}
double EffectParticle::Duration() const{return RtkPrtStdAtomicObject::GetDuration(impl_->object,*impl_);}
void EffectParticle::SetParentTransform(const std::array<float,16>& parent){ValidateEffectMatrix(parent);impl_->parent=parent;(void)impl_->UpdateObjects(Impl::frame);}
void EffectParticle::SetSceneCamera(const RenderCamera& camera){if(impl_->state.ReadByte(52u))for(auto& [_,visual]:impl_->collection)visual->SetSceneCamera(camera);}
void EffectParticle::WriteReport(std::ostream& out,bool include_particles) const{
    auto& owner=*impl_;const auto& s=owner;out<<std::setprecision(9)<<"{\"seconds\":"<<s.seconds<<",\"updates\":"<<s.updates<<",\"capacity\":"<<s.state.ReadWord(200)<<",\"slots\":"<<s.state.ReadWord(204)<<",\"live\":"<<s.state.ReadWord(208)<<",\"source_blend\":"<<s.src<<",\"destination_blend\":"<<s.dst<<",\"texture\":"<<std::quoted(s.texture->member)<<",\"rgba_crc32\":"<<s.texture->rgba_crc32<<",\"heap_bytes\":"<<s.heap.Bytes()<<",\"matrix\":[";for(unsigned i=0;i<16;++i){if(i)out<<',';out<<s.matrix[i];}out<<"],\"particles\":[";
    if(include_particles){const auto snapshot=Snapshot();for(std::size_t i=0;i<snapshot.size();++i){if(i)out<<',';const auto& p=snapshot[i];out<<"{\"position\":["<<p.position[0]<<','<<p.position[1]<<','<<p.position[2]<<"],\"color\":["<<unsigned(p.color[0])<<','<<unsigned(p.color[1])<<','<<unsigned(p.color[2])<<','<<unsigned(p.color[3])<<"],\"size\":["<<p.size[0]<<','<<p.size[1]<<"],\"rotation\":"<<p.rotation<<'}';}}out<<"],\"visible\":"<<(Visible()?"true":"false")<<",\"running\":"<<((s.object.words[1]>>16)&255)<<",\"timed\":"<<(s.object.words[2]>>24)<<",\"emitting\":"<<unsigned(s.state.ReadByte(1))<<",\"decreasing\":"<<unsigned(s.state.ReadByte(5))<<",\"emission_rate\":"<<s.state.ReadWord(8)<<",\"emission_limit\":"<<s.state.ReadWord(12);if(!include_particles)out<<",\"particles_omitted\":true";
    if(include_particles){
        // Read this owner's actual state and allocations. Detailed reporting
        // must not sample time/RNG, advance simulation, or create a mirror.
        const auto scalar=[&](std::string_view name,unsigned word){out<<std::quoted(std::string(name))<<':'<<std::bit_cast<float>(word)<<','<<std::quoted(std::string(name)+"_bits")<<':'<<word;};
        out<<",\"emission_clock\":{\"elapsed_offset\":148,\"period_offset\":152,";
        scalar("elapsed",s.state.ReadWord(148));out<<',';scalar("period",s.state.ReadWord(152));
        out<<",\"count\":"<<std::bit_cast<int>(s.state.ReadWord(260))<<",\"count_bias\":"<<std::bit_cast<int>(s.state.ReadWord(264))<<',';
        scalar("base_period",s.state.ReadWord(268));out<<',';scalar("period_bias",s.state.ReadWord(272));
        out<<"},\"record_stride\":92,\"records\":[";
        for(unsigned i=0;i<s.state.ReadWord(204);++i){
            if(i)out<<',';
            const auto record=owner.ReadWord(s.state.ReadWord(160)+i*4);
            out<<"{\"slot\":"<<i<<",\"alive\":"<<(owner.ReadByte(record)?"true":"false")<<',';
            scalar("age",owner.ReadWord(record+4));out<<',';scalar("lifetime",owner.ReadWord(record+8));out<<',';scalar("speed",owner.ReadWord(record+12));
            const auto vector=[&](std::string_view name,unsigned offset){out<<','<<std::quoted(name)<<":[";for(unsigned axis=0;axis<3;++axis){if(axis)out<<',';out<<std::bit_cast<float>(owner.ReadWord(record+offset+axis*4));}out<<']';};
            vector("velocity",44);vector("direction",56);vector("position",68);
            out<<",\"words\":[";for(unsigned word=0;word<23;++word){if(word)out<<',';out<<owner.ReadWord(record+word*4);}out<<']';
            for(const auto& [offset,size]:{std::pair{80u,8u},std::pair{84u,4u},std::pair{88u,2u}}){
                out<<",\"buffer"<<offset<<"_words\":[";const auto buffer=owner.ReadWord(record+offset);
                if(buffer){for(unsigned word=0;word<size;++word){if(word)out<<',';out<<owner.ReadWord(buffer+word*4);}}
                out<<']';
            }
            out<<'}';
        }
        out<<']';
    }
    out<<'}';
}
}
