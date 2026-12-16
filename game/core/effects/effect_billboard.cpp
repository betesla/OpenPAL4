#include "core/effects/effect_billboard.h"
#include "core/effects/effect_transform.h"
#include "core/compat/rw_math_compat.h"
#include "core/effects/effect_system_object_f_config.h"
#include "core/effects/effect_system_object_f_access.h"
#include "core/effects/effect_system_object_f_color.h"
#include "core/effects/effect_system_object_f_frame.h"
#include "core/effects/effect_system_object_f_transform.h"
#include "core/effects/effect_task_slot_resolver.h"
#include "core/effects/effect_system_object_f_facet.h"
#include "core/effects/effect_system_object_f_queue.h"
#include "core/effects/effect_visual_object.h"
#include "core/effects/effect_base_access.h"
#include "core/math/geo_plane.h"
#include "core/resources/xml_float_to_int.h"
#include <rw.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <limits>
#include <stdexcept>
namespace pal4::portable {
namespace {
void Require(bool ok,const char* why){if(!ok)throw std::logic_error(why);}
void Finite(const std::array<float,3>& v){for(float f:v)Require(std::isfinite(f),"nonfinite billboard transform");}
rw::Matrix Matrix(const EffectMatrix& m){
    ValidateEffectMatrix(m);rw::Matrix r{};r.right={m[0],m[1],m[2]};r.up={m[4],m[5],m[6]};r.at={m[8],m[9],m[10]};r.pos={m[12],m[13],m[14]};r.flags=rw_math::FrameMatrixFlags(m);return r;
}
EffectMatrix Numbers(const rw::Matrix& m){return {m.right.x,m.right.y,m.right.z,0,m.up.x,m.up.y,m.up.z,0,m.at.x,m.at.y,m.at.z,0,m.pos.x,m.pos.y,m.pos.z,1};}
rw::CombineOp Combine(unsigned mode){Require(mode<=2,"invalid billboard combine mode");return static_cast<rw::CombineOp>(mode);}
rw::V3d Axis(unsigned id){if(id==0x84b35c)return {1,0,0};if(id==0x84b368)return {0,1,0};Require(id==0x84b374,"unknown billboard axis");return {0,0,1};}
template<class T>unsigned Word(const T& object,unsigned offset){Require(offset%4==0&&offset+4<=sizeof(T),"billboard read outside typed owner");unsigned value;std::memcpy(&value,reinterpret_cast<const char*>(&object)+offset,4);return value;}
template<class T>void Write(T& object,unsigned offset,unsigned value){Require(offset%4==0&&offset+4<=sizeof(T),"billboard write outside typed owner");std::memcpy(reinterpret_cast<char*>(&object)+offset,&value,4);}
}
struct EffectBillboard::Impl final:pal4::IEffectSystemObjectFRuntime,pal4::IEffectSystemObjectFConfigRuntime,
    pal4::IEffectSystemObjectFAccessRuntime,pal4::IEffectSystemObjectFPlaybackRuntime,
    pal4::IEffectSystemObjectFFrameRuntime,pal4::IEffectSystemObjectFFacetRuntime,
    pal4::IEffectVisualObjectRuntime {
    static constexpr unsigned object=0x1000,geometry=0x2000,clump=0x3000,root=0x4000,child=0x5000,system=0x6000,camera=0x7000,camera_frame=0x8000,size_token=0x9000;
    EffectTextures& textures;EffectObjectCounts& counts;BinaryXmlNode document;
    pal4::EffectSystemObjectFState state{};pal4::EffectVisualObjectState visual{};pal4::GeoPlaneState plane{};
    Scene mesh;std::shared_ptr<const EffectTexture> texture;std::array<float,2> dimensions{};
    rw::Matrix parent=Matrix(IdentityEffectMatrix()),local=parent,child_local=parent,world=parent,camera_world=parent;
    EffectMatrix output=IdentityEffectMatrix();bool plane_owned{},root_owned{},camera_bound{},game_owner{};
    struct Color final:pal4::IEffectSystemObjectFColorRuntime {
        Impl& r;explicit Color(Impl& v):r(v){}
        unsigned ReadWord(unsigned a)override{return r.ReadWord(a);}
        std::uint8_t ReadByte(unsigned a)override{const auto w=r.ReadWord(a&~3u);return static_cast<std::uint8_t>(w>>((a%4)*8));}
        std::uint8_t SetColor(unsigned a,unsigned rgba)override{r.SetColor(a,rgba);return 1;}
    } color{*this};
    struct Transform final:pal4::IEffectSystemObjectFTransformRuntime {
        Impl& r;explicit Transform(Impl& v):r(v){}
        unsigned ReadWord(unsigned a)override{return r.ReadWord(a);}
        void WriteWord(unsigned a,unsigned v)override{r.WriteWord(a,v);}
        unsigned InitializeTransform(unsigned a)override{Require(a==object,"foreign billboard motion owner");return pal4::EffectVisualObject::InitializeTransform(r.visual,r);}
        unsigned GetFrame(pal4::EffectSystemObjectFState& s)override{return pal4::EffectSystemObjectF::ObjectHandle(s,r);}
        void TranslateMatrix(unsigned a,const std::array<float,3>& v,unsigned mode)override{Require(a==root+16,"foreign billboard motion matrix");Finite(v);const rw::V3d p{v[0],v[1],v[2]};r.local.translate(&p,Combine(mode));}
        void RotateMatrix(unsigned a,unsigned axis,float angle,unsigned mode)override{Require(a==root+16,"foreign billboard rotation matrix");unsigned mapped{};if(axis==0x84a08c)mapped=0x84b35c;else if(axis==0x84a098)mapped=0x84b368;else {Require(axis==0x84a0a4,"foreign billboard motion axis");mapped=0x84b374;}r.RotateFrame(root,mapped,angle,mode);}
        void UpdateFrameObjects(unsigned f)override{(void)r.UpdateFrameObjects(f);}
        std::array<float,3> ReadFramePosition(unsigned f)override{Require(f==root,"foreign billboard position frame");return {r.local.pos.x,r.local.pos.y,r.local.pos.z};}
    } transform{*this};
    struct PlaneColor final:pal4::IGeoPlaneRuntime {
        Impl& r;explicit PlaneColor(Impl& v):r(v){}
        int SetMaterialFlagsForAllAtomics(unsigned c,unsigned rgba)override{Require(c==clump&&r.plane_owned,"foreign billboard material");r.plane.material_flags=rgba;return 1;}
        void SetFrameIdentity(unsigned f)override{r.SetFrameIdentity(f);}
        void RotateFrame(unsigned f,pal4::GeoPlaneVector a,float angle,unsigned m)override{Require(std::isfinite(angle),"nonfinite billboard plane angle");const rw::V3d axis{a.x,a.y,a.z};r.Local(f).rotate(&axis,angle,Combine(m));}
        void ScaleFrame(unsigned f,pal4::GeoPlaneVector v,unsigned m)override{r.ScaleFrame(f,std::bit_cast<std::array<unsigned,3>>(v),m);}
        void TranslateFrame(unsigned f,pal4::GeoPlaneVector v,unsigned m)override{r.TranslateFrame(f,std::bit_cast<std::array<unsigned,3>>(v),m);}
        int UpdateFrameObjects(unsigned f)override{return r.UpdateFrameObjects(f);}
    } plane_color{*this};
    Impl(EffectTextures& t,EffectObjectCounts& c,bool game=true):textures(t),counts(c),game_owner(game){if(game_owner){pal4::EffectSystemObjectF::Construct(state,0,*this);state.words[4]=1u;++counts.created;}}
    ~Impl(){pal4::EffectVisualObject::Deinitialize(visual,*this);if(game_owner)pal4::EffectSystemObjectF::Destroy(state,*this);}
    void InitializeXmlDocument(pal4::EffectSystemObjectFState&,unsigned offset)override{Require(offset==56,"foreign billboard XML offset");}
    void DestroyXmlDocument(pal4::EffectSystemObjectFState&,unsigned offset)override{Require(offset==56,"foreign billboard XML destruction");}
    unsigned EffectSystemInstance()override{return system;}
    unsigned ReadWord(unsigned a)override{
        if(a==system+164)return counts.cylinders;
        // The object owner is its Dialog token, not the global instance counter.
        if(a==1u+48u)return camera_bound?camera:0;
        if(a==camera+4){Require(camera_bound,"billboard scene camera is not bound");return camera_frame;}
        if(a>=object&&a<object+sizeof(visual))return Word(visual,a-object);
        if(a>=geometry&&a<geometry+sizeof(plane))return Word(plane,a-geometry);
        throw std::logic_error("billboard read outside actual resource owners");
    }
    void WriteWord(unsigned a,unsigned v)override{
        if(a==system+164){counts.cylinders=v;return;}
        Require(a>=object&&a<object+sizeof(visual),"billboard write outside visual owner");Write(visual,a-object,v);
    }
    void WriteByte(unsigned a,std::uint8_t v)override{const auto p=a&~3u;const auto shift=(a%4)*8;WriteWord(p,(ReadWord(p)&~(255u<<shift))|(unsigned(v)<<shift));}
    void Free(unsigned a)override{Require(a==0||a==geometry,"billboard unexpected owned allocation");if(a==geometry)plane_owned=false;}
    const BinaryXmlAttribute* Attribute(unsigned d,std::string_view key){Require(d==1,"foreign billboard document");return document.FindAttribute(key);}
    std::string ReadString(unsigned d,std::string_view key,std::string_view fallback)override{const auto* a=Attribute(d,key);if(!a)return std::string(fallback);const auto* text=std::get_if<std::string>(&a->value);Require(text!=nullptr,"billboard texture name is not text");return *text;}
    float ReadFloat(unsigned d,std::string_view key,float fallback)override{const auto* a=Attribute(d,key);if(!a)return fallback;Require(!std::holds_alternative<std::string>(a->value),"billboard text-number conversion is not bound");return a->ToFloat(fallback);}
    int ReadInt(unsigned d,std::string_view key,int fallback)override{const auto* a=Attribute(d,key);if(!a)return fallback;if(const auto* f=std::get_if<float>(&a->value))return pal4::XmlFloatToInt(std::bit_cast<unsigned>(*f));Require(!std::holds_alternative<std::string>(a->value),"billboard text-number conversion is not bound");return std::bit_cast<int>(a->ToInt(std::bit_cast<unsigned>(fallback)));}
    unsigned FindTexture(std::string_view name)override{Require(!texture,"billboard texture already owned");texture=textures.Load(name);return 1;}
    unsigned LoadTexture(std::string_view name)override{return FindTexture(name);}
    void DestroyTexture(unsigned id)override{Require(id==1&&texture,"foreign billboard temporary texture");} // Plane retains the original decoded texture.
    unsigned AllocateObject(unsigned bytes)override{Require(bytes==sizeof(visual)&&state.words[29]==0,"billboard duplicate visual owner");return object;}
    bool InitializeObject(unsigned id,unsigned t,const std::array<float,2>& size,std::uint8_t alpha,std::uint8_t axis,std::uint8_t center)override{Require(id==object&&t==1,"foreign billboard visual initialization");dimensions=size;return pal4::EffectVisualObject::Initialize(visual,t,size_token,alpha,axis,center,*this)!=0;}
    void SetColor(unsigned id,unsigned rgba)override{Require(id==geometry&&plane_owned,"billboard color owner missing");(void)pal4::GeoPlaneObject::SetMaterialFlags(plane,rgba,plane_color);}
    void InitializeTransform(unsigned id)override{Require(id==object,"foreign billboard transform");(void)pal4::EffectVisualObject::InitializeTransform(visual,*this);}
    void AssignDocument(pal4::EffectSystemObjectFState&,unsigned d)override{Require(d==1,"foreign cached billboard document");}
    void QueryTaskValues(pal4::EffectSystemObjectFState& s,std::array<int,4>& values)override{Require(&s==&state,"foreign billboard task owner");std::array<std::uint8_t,4> rgba{};(void)pal4::EffectSystemObjectFColor::Get(s,rgba,color);for(unsigned i=0;i<4;++i)values[i]=rgba[i];}
    double Duration(pal4::EffectSystemObjectFState&)override{return pal4::EffectBaseAccess::DefaultFactor();}
    int FloatToLong(double v)override{return !std::isfinite(v)||v<-2147483648.0||v>=2147483648.0?std::numeric_limits<int>::min():static_cast<int>(v);}
    void WriteTaskBytes(pal4::EffectSystemObjectFState& s,const std::array<std::uint8_t,4>& rgba)override{(void)pal4::EffectSystemObjectFColor::Set(s,rgba,color);}
    void UpdateObject(unsigned id,unsigned first,unsigned second,unsigned c)override{
        Require(id==object,"foreign billboard frame owner");Require(c||visual.geometry_mode||!visual.transform_mode,"billboard frame requires actual scene camera");
        (void)pal4::EffectVisualObject::Update(visual,first,second,c,*this);
    }
    void InitializeFacet(pal4::EffectSystemObjectFState& s,unsigned offset)override{Require(&s==&state&&offset==20,"foreign billboard visibility facet");(void)pal4::EffectSystemObjectFFacet::Stop(s,*this);}
    unsigned FindWorld(unsigned id)override{Require(id==clump&&plane_owned,"foreign billboard clump");return 0;} // Explicit portable effect queue owns this plane, no world membership.
    unsigned RemoveClump(unsigned,unsigned)override{throw std::logic_error("billboard world attachment is not bound");}
    unsigned Allocate(unsigned bytes)override{Require(bytes==sizeof(plane)&&!plane_owned,"billboard duplicate plane allocation");plane={};plane_owned=true;return geometry;}
    void WriteGeometryByte(unsigned a,std::uint8_t v)override{const auto p=a&~3u;const auto shift=(a%4)*8;WriteGeometryWord(p,(ReadGeometryWord(p)&~(255u<<shift))|(unsigned(v)<<shift));}
    void WriteGeometryWord(unsigned a,unsigned v)override{Require(plane_owned&&a>=geometry,"billboard plane allocation missing");Write(plane,a-geometry,v);}
    unsigned ReadGeometryWord(unsigned a)override{Require(plane_owned&&a>=geometry,"billboard plane allocation missing");return Word(plane,a-geometry);}
    bool InitializeGeometry(unsigned g,unsigned t,unsigned size,std::uint8_t option,unsigned center)override{
        Require(g==geometry&&plane_owned&&t==1&&texture&&size==size_token,"invalid billboard mesh creation");
        for(float f:dimensions)Require(std::isfinite(f),"nonfinite billboard plane dimensions");
        const auto data=pal4::GeoPlaneObject::MeshData(dimensions,static_cast<std::uint8_t>(center));
        mesh={};mesh.saturation={1,1,1};mesh.textures.push_back(texture->image);
        for(const auto& triangle:data.triangles)for(auto i:triangle)mesh.vertices.push_back({{data.positions[i][0],data.positions[i][1],data.positions[i][2]},{data.texcoords[i][0],data.texcoords[i][1]},{0,0},{1,1,1,1}});
        mesh.draws.push_back({0,static_cast<unsigned>(mesh.vertices.size()),0,-1,{1,1,1,1}});
        for(unsigned a=0;a<3;++a)mesh.minimum[a]=mesh.maximum[a]=mesh.vertices.front().position[a];
        for(const auto& v:mesh.vertices)for(unsigned a=0;a<3;++a){mesh.minimum[a]=std::min(mesh.minimum[a],v.position[a]);mesh.maximum[a]=std::max(mesh.maximum[a],v.position[a]);}
        plane.active=1;plane.option=option;plane.clump=clump;plane.frame=child;plane.width=dimensions[0];plane.height=dimensions[1];plane.scale={1,1,1};plane.material_flags=0xffffffff;
        plane.vertex_bounds={0,0,0x3f800000,0x3f800000};child_local.setIdentity();Refresh();return true;
    }
    void DestroyGeometry(unsigned id)override{Require(id==geometry&&plane_owned,"foreign billboard geometry destruction");mesh={};plane={};}
    unsigned CreateFrame()override{Require(!root_owned,"billboard root already owned");root_owned=true;local.setIdentity();Refresh();return root;}
    void DestroyFrame(unsigned id)override{Require(id==root&&root_owned,"foreign billboard root destruction");root_owned=false;}
    rw::Matrix& Local(unsigned id){Require((id==root&&root_owned)||(id==child&&plane_owned),"billboard frame is not owned");return id==root?local:child_local;}
    void BindCamera(const RenderCamera& c){
        Finite(c.eye);Finite(c.right);Finite(c.up);Finite(c.at);
        auto& m=camera_world;
        m.right={c.right[0],c.right[1],c.right[2]};
        m.up={c.up[0],c.up[1],c.up[2]};
        m.at={c.at[0],c.at[1],c.at[2]};
        m.pos={c.eye[0],c.eye[1],c.eye[2]};
        m.update();
        camera_bound=true;
    }
    void Refresh(){rw::Matrix::mult(&world,&local,&parent);rw::Matrix result{};rw::Matrix::mult(&result,&child_local,&world);output=Numbers(result);}
    void SetFrameIdentity(unsigned id)override{Local(id).setIdentity();}
    void ScaleFrame(unsigned id,const std::array<unsigned,3>& words,unsigned mode)override{const auto v=std::bit_cast<std::array<float,3>>(words);Finite(v);const rw::V3d value{v[0],v[1],v[2]};Local(id).scale(&value,Combine(mode));}
    void RotateFrame(unsigned id,unsigned axis,float angle,unsigned mode)override{Require(std::isfinite(angle),"nonfinite billboard rotation");const auto v=Axis(axis);Local(id).rotate(&v,angle,Combine(mode));}
    void TranslateFrame(unsigned id,const std::array<unsigned,3>& words,unsigned mode)override{const auto v=std::bit_cast<std::array<float,3>>(words);Finite(v);const rw::V3d value{v[0],v[1],v[2]};Local(id).translate(&value,Combine(mode));}
    std::uint8_t UpdateFrameObjects(unsigned id)override{(void)Local(id);Refresh();return 1;}
    void AddFrameChild(unsigned p,unsigned c)override{Require(p==root&&root_owned&&c==child&&plane_owned,"invalid billboard parent attachment");Refresh();}
    int SetGeometryState(unsigned id,int mode)override{Require(id==geometry&&plane_owned,"foreign billboard cull owner");return pal4::GeoPlaneObject::SetGeometryMode(plane,mode);}
    void NoopUpdate(unsigned,unsigned)override{} // Verified original nullsub callback, not missing work.
    unsigned ReadObjectWord(unsigned a)override{return ReadWord(a);}
    pal4::EffectMatrix GetObjectTransform(unsigned id)override{Require(id==root||(id==camera_frame&&camera_bound),"billboard camera/frame not bound");const auto& m=id==root?world:camera_world;return std::bit_cast<pal4::EffectMatrix>(m);}
    void Normalize(pal4::EffectVector3& v)override{std::array<float,3> p{v.x,v.y,v.z};(void)rw_math::Normalize(p,p);v={p[0],p[1],p[2]};}
    pal4::EffectMatrix SetupParentTransform(unsigned id)override{Require(id==root,"foreign billboard inverse root");rw::Matrix inverse{},result{};rw::Matrix::invert(&inverse,&world);rw::Matrix::mult(&result,&inverse,&local);return std::bit_cast<pal4::EffectMatrix>(result);}
    void TransformVector(pal4::EffectVector3& v,const pal4::EffectMatrix& m)override{rw::V3d p{v.x,v.y,v.z};const auto matrix=std::bit_cast<rw::Matrix>(m);rw::V3d::transformVectors(&p,&p,1,&matrix);v={p.x,p.y,p.z};}
    void UpdateMatrix(pal4::EffectMatrix& m)override{auto matrix=std::bit_cast<rw::Matrix>(m);matrix.update();m=std::bit_cast<pal4::EffectMatrix>(matrix);}
    void ApplyMatrix(unsigned id,const pal4::EffectMatrix& m,unsigned mode)override{const auto matrix=std::bit_cast<rw::Matrix>(m);Local(id).transform(&matrix,Combine(mode));}
    std::uint8_t RenderWithStates(unsigned,unsigned,unsigned)override{throw std::logic_error("billboard draws through actual EffectRenderer");}
};
EffectBillboard::EffectBillboard(const BinaryXmlNode& n,EffectTextures& t,EffectObjectCounts& c):impl_(std::make_unique<Impl>(t,c)){
    Require(n.name=="BillBordObject","wrong billboard configuration class");impl_->document=n;
    Require(pal4::EffectSystemObjectF::LoadConfiguration(impl_->state,1,*impl_)!=0&&impl_->plane_owned,"billboard configuration failed");
}
EffectBillboard::EffectBillboard(std::shared_ptr<const EffectTexture> texture,EffectTextures& t,EffectObjectCounts& c,const std::array<std::uint32_t,3>& source,std::array<float,2> size,bool mode,std::uint8_t axis,std::uint32_t center,bool strip):impl_(std::make_unique<Impl>(t,c,false)){
    auto& p=*impl_;Require(bool(texture),"particle collection texture absent");p.texture=std::move(texture);p.dimensions=size;
    p.visual.geometry_mode=strip;
    pal4::EffectVisualObjectState origin{};origin.owner=source[0];origin.source=source[1];origin.context=source[2];
    Require(pal4::EffectVisualObject::InitializeFromObject(p.visual,origin,1u,Impl::size_token,mode?1u:0u,axis,center,p)!=0u,"particle collection visual initialization failed");
}
EffectBillboard::EffectBillboard(std::shared_ptr<const EffectTexture> texture,EffectTextures& t,EffectObjectCounts& c,std::array<float,2> size,bool blend,bool axis,bool center,bool strip):impl_(std::make_unique<Impl>(t,c,false)){
    auto& p=*impl_;Require(bool(texture),"sequence visual texture absent");p.texture=std::move(texture);p.dimensions=size;p.visual.transform_mode=1u;p.visual.property_flag=1u;
    p.visual.geometry_mode=strip;
    Require(pal4::EffectVisualObject::Initialize(p.visual,1u,Impl::size_token,blend?1u:0u,axis?1u:0u,center?1u:0u,p)!=0u,"sequence visual initialization failed");
}
std::uint32_t EffectBillboard::VisualWord(std::uint32_t offset)const{return Word(impl_->visual,offset);}
void EffectBillboard::SetVisualWord(std::uint32_t offset,std::uint32_t value){Write(impl_->visual,offset,value);}
void EffectBillboard::InitializeVisualTransform(){(void)pal4::EffectVisualObject::InitializeTransform(impl_->visual,*impl_);}
void EffectBillboard::UpdateVisual(double elapsed){auto& p=*impl_;Require(p.camera_bound || p.visual.geometry_mode || !p.visual.transform_mode,"sequence visual requires the actual scene camera");const auto bits=std::bit_cast<std::array<std::uint32_t,2>>(elapsed);(void)pal4::EffectVisualObject::Update(p.visual,bits[0],bits[1],p.camera_bound?Impl::camera:0u,p);}
void EffectBillboard::SetVisualUV(const std::array<std::uint32_t,4>& bounds){
    struct Geometry final:pal4::IGeoPlaneGeometryRuntime {
        Impl& p;std::array<std::uint32_t,8> uv{};explicit Geometry(Impl& value):p(value){}
        std::uint32_t ReadWord(std::uint32_t a)override{if(a==0xa018u)return 0xb000u;if(a==0xb034u)return 0xc000u;throw std::logic_error("foreign sequence plane geometry");}
        void WriteWord(std::uint32_t a,std::uint32_t v)override{Require(a>=0xc000u && a<0xc020u && (a-0xc000u)%4u==0u,"foreign sequence UV address");uv[(a-0xc000u)/4u]=v;}
        void LockGeometry(std::uint32_t a,std::uint32_t flags)override{Require(a==0xb000u && flags==16u,"sequence UV lock");}
        int UnlockGeometry(std::uint32_t a)override{Require(a==0xb000u && p.mesh.vertices.size()==6u,"sequence UV unlock");constexpr unsigned order[]{0,1,2,1,3,2};for(unsigned i=0;i<6u;++i)for(unsigned j=0;j<2u;++j)p.mesh.vertices[i].uv0[j]=std::bit_cast<float>(uv[order[i]*2u+j]);return 1;}
    } runtime(*impl_);
    impl_->plane.atomic=0xa000u;(void)pal4::GeoPlaneObject::UpdateGeometryVertices(impl_->plane,bounds,runtime);
}
void EffectBillboard::SetCollectionEnabled(std::uint8_t enabled){(void)pal4::EffectVisualObject::SetEnabled(impl_->visual,enabled,*impl_);}
void EffectBillboard::InitializeCollectionTransform(const std::array<std::uint32_t,4>& value){for(unsigned i=0;i<4u;++i)impl_->visual.translation[i]=value[i];(void)pal4::EffectVisualObject::InitializeTransform(impl_->visual,*impl_);}
void EffectBillboard::SetCollectionColor(const std::array<std::uint8_t,4>& color){impl_->SetColor(Impl::geometry,std::bit_cast<std::uint32_t>(color));}
std::array<std::uint8_t,4> EffectBillboard::CollectionColor()const{return std::bit_cast<std::array<std::uint8_t,4>>(impl_->plane.material_flags);}
void EffectBillboard::UpdateCollection(const std::array<std::uint32_t,3>& origin,const std::array<std::uint32_t,4>& position_and_rotation,const std::array<std::uint32_t,2>& scale,std::uint32_t low,std::uint32_t high){
    auto& p=*impl_;p.visual.owner=origin[0];p.visual.source=origin[1];p.visual.context=origin[2];
    std::copy(position_and_rotation.begin(),position_and_rotation.end(),p.visual.translation);
    for(unsigned i=0;i<2u;++i)p.visual.scale[i]=scale[i];
    Require(p.camera_bound || p.visual.geometry_mode || !p.visual.transform_mode,"particle collection requires the actual scene camera");
    (void)pal4::EffectVisualObject::Update(p.visual,low,high,p.camera_bound?Impl::camera:0u,p);
}
EffectBillboard::~EffectBillboard()=default;
const Scene& EffectBillboard::Mesh()const{return impl_->mesh;}
const std::array<float,16>& EffectBillboard::Transform()const{return impl_->output;}
std::array<float,16> EffectBillboard::RootTransform()const{return Numbers(impl_->world);}
void EffectBillboard::SetDetachedRootTransform(const std::array<float,16>& transform){
    impl_->local=Matrix(transform);impl_->parent.setIdentity();impl_->Refresh();
}
bool EffectBillboard::RenderLast()const{return (impl_->state.words[2]&0xffu)!=0;}
bool EffectBillboard::Visible()const{return (impl_->state.words[1]&255)&&(impl_->state.words[1]>>24);}
double EffectBillboard::Duration()const{return pal4::EffectBaseAccess::DefaultFactor();}
void EffectBillboard::SetSceneCamera(const RenderCamera& c){impl_->BindCamera(c);}
std::array<float,16> EffectBillboard::DrawTransform(const RenderCamera& pose)const{
    const auto& p=*impl_;
    const auto& camera=p.camera_world;
    const auto matches=[](const rw::V3d& a,const auto& b){
        return a.x==b[0] && a.y==b[1] && a.z==b[2];
    };
    if(p.visual.geometry_mode || !p.visual.transform_mode ||
       (p.camera_bound && matches(camera.pos,pose.eye) &&
        (p.visual.property_flag || matches(camera.up,pose.up))))
        return p.output;

    // Native camera list +68 runs before billboard updates. VK commits
    // overrides after simulation, so reorient only the draw plane on a
    // camera change. Never tick the object's animation or rewrite its pose.
    Impl draw(p.textures,p.counts,false);
    draw.BindCamera(pose);
    draw.plane=p.plane;
    draw.plane_owned=p.plane_owned;
    draw.root_owned=p.root_owned;
    draw.parent=p.parent;
    draw.local=p.local;
    draw.world=p.world;
    auto visual=p.visual;
    (void)pal4::EffectVisualObject::UpdateTransform(visual,Impl::camera,draw);
    return draw.output;
}
void EffectBillboard::SetParentTransform(const std::array<float,16>& m){impl_->parent=Matrix(m);impl_->Refresh();}
void EffectBillboard::Show(bool show){if(show)(void)pal4::EffectSystemObjectFFacet::Start(impl_->state,*impl_);else(void)pal4::EffectSystemObjectFFacet::Stop(impl_->state,*impl_);}
void EffectBillboard::Reset(){(void)pal4::EffectSystemObjectF::ReapplyCachedConfiguration(impl_->state,*impl_);}
std::array<float,3> EffectBillboard::Scale()const{std::array<unsigned,3> v{};(void)pal4::EffectSystemObjectFAccess::GetScale(impl_->state,v,*impl_);return std::bit_cast<std::array<float,3>>(v);}
void EffectBillboard::SetScale(std::array<float,3> v,bool relative){Finite(v);(void)pal4::EffectSystemObjectFTransform::SetScale(impl_->state,v[0],v[1],relative,impl_->transform);}
void EffectBillboard::SetRotation(std::array<float,3> v,bool relative){Finite(v);(void)pal4::EffectSystemObjectFTransform::SetRotation(impl_->state,v[0],relative,impl_->transform);}
std::array<float,3> EffectBillboard::Rotation()const{std::array<unsigned,3> v{};(void)pal4::EffectSystemObjectFAccess::GetRotation(impl_->state,v,0,*impl_);return std::bit_cast<std::array<float,3>>(v);}
void EffectBillboard::SetPosition(std::array<float,3> v,bool relative){Finite(v);(void)pal4::EffectSystemObjectFTransform::SetPosition(impl_->state,v,relative,impl_->transform);}
std::array<float,3> EffectBillboard::Position()const{std::array<unsigned,3> v{};(void)pal4::EffectSystemObjectFAccess::GetPosition(impl_->state,v,*impl_);return std::bit_cast<std::array<float,3>>(v);}
std::uint32_t EffectBillboard::TaskFacet(std::uint32_t owner,std::string_view task)const{unsigned facet{};(void)pal4::EffectTaskSlotResolver::Resolve(owner,task,facet);return facet;}
void EffectBillboard::BindMessageParent(std::uint32_t owner){Require(owner && (!impl_->state.words[4] || impl_->state.words[4]==owner),"billboard message parent mismatch");impl_->state.words[4]=owner;}
std::uint32_t EffectBillboard::QueueMessage(std::uint32_t id,std::uint32_t opaque,pal4::IEffectSystemObjectFQueueRuntime& runtime){Require(impl_->state.words[4]!=0u,"billboard message parent is not bound");return pal4::EffectSystemObjectFQueue::Add(impl_->state,id,opaque,runtime);}
void EffectBillboard::SetColor(std::array<std::uint8_t,4> c){(void)pal4::EffectSystemObjectFColor::Set(impl_->state,c,impl_->color);}
std::array<std::uint8_t,4> EffectBillboard::Color()const{std::array<std::uint8_t,4> c{};(void)pal4::EffectSystemObjectFColor::Get(impl_->state,c,impl_->color);return c;}
void EffectBillboard::SetColorMode(std::uint8_t){} // Original color-mode facet is the shared constant-return game callback.
void EffectBillboard::SetTimedMode(bool enabled){pal4::EffectSystemObjectF::SetTimedMode(impl_->state,enabled,*impl_);}
void EffectBillboard::Advance(double elapsed){Require(std::isfinite(elapsed)&&elapsed>=0,"invalid billboard delta");pal4::EffectSystemObjectFFrame::Update(impl_->state,elapsed,*impl_);}
EffectRenderState EffectBillboard::RenderState()const{EffectRenderState s;s.destination=impl_->plane.option?EffectBlendFactor::one:EffectBlendFactor::inverse_source_alpha;s.cull=static_cast<EffectCullMode>(impl_->plane.geometry_state);return s;}
std::vector<DrawAppearance> EffectBillboard::Appearance()const{const auto c=Color();std::array<float,4> rgba{};for(unsigned i=0;i<4;++i)rgba[i]=float(c[i])/255.f;return std::vector<DrawAppearance>(impl_->mesh.draws.size(),{Visible(),rgba});}
void EffectBillboard::WriteReport(std::ostream& out)const{const auto& s=*impl_;out<<std::setprecision(9)<<"{\"class\":\"BillBordObject\",\"visible\":"<<(Visible()?"true":"false")<<",\"texture\":"<<std::quoted(s.texture->member)<<",\"triangles\":"<<s.mesh.vertices.size()/3<<",\"state\":[";for(unsigned i=0;i<s.state.words.size();++i){if(i)out<<',';out<<s.state.words[i];}out<<"],\"matrix\":[";for(unsigned i=0;i<16;++i){if(i)out<<',';out<<s.output[i];}out<<"]}";}
}
