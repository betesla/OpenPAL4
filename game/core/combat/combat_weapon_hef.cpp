#include "core/combat/combat_weapon_hef.h"
#include "core/effects/dynamic_strip_object_update.h"
#include "core/effects/dynamic_strip_object_render.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <map>
#include <stdexcept>
#include <string>
namespace pal4::portable {
namespace {
void Check(bool v,const char* s){if(!v)throw std::logic_error(s);}
float Float(const BinaryXmlNode& n,const char* k,float d){const auto* a=n.FindAttribute(k);return a?a->ToFloat(d):d;}
int Int(const BinaryXmlNode& n,const char* k,int d){const auto* a=n.FindAttribute(k);return a?static_cast<int>(a->ToInt(static_cast<unsigned>(d))):d;}
void Byte(std::array<std::uint32_t,34>& w,unsigned o,unsigned v){auto& x=w[o/4];const unsigned s=(o%4)*8;x=(x&~(255u<<s))|((v&255u)<<s);}
void FloatWord(std::array<std::uint32_t,34>& w,unsigned o,float v){w[o/4]=std::bit_cast<std::uint32_t>(v);}
const BinaryXmlNode* FindHookConfig(const BinaryXmlNode& n){if(n.FindAttribute("Hook_Tag"))return &n;for(const auto& c:n.children)if(auto* p=FindHookConfig(c))return p;return nullptr;}
BinaryXmlNode ParseHookConfig(std::span<const std::uint8_t> bytes){BinaryXmlConfig xml;Check(xml.Parse(bytes),"invalid HEF binary XML");auto* node=FindHookConfig(xml.Root());Check(node,"HEF hook configuration missing");return *node;}
}
struct CombatWeaponHef::Impl final:IDynamicStripVisualUpdateRuntime,IDynamicStripVisualRenderRuntime {
    struct Block {std::array<std::uint32_t,34> words{};std::vector<std::uint32_t> nodes;Pair hooks{};};
    std::array<Block,2> blocks{};std::map<std::uint32_t,DynamicStripSegment> nodes;
    std::shared_ptr<const EffectTexture> texture;std::uint32_t next=10;bool secondary=false,active=true,blend=false;
    mutable Scene mesh;std::vector<DynamicStripIm3DVertex> vertices;
    explicit Impl(const BinaryXmlNode& n,EffectTextures& textures,bool has_secondary):secondary(has_secondary){
        Check(Int(n,"Hook_Tag",0)==1,"HEF requires Hook_Tag 1");
        const auto* attr=n.FindAttribute("Attr_StripSystem_Texture");
        const auto* name=attr?std::get_if<std::string>(&attr->value):nullptr;
        Check(name && !name->empty(),"HEF texture missing");
        texture=textures.Load("gamedata\\effect\\tex\\"+*name);
        Check(texture && texture->image.width && texture->image.height,"HEF texture unavailable");
        const float life=Float(n,"Attr_StripSystem_Life",0);Check(std::isfinite(life)&&life>0,"HEF lifetime invalid");
        blend=Int(n,"Attr_StripSystem_AlphaBlend",0)>0;
        const char* keys[]={"Attr_StripSystem_Color_Red","Attr_StripSystem_Color_Green","Attr_StripSystem_Color_Blue","Attr_StripSystem_Color_Alpha"};
        for(unsigned i=0;i<(secondary?2u:1u);++i){auto& w=blocks[i].words;Byte(w,0,1);Byte(w,1,blend);Byte(w,2,1);Byte(w,3,1);for(unsigned c=0;c<4;c++)Byte(w,52+c,static_cast<unsigned>(Int(n,keys[c],255)));FloatWord(w,60,life);FloatWord(w,68,0.5f/texture->image.width);FloatWord(w,72,0.5f/texture->image.height);w[16]=1;w[25]=1+i*2;w[26]=2+i*2;w[28]=1+i;}
    }
    Block& B(std::uint32_t sentinel){Check(sentinel==1 || (secondary&&sentinel==2),"invalid HEF block");return blocks[sentinel-1];}
    std::array<float,3> FramePosition(std::uint32_t frame) override {Check(frame>=1 && frame<=4,"invalid HEF hook");return blocks[(frame-1)/2].hooks[(frame-1)%2];}
    std::uint32_t FirstNode(std::uint32_t s)override{auto& v=B(s).nodes;return v.empty()?s:v.front();}
    std::uint32_t NextNode(std::uint32_t id)override{for(unsigned i=0;i<(secondary?2u:1u);i++){auto& v=blocks[i].nodes;auto p=std::find(v.begin(),v.end(),id);if(p!=v.end())return ++p==v.end()?i+1:*p;}throw std::logic_error("invalid HEF node");}
    float RemainingLife(std::uint32_t id)override{return nodes.at(id).remaining;}
    void SetRemainingLife(std::uint32_t id,float v)override{nodes.at(id).remaining=v;}
    void RemoveNode(std::uint32_t id)override{for(auto& b:blocks){auto p=std::find(b.nodes.begin(),b.nodes.end(),id);if(p!=b.nodes.end()){b.nodes.erase(p);nodes.erase(id);return;}}throw std::logic_error("invalid HEF node");}
    void InsertFront(std::uint32_t s,const DynamicStripSegment& value)override{Check(next!=0,"HEF node overflow");const auto id=next++;nodes.emplace(id,value);B(s).nodes.insert(B(s).nodes.begin(),id);}
    std::vector<DynamicStripSegment> Segments(std::uint32_t s)override{std::vector<DynamicStripSegment> r;for(auto n:B(s).nodes)r.push_back(nodes.at(n));return r;}
    std::uint32_t TextureRaster(std::uint32_t t)override{Check(t==1,"invalid HEF texture");return t;}
    std::uint32_t GetRenderState(std::uint32_t)override{return 0;}
    void SetRenderState(std::uint32_t,std::uint32_t)override{}
    std::uint32_t GetDeviceState(std::uint32_t)override{return 0;}
    void SetDeviceState(std::uint32_t,std::uint32_t)override{}
    void Transform(const std::vector<DynamicStripIm3DVertex>& v,std::uint32_t f)override{Check(f==29,"HEF vertex flags");vertices=v;}
    void RenderIndexed(std::uint32_t primitive,const std::vector<std::uint16_t>& indices)override{Check(primitive==3,"HEF primitive");const auto start=static_cast<std::uint32_t>(mesh.vertices.size());for(auto i:indices){const auto& v=vertices.at(i);mesh.vertices.push_back({{v.x,v.y,v.z},{v.u,v.v},{0,0},{float((v.color>>16)&255)/255.f,float((v.color>>8)&255)/255.f,float(v.color&255)/255.f,float(v.color>>24)/255.f}});}if(!indices.empty())mesh.draws.push_back({start,static_cast<std::uint32_t>(indices.size()),0,-1,{1,1,1,1}});}
    void End()override{}
};
CombatWeaponHef::CombatWeaponHef(const BinaryXmlNode& n,EffectTextures& t,bool s):impl_(std::make_unique<Impl>(n,t,s)){}
CombatWeaponHef::CombatWeaponHef(std::span<const std::uint8_t> bytes,EffectTextures& t,bool s):CombatWeaponHef(ParseHookConfig(bytes),t,s){}
CombatWeaponHef::~CombatWeaponHef()=default;
void CombatWeaponHef::Advance(double seconds,const Pair& primary,const std::optional<Pair>& secondary){auto& p=*impl_;Check(p.active,"HEF is closed");Check(std::isfinite(seconds)&&seconds>=0,"invalid HEF frame time");Check(bool(secondary)==p.secondary,"HEF hook pair mismatch");p.blocks[0].hooks=primary;if(secondary)p.blocks[1].hooks=*secondary;for(unsigned i=0;i<(p.secondary?2u:1u);i++)for(const auto& h:p.blocks[i].hooks)for(float v:h)Check(std::isfinite(v),"nonfinite HEF hook");for(unsigned i=0;i<(p.secondary?2u:1u);i++)(void)DynamicStripObjectUpdater::UpdateVisual({std::span{p.blocks[i].words}},seconds,0,p);}
Scene CombatWeaponHef::Mesh()const{auto& p=*impl_;p.mesh={};if(!p.active)return p.mesh;p.mesh.textures.push_back(p.texture->image);for(unsigned i=0;i<(p.secondary?2u:1u);i++)DynamicStripObjectRenderer::RenderVisual({std::span<const std::uint32_t,34>{p.blocks[i].words}},p);return p.mesh;}
EffectRenderState CombatWeaponHef::RenderState()const{EffectRenderState r;r.destination=impl_->blend?EffectBlendFactor::one:EffectBlendFactor::inverse_source_alpha;r.cull=EffectCullMode::none;return r;}
void CombatWeaponHef::Close()noexcept{if(impl_){impl_->active=false;impl_->nodes.clear();for(auto& b:impl_->blocks)b.nodes.clear();impl_->texture.reset();}}
bool CombatWeaponHef::Active()const noexcept{return impl_&&impl_->active;}
}
