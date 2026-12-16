#include "core/effects/effect_strip.h"
#include "core/effects/strip_revolute_frame.h"
#include "core/effects/effect_transform.h"
#include "core/scene/world.h"
#include "core/effects/strip_configuration.h"
#include "core/effects/strip_control.h"
#include "core/effects/strip_properties.h"
#include "core/effects/strip_task_slot_resolver.h"
#include "core/effects/strip_queue.h"
#include "core/effects/strip_frame.h"
#include "core/effects/strip_color.h"
#include "core/effects/strip_updater.h"
#include "core/effects/strip_world_facet.h"
#include "core/effects/strip_atomic_object.h"
#include "core/math/geo_plane.h"
#include "core/effects/effect_base_access.h"
#include "core/resources/xml_float_to_int.h"
#include <bit>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <stdexcept>
namespace pal4::portable {
namespace {
void Require(bool value,const char* message){if(!value)throw std::logic_error(message);}
void Finite(std::array<float,3> v){for(float f:v)Require(std::isfinite(f),"nonfinite strip transform");}
std::array<float,3> Triple(const pal4::StripObjectState& s,unsigned i){return {std::bit_cast<float>(s.words[i]),std::bit_cast<float>(s.words[i+1]),std::bit_cast<float>(s.words[i+2])};}
struct MeshSink final:pal4::IStripMeshSink {
    std::vector<Vertex> vertices;std::vector<std::array<unsigned,3>> triangles;
    void WriteVertex(unsigned geometry,unsigned i,pal4::StripPoint p,pal4::StripUv uv)override{
        Require(geometry==1&&i<vertices.size(),"invalid emitted strip vertex");vertices[i]={{p.x,p.y,p.z},{uv.u,uv.v},{0,0},{1,1,1,1}};
    }
    void SetTriangle(unsigned geometry,unsigned i,unsigned a,unsigned b,unsigned c,unsigned material)override{
        Require(geometry==1&&material==1&&i<triangles.size()&&a<vertices.size()&&b<vertices.size()&&c<vertices.size(),"invalid emitted strip triangle");triangles[i]={a,b,c};
    }
};
}
struct EffectStrip::Impl final:pal4::IStripObjectRuntime,pal4::IStripConfigurationRuntime,
    pal4::IStripControlRuntime,pal4::IStripPropertyRuntime,pal4::IStripFrameRuntime,
    pal4::IStripColorRuntime,pal4::IStripUpdateRuntime,pal4::IStripWorldFacetRuntime,
    pal4::IStripObjectPlaybackRuntime,pal4::IGeoPlaneRuntime,pal4::IGeoPlaneGeometryRuntime {
    static constexpr unsigned model=0x1000,clump=0x2000,frame=0x3000,atomic=0x4000,geometry=0x6000,uv_base=0x7000;
    EffectObjectCounts& counts;EffectTextures& textures;BinaryXmlNode document;
    pal4::StripObjectState state{};pal4::GeoPlaneState plane{};Scene mesh;
    std::shared_ptr<const EffectTexture> texture;std::array<unsigned,8> uv{};
    EffectMatrix local=IdentityEffectMatrix(),parent=IdentityEffectMatrix(),matrix=IdentityEffectMatrix();
    std::string texture_name;bool geometry_live{},uv_locked{};
    Impl(EffectObjectCounts& c,EffectTextures& t):counts(c),textures(t){pal4::StripObject::Construct(state,*this);++counts.created;}
    ~Impl(){mesh={};texture.reset();pal4::StripObject::Destroy(state,*this);}
    bool Straight()const{return (state.words[35]&255)!=0;}
    unsigned SystemInstance()override{return 0x5000;}
    unsigned ReadWord(unsigned address)override{
        if(address==0x50a4)return counts.cylinders; // Shared original +164 visual-object count (legacy field name).
        if(address==atomic+24&&geometry_live)return geometry;
        if(address==geometry+52&&geometry_live)return uv_base;
        throw std::logic_error("strip read outside actual geometry/counter fields");
    }
    void WriteWord(unsigned address,unsigned value)override{
        if(address==0x50a4){counts.cylinders=value;return;}
        Require(uv_locked&&address>=uv_base&&address<uv_base+32&&address%4==0,"strip UV write outside locked geometry");uv[(address-uv_base)/4]=value;
    }
    std::uint8_t ConstructorStackByte()override{return 0;}
    void FreeBuffer(unsigned address)override{Require(!address,"strip auxiliary vector still owns memory");}
    void FreeObject(pal4::StripObjectState&)override{throw std::logic_error("strip unique owner cannot delete itself");}
    const BinaryXmlAttribute* Attribute(unsigned d,std::string_view key){Require(d==1,"foreign strip configuration");return document.FindAttribute(key);}
    std::string_view ReadTextureName(unsigned d,std::string_view key,unsigned fallback)override{
        Require(fallback==0x8e425c,"foreign strip texture default");texture_name.clear();if(const auto* a=Attribute(d,key))if(const auto* text=std::get_if<std::string>(&a->value))texture_name=*text;return texture_name;
    }
    int ReadInt(unsigned d,std::string_view key,int fallback)override{
        const auto* a=Attribute(d,key);if(!a)return fallback;
        if(const auto* f=std::get_if<float>(&a->value))return pal4::XmlFloatToInt(std::bit_cast<unsigned>(*f));
        Require(std::holds_alternative<std::int32_t>(a->value)||std::holds_alternative<std::int8_t>(a->value),"strip XML text-number conversion is not bound");return std::bit_cast<int>(a->ToInt(std::bit_cast<unsigned>(fallback)));
    }
    float ReadFloat(unsigned d,std::string_view key,float fallback)override{
        const auto* a=Attribute(d,key);if(!a)return fallback;
        Require(std::holds_alternative<float>(a->value)||std::holds_alternative<std::int32_t>(a->value)||std::holds_alternative<std::int8_t>(a->value),"strip XML text-number conversion is not bound");return a->ToFloat(fallback);
    }
    unsigned FindTexture(std::string_view name)override{Require(!texture,"strip texture already owned");texture=textures.Load(name);return 1;}
    unsigned LoadTexture(std::string_view name)override{return FindTexture(name);}
    int FloatToInt(float f)override{return FloatToInt(double(f));}
    int FloatToInt(double f)override{return !std::isfinite(f)||f<-2147483648.0||f>=2147483648.0?std::numeric_limits<int>::min():static_cast<int>(f);}
    void TextureSize(unsigned id,int& w,int& h)override{Require(id==1&&texture,"strip texture is not owned");w=static_cast<int>(texture->image.width);h=static_cast<int>(texture->image.height);}
    unsigned CopyDocument(unsigned d)override{Require(d==1,"foreign strip document copy");return 1;}
    void ReleaseTexture(unsigned id)override{Require(id==1&&texture,"foreign temporary strip texture");} // Mesh and owner retain the decoded texture.
    void ReleaseTexturePath(std::string_view p)override{Require(p.starts_with("gamedata\\effect\\tex\\"),"foreign strip texture path");}
    void FinishMesh(const std::vector<Vertex>& vertices,const std::vector<std::array<unsigned,3>>& triangles){
        Require(!geometry_live&&texture&&!triangles.empty(),"strip geometry already bound or empty");mesh.saturation={1,1,1};mesh.textures.push_back(texture->image);
        for(const auto& triangle:triangles)for(auto index:triangle)mesh.vertices.push_back(vertices.at(index));
        mesh.draws.push_back({0,static_cast<unsigned>(mesh.vertices.size()),0,-1,{1,1,1,1}});
        for(unsigned a=0;a<3;++a)mesh.minimum[a]=mesh.maximum[a]=mesh.vertices.front().position[a];
        for(const auto& v:mesh.vertices)for(unsigned a=0;a<3;++a){Require(std::isfinite(v.position[a]),"nonfinite emitted strip mesh");mesh.minimum[a]=std::min(mesh.minimum[a],v.position[a]);mesh.maximum[a]=std::max(mesh.maximum[a],v.position[a]);}
        geometry_live=true;state.words[33]=frame;state.words[34]=clump;
    }
    void CreateCylinder(pal4::StripObjectState& s,unsigned t,const pal4::StripVisualParameters& p)override{
        Require(&s==&state&&t==1&&p.cylinder_borders>0&&p.cylinder_loops>0&&
            std::uint64_t(p.cylinder_borders)*p.cylinder_loops<=65536,"strip cylinder exceeds mesh budget");
        std::vector<pal4::StripPoint> points;(void)pal4::StripAtomicObject::AppendCylinderPath(points,p.cylinder_borders,p.width,p.cylinder_top_radius,p.cylinder_bottom_radius,p.cylinder_loops);
        Require(points.size()>=2&&p.height>0,"strip cylinder mesh has no valid segments");MeshSink sink;sink.vertices.resize(points.size()*2);sink.triangles.resize(points.size()*2-2);
        pal4::StripAtomicObject::EmitMesh(1,1,points,p.height,p.flip_uv,sink);FinishMesh(sink.vertices,sink.triangles);s.words[37]=atomic;
        (void)pal4::StripFrame::Rebuild(s,*this);if((s.words[25]>>24)==255)s.words[25]-=0x01000000u;
        (void)SetClumpMaterialColor(clump,s.words[25]);
    }
    void CreateStraight(pal4::StripObjectState& s,unsigned t,const pal4::StripVisualParameters& p)override{
        Require(&s==&state&&t==1,"foreign straight strip creation");const auto data=pal4::GeoPlaneObject::MeshData({p.width,p.height},p.center);
        std::vector<Vertex> vertices;for(unsigned i=0;i<4;++i)vertices.push_back({{data.positions[i][0],data.positions[i][1],data.positions[i][2]},{data.texcoords[i][0],data.texcoords[i][1]},{0,0},{1,1,1,1}});
        FinishMesh(vertices,{data.triangles.begin(),data.triangles.end()});s.words[38]=model;
        plane.active=1;plane.atomic=atomic;plane.frame=frame;plane.clump=clump;plane.width=p.width;plane.height=p.height;
        plane.rotation_first=p.render_state;plane.option=p.alpha_blend;plane.scale={1,1,1};plane.material_flags=0xffffffffu;
        plane.vertex_bounds={0,0,0x3f800000,0x3f800000};uv={0,0,0,0x3f800000,0x3f800000,0,0x3f800000,0x3f800000};
        if((s.words[25]>>24)==255)s.words[25]-=0x01000000u;
        SetColor(model,s.words[25]);SetRotation(model,Triple(s,19));SetScale(model,Triple(s,16));SetPosition(model,Triple(s,22));
        (void)pal4::GeoPlaneObject::SetVertexOrientation(plane,p.flip_uv,*this);(void)pal4::GeoPlaneObject::SetGeometryMode(plane,p.cull_mode);
        if(s.words[40]&255)UpdateGeometryVertices(model,{std::bit_cast<float>(s.words[49]),std::bit_cast<float>(s.words[50]),std::bit_cast<float>(s.words[51]),std::bit_cast<float>(s.words[52])});
    }
    void CheckModel(unsigned id)const{Require(id==model&&geometry_live&&plane.active,"strip plane is not owned");}
    void SetColor(unsigned id,unsigned rgba)override{CheckModel(id);(void)pal4::GeoPlaneObject::SetMaterialFlags(plane,rgba,*this);}
    void SetRotation(unsigned id,const std::array<float,3>& v)override{CheckModel(id);Finite(v);(void)pal4::GeoPlaneObject::SetRotation(plane,{v[0],v[1],v[2]},false,*this);}
    void SetScale(unsigned id,const std::array<float,3>& v)override{CheckModel(id);Finite(v);(void)pal4::GeoPlaneObject::SetScale(plane,{v[0],v[1],v[2]},false,*this);}
    void SetPosition(unsigned id,const std::array<float,3>& v)override{CheckModel(id);Finite(v);(void)pal4::GeoPlaneObject::SetPosition(plane,{v[0],v[1],v[2]},false,*this);}
    void UpdateGeometryVertices(unsigned id,const std::array<float,4>& values)override{CheckModel(id);(void)pal4::GeoPlaneObject::UpdateGeometryVertices(plane,std::bit_cast<std::array<unsigned,4>>(values),*this);}
    void UpdateFrameProperties(pal4::StripObjectState& s)override{Require(&s==&state,"foreign strip frame");(void)pal4::StripFrame::Rebuild(s,*this);}
    std::uint8_t UpdateFrame(pal4::StripObjectState& s)override{UpdateFrameProperties(s);return 1;}
    unsigned UpdateStraight(unsigned id,pal4::StripTransformKind k,const std::array<float,3>& v)override{
        if(k==pal4::StripTransformKind::Scale)SetScale(id,v);else if(k==pal4::StripTransformKind::Rotation)SetRotation(id,v);else SetPosition(id,v);return 1;
    }
    void Combine(unsigned id,const EffectMatrix& op,unsigned mode){Require(id==frame&&geometry_live&&(mode==0||mode==2),"invalid strip frame operation");local=mode==0?op:MultiplyEffectMatrices(op,local);}
    void SetIdentity(unsigned id)override{Require(id==frame&&geometry_live,"foreign strip identity frame");local=IdentityEffectMatrix();}
    void Scale(unsigned id,const std::array<float,3>& v,unsigned mode)override{Finite(v);auto op=IdentityEffectMatrix();for(unsigned a=0;a<3;++a)op[a*5]=v[a];Combine(id,op,mode);}
    void Rotate(unsigned id,const std::array<float,3>& axis,float angle,unsigned mode)override{
        unsigned selected=3;for(unsigned a=0;a<3;++a)if(axis[a]==1&&axis[(a+1)%3]==0&&axis[(a+2)%3]==0)selected=a;
        Require(selected<3&&std::isfinite(angle),"strip frame rotation axis is not canonical");std::array<float,3> v{};v[selected]=angle;Combine(id,InstanceMatrix({0,0,0},v),mode);
    }
    void Translate(unsigned id,const std::array<float,3>& v,unsigned mode)override{Finite(v);auto op=IdentityEffectMatrix();for(unsigned a=0;a<3;++a)op[12+a]=v[a];Combine(id,op,mode);}
    std::uint8_t UpdateObjects(unsigned id)override{Require(id==frame&&geometry_live,"foreign strip frame update");matrix=MultiplyEffectMatrices(parent,local);return 1;}
    void SetFrameIdentity(unsigned id)override{SetIdentity(id);}
    void RotateFrame(unsigned id,pal4::GeoPlaneVector a,float f,unsigned mode)override{Rotate(id,{a.x,a.y,a.z},f,mode);}
    void ScaleFrame(unsigned id,pal4::GeoPlaneVector v,unsigned mode)override{Scale(id,{v.x,v.y,v.z},mode);}
    void TranslateFrame(unsigned id,pal4::GeoPlaneVector v,unsigned mode)override{Translate(id,{v.x,v.y,v.z},mode);}
    int UpdateFrameObjects(unsigned id)override{return UpdateObjects(id);}
    int SetMaterialFlagsForAllAtomics(unsigned id,unsigned)override{Require(id==clump&&geometry_live,"foreign strip material owner");return 1;}
    std::uint8_t SetClumpMaterialColor(unsigned id,unsigned color)override{(void)SetMaterialFlagsForAllAtomics(id,color);if(Straight())plane.material_flags=color;return 1;}
    void LockGeometry(unsigned id,unsigned flags)override{Require(id==geometry&&geometry_live&&flags==16&&!uv_locked,"invalid strip UV lock");uv_locked=true;}
    int UnlockGeometry(unsigned id)override{
        Require(id==geometry&&uv_locked,"strip UV geometry is not locked");uv_locked=false;
        constexpr unsigned order[]{0,1,2,1,3,2};Require(mesh.vertices.size()==6,"strip UV update requires plane mesh");
        for(unsigned i=0;i<6;++i)for(unsigned a=0;a<2;++a)mesh.vertices[i].uv0[a]=std::bit_cast<float>(uv[order[i]*2+a]);
        return 1;
    }
    pal4::StripPlaybackSample ReadPlayback(pal4::StripObjectState& s,unsigned offset)override{Require(&s==&state&&offset==44,"foreign strip playback facet");std::array<std::uint8_t,4> c{};(void)pal4::StripColor::Get(s,c);return {c[3],c[0],c[1],c[2]};}
    void WritePlayback(pal4::StripObjectState& s,unsigned offset,const std::array<std::uint8_t,4>& c)override{Require(&s==&state&&offset==44,"foreign strip playback write");(void)pal4::StripColor::Set(s,c,*this);}
    int StartFacet(pal4::StripObjectState& s,unsigned offset)override{return ReadPlayback(s,offset).remaining;}
    double Duration(pal4::StripObjectState&)override{return pal4::EffectBaseAccess::DefaultFactor();}
    unsigned ResolveWorld(unsigned id)override{Require(id==clump&&geometry_live,"foreign strip world query");return 0;} // Explicit effect queue owns this mesh.
    std::uint8_t RemoveClump(unsigned,unsigned)override{throw std::logic_error("strip world attachment is not bound");}
};
EffectStrip::EffectStrip(const BinaryXmlNode& node,EffectTextures& textures,EffectObjectCounts& counts):impl_(std::make_unique<Impl>(counts,textures)){
    Require(node.name=="StripObject","wrong strip configuration class");impl_->document=node;
    Require(pal4::StripConfiguration::Load(impl_->state,1,*impl_)!=0&&impl_->geometry_live,"original strip configuration failed");
}
EffectStrip::~EffectStrip()=default;
const Scene& EffectStrip::Mesh()const{return impl_->mesh;}
const std::array<float,16>& EffectStrip::Transform()const{return impl_->matrix;}
bool EffectStrip::RenderLast()const{return (impl_->state.words[2]&0xffu)!=0;}
bool EffectStrip::Visible()const{return (impl_->state.words[1]&255)&&(impl_->state.words[1]>>24);}
double EffectStrip::Duration()const{return pal4::EffectBaseAccess::DefaultFactor();}
void EffectStrip::SetParentTransform(const std::array<float,16>& parent){ValidateEffectMatrix(parent);impl_->parent=parent;(void)impl_->UpdateObjects(Impl::frame);}
void EffectStrip::Show(bool visible){auto& s=*impl_;if(visible){if((s.state.words[1]&255)&&!(s.state.words[1]&0x00ff0000))s.state.words[1]|=0x01010000;}else (void)pal4::StripWorldFacet::Remove(s.state,s);}
void EffectStrip::Reset(){(void)pal4::StripControl::Reset(impl_->state,*impl_);}
std::array<float,3> EffectStrip::Scale()const{std::array<unsigned,3> v{};(void)pal4::StripProperties::GetScale(impl_->state,v);return std::bit_cast<std::array<float,3>>(v);}
std::uint32_t EffectStrip::TaskFacet(std::uint32_t owner,std::string_view task)const{std::uint32_t facet{};(void)pal4::StripTaskSlotResolver::Resolve(owner,task,facet);return facet;}
void EffectStrip::BindMessageParent(std::uint32_t owner){Require(owner && (!impl_->state.words[4] || impl_->state.words[4]==owner),"strip message parent mismatch");impl_->state.words[4]=owner;}
std::uint32_t EffectStrip::QueueMessage(std::uint32_t id,std::uint32_t opaque,pal4::IStripQueueRuntime& runtime){Require(impl_->state.words[4]!=0u,"strip message parent is not bound");return pal4::StripQueue::Add(impl_->state,id,opaque,runtime);}
std::array<float,3> EffectStrip::Rotation()const{std::array<unsigned,3> v{};(void)pal4::StripProperties::GetRotation(impl_->state,v);return std::bit_cast<std::array<float,3>>(v);}
std::array<float,3> EffectStrip::Position()const{std::array<unsigned,3> v{};(void)pal4::StripProperties::GetPosition(impl_->state,v);return std::bit_cast<std::array<float,3>>(v);}
void EffectStrip::SetScale(std::array<float,3> v,bool mode){Finite(v);(void)pal4::StripProperties::SetScale(impl_->state,v,mode,*impl_);}
void EffectStrip::SetRotation(std::array<float,3> v,bool mode){Finite(v);(void)pal4::StripProperties::SetRotation(impl_->state,v,mode,*impl_);}
void EffectStrip::SetPosition(std::array<float,3> v,bool mode){Finite(v);(void)pal4::StripProperties::SetPosition(impl_->state,v,mode,*impl_);}
void EffectStrip::ApplyRevolution(const std::array<float,3>& origin,const std::array<float,6>& motion){
    struct Runtime final:pal4::IStripRevoluteRuntime {
        Impl& owner;explicit Runtime(Impl& p):owner(p){}
        std::uint32_t GetFrame(pal4::StripObjectState& state)override{Require(&state==&owner.state && owner.geometry_live,"strip revolution frame missing");return Impl::frame;}
        void TranslateMatrix(std::uint32_t matrix,const std::array<float,3>& p,std::uint32_t mode)override{Require(matrix==Impl::frame+16,"foreign strip revolution matrix");owner.Translate(Impl::frame,p,mode);}
        void RotateMatrix(std::uint32_t matrix,const std::array<float,3>& axis,float angle,std::uint32_t mode)override{Require(matrix==Impl::frame+16,"foreign strip revolution matrix");owner.Rotate(Impl::frame,axis,angle,mode);}
        void UpdateFrameObjects(std::uint32_t frame)override{(void)owner.UpdateObjects(frame);}
        float ReadFloat(std::uint32_t address)override{Require(address>=Impl::frame+64 && address<=Impl::frame+72 && (address-(Impl::frame+64))%4==0,"foreign strip revolution position");return owner.local[12+(address-(Impl::frame+64))/4];}
        std::uint32_t RefreshPosition(pal4::StripObjectState& state,const std::array<float,3>& delta,std::uint32_t mode)override{Require(&state==&owner.state && mode==1,"foreign strip revolution refresh");return pal4::StripProperties::SetPosition(state,delta,true,owner);}
    } runtime(*impl_);
    (void)pal4::StripRevoluteFrame::Apply(impl_->state,origin,{motion[0],motion[1],motion[2]},{motion[3],motion[4],motion[5]},0,runtime);
}
void EffectStrip::SetColor(std::array<std::uint8_t,4> c){(void)pal4::StripColor::Set(impl_->state,c,*impl_);}
std::array<std::uint8_t,4> EffectStrip::Color()const{std::array<std::uint8_t,4> c{};(void)pal4::StripColor::Get(impl_->state,c);return c;}
void EffectStrip::SetColorMode(std::uint8_t){} // Original Strip color facet+4 is5A6010.
void EffectStrip::SetTimedMode(bool enabled){pal4::StripObject::SetEnabled(impl_->state,enabled,*impl_);}
void EffectStrip::Advance(double elapsed){Require(std::isfinite(elapsed)&&elapsed>=0,"invalid strip elapsed");pal4::StripUpdater::Advance(impl_->state,elapsed,*impl_);}
EffectRenderState EffectStrip::RenderState()const{EffectRenderState result;result.destination=(impl_->state.words[2]&0x00ff0000)?EffectBlendFactor::one:EffectBlendFactor::inverse_source_alpha;result.cull=impl_->Straight()?static_cast<EffectCullMode>(impl_->plane.geometry_state):EffectCullMode::none;return result;}
std::vector<DrawAppearance> EffectStrip::Appearance()const{const auto c=Color();std::array<float,4> rgba{};for(unsigned i=0;i<4;++i)rgba[i]=float(c[i])/255.f;return std::vector<DrawAppearance>(impl_->mesh.draws.size(),{Visible(),rgba});}
void EffectStrip::WriteReport(std::ostream& out)const{const auto& s=*impl_;out<<std::setprecision(9)<<"{\"class\":\"StripObject\",\"straight\":"<<(s.Straight()?"true":"false")<<",\"visible\":"<<(Visible()?"true":"false")<<",\"texture\":"<<std::quoted(s.texture->member)<<",\"texture_bytes\":"<<s.texture->source_bytes<<",\"triangles\":"<<s.mesh.vertices.size()/3<<",\"state\":[";for(unsigned i=0;i<s.state.words.size();++i){if(i)out<<',';out<<s.state.words[i];}out<<"],\"matrix\":[";for(unsigned i=0;i<16;++i){if(i)out<<',';out<<s.matrix[i];}out<<"]}";}
}
