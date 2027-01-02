#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/host/host_runtime.h"
#include "ui/rmlui/host/texture_source.h"
#include "ui/rmlui/host/atlas_texture_cache.h"
#include <RmlUi/Core.h>
#include <d3d9.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <unordered_set>
#include <vector>
#include <iostream>
namespace pal4::rmlui {
namespace {
using Microsoft::WRL::ComPtr;
void Check(HRESULT hr,const char* what){if(FAILED(hr))throw std::runtime_error(std::string(what)+" HRESULT="+std::to_string(static_cast<unsigned long>(hr)));}
class DeviceState final {
    ComPtr<IDirect3DStateBlock9> state_;
public:
    explicit DeviceState(IDirect3DDevice9& d){Check(d.CreateStateBlock(D3DSBT_ALL,state_.GetAddressOf()),"RmlUi D3D9 state block");Check(state_->Capture(),"RmlUi D3D9 capture");}
    ~DeviceState(){if(state_)state_->Apply();}
};
class Renderer final:public Rml::RenderInterface {
    ComPtr<IDirect3DDevice9> device_;portable::UiReader reader_;
    struct Geometry{std::vector<Rml::Vertex> vertices;std::vector<int> indices;};
    struct Vertex{float x,y,z,rhw;D3DCOLOR color;float u,v;};
    static constexpr DWORD fvf=D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1;
    std::unordered_set<Geometry*> geometry_;
    struct Page {ComPtr<IDirect3DTexture9> image; int width{},height{};};
    using TextureCache=AtlasTextureCache<Page>;
    TextureCache textures_;
    D3DVIEWPORT9 viewport_{};D3DCAPS9 caps_{};Rml::Matrix4f transform_=Rml::Matrix4f::Identity();
    bool transformed_{},scissor_{},empty_clip_{},nearest_{};
    void State(D3DRENDERSTATETYPE state,DWORD value){Check(device_->SetRenderState(state,value),"RmlUi D3D9 render state");}
    void Stage(DWORD stage,D3DTEXTURESTAGESTATETYPE state,DWORD value){Check(device_->SetTextureStageState(stage,state,value),"RmlUi D3D9 texture stage");}
    void Sampler(D3DSAMPLERSTATETYPE state,DWORD value){Check(device_->SetSamplerState(0,state,value),"RmlUi D3D9 sampler");}
public:
    Renderer(IDirect3DDevice9* device,portable::UiReader reader):device_(device),reader_(std::move(reader)){
        if(!device)throw std::invalid_argument("missing game D3D9 device");Check(device_->GetDeviceCaps(&caps_),"RmlUi D3D9 caps");
    }
    ~Renderer() override{std::clog << "RmlUi D3D9 retirement: geometries=" << geometry_.size() << " textures=" << textures_.Size() << '\n';for(auto* p:geometry_)delete p;}
    IDirect3DDevice9& Device(){return *device_.Get();}
    Rml::Vector2i Begin(bool nearest){
        nearest_=nearest;
        Check(device_->GetViewport(&viewport_),"RmlUi D3D9 viewport");
        if(!viewport_.Width||!viewport_.Height)throw std::runtime_error("empty game D3D9 viewport");
        transformed_=scissor_=empty_clip_=false;State(D3DRS_SCISSORTESTENABLE,FALSE);
        return {int(viewport_.Width),int(viewport_.Height)};
    }
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices,Rml::Span<const int> indices) override{
        if(vertices.empty()||indices.empty()||indices.size()%3||vertices.size()>std::size_t(caps_.MaxVertexIndex)+1)throw std::invalid_argument("invalid D3D9 UI geometry");
        for(int i:indices)if(i<0||std::size_t(i)>=vertices.size())throw std::invalid_argument("invalid D3D9 UI index");
        auto p=std::make_unique<Geometry>();p->vertices.assign(vertices.begin(),vertices.end());p->indices.assign(indices.begin(),indices.end());geometry_.insert(p.get());return reinterpret_cast<Rml::CompiledGeometryHandle>(p.release());
    }
    void ReleaseGeometry(Rml::CompiledGeometryHandle handle) override{auto* p=reinterpret_cast<Geometry*>(handle);if(geometry_.erase(p))delete p;}
    void RenderGeometry(Rml::CompiledGeometryHandle handle,Rml::Vector2f translation,Rml::TextureHandle texture) override{
        if(scissor_&&empty_clip_)return;
        auto* g=reinterpret_cast<Geometry*>(handle);if(!geometry_.contains(g))throw std::invalid_argument("foreign D3D9 UI geometry");
        IDirect3DTexture9* image{};TextureCache::Texture* region{};
        if(texture){region=textures_.Find(texture);if(!region)throw std::invalid_argument("foreign D3D9 UI texture");image=region->page->image.Get();}
        std::vector<Vertex> vertices;vertices.reserve(g->vertices.size());
        for(const auto& v:g->vertices){
            auto p=Rml::Vector4f(v.position.x+translation.x,v.position.y+translation.y,0,1);if(transformed_)p=transform_*p;
            if(!std::isfinite(p.w)||p.w<=0)throw std::runtime_error("unsupported D3D9 UI perspective clip");
            const float rhw=1/p.w;
            const auto uv=region?region->Map(v.tex_coord):v.tex_coord;
            vertices.push_back({float(viewport_.X)+p.x*rhw-.5f,float(viewport_.Y)+p.y*rhw-.5f,0,rhw,
                D3DCOLOR_ARGB(v.colour.alpha,v.colour.red,v.colour.green,v.colour.blue),uv.x,uv.y});
        }
        Check(device_->SetVertexShader(nullptr),"RmlUi D3D9 vertex shader");Check(device_->SetPixelShader(nullptr),"RmlUi D3D9 pixel shader");Check(device_->SetFVF(fvf),"RmlUi D3D9 vertex format");
        State(D3DRS_ZENABLE,FALSE);State(D3DRS_ZWRITEENABLE,FALSE);State(D3DRS_ALPHATESTENABLE,FALSE);State(D3DRS_STENCILENABLE,FALSE);
        State(D3DRS_CULLMODE,D3DCULL_NONE);State(D3DRS_LIGHTING,FALSE);State(D3DRS_FOGENABLE,FALSE);State(D3DRS_FILLMODE,D3DFILL_SOLID);State(D3DRS_SHADEMODE,D3DSHADE_GOURAUD);
        State(D3DRS_ALPHABLENDENABLE,TRUE);State(D3DRS_SRCBLEND,D3DBLEND_ONE);State(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);State(D3DRS_BLENDOP,D3DBLENDOP_ADD);State(D3DRS_SEPARATEALPHABLENDENABLE,FALSE);
        State(D3DRS_COLORWRITEENABLE,15);State(D3DRS_SRGBWRITEENABLE,FALSE);State(D3DRS_CLIPPLANEENABLE,0);State(D3DRS_MULTISAMPLEANTIALIAS,FALSE);State(D3DRS_MULTISAMPLEMASK,0xffffffffu);
        Check(device_->SetTexture(0,image),"RmlUi D3D9 texture");Sampler(D3DSAMP_MINFILTER,nearest_?D3DTEXF_POINT:D3DTEXF_LINEAR);Sampler(D3DSAMP_MAGFILTER,nearest_?D3DTEXF_POINT:D3DTEXF_LINEAR);Sampler(D3DSAMP_MIPFILTER,D3DTEXF_NONE);Sampler(D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);Sampler(D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);Sampler(D3DSAMP_SRGBTEXTURE,0);
        Stage(0,D3DTSS_COLOROP,image?D3DTOP_MODULATE:D3DTOP_SELECTARG1);Stage(0,D3DTSS_COLORARG1,image?D3DTA_TEXTURE:D3DTA_DIFFUSE);Stage(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
        Stage(0,D3DTSS_ALPHAOP,image?D3DTOP_MODULATE:D3DTOP_SELECTARG1);Stage(0,D3DTSS_ALPHAARG1,image?D3DTA_TEXTURE:D3DTA_DIFFUSE);Stage(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE);
        Stage(0,D3DTSS_TEXCOORDINDEX,0);Stage(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE);Stage(1,D3DTSS_COLOROP,D3DTOP_DISABLE);Stage(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE);
        Check(device_->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST,0,UINT(vertices.size()),UINT(g->indices.size()/3),g->indices.data(),D3DFMT_INDEX32,vertices.data(),sizeof(Vertex)),"RmlUi D3D9 draw");
    }
    Rml::TextureHandle LoadTexture(Rml::Vector2i& size,const Rml::String& source) override{
        if(const auto region=FindAtlasRegion(source)){
            size={region->logical_width,region->logical_height};
            return textures_.AddRegion(*region,[this](const std::string& path){
                const auto image=ReadUiTexture({},path);
                if(!image)throw std::runtime_error("missing UI atlas page");
                return CreatePage(image->rgba,{int(image->width),int(image->height)});
            });
        }
        const auto image=ReadUiTexture(reader_,source);if(!image)return 0;size={int(image->width),int(image->height)};return GenerateTexture(image->rgba,size);
    }
    std::shared_ptr<Page> CreatePage(Rml::Span<const Rml::byte> bytes,Rml::Vector2i size){
        if(size.x<=0||size.y<=0||UINT(size.x)>caps_.MaxTextureWidth||UINT(size.y)>caps_.MaxTextureHeight||bytes.size()!=std::size_t(size.x)*size.y*4)throw std::invalid_argument("invalid D3D9 UI texture dimensions");
        ComPtr<IDirect3DTexture9> image;Check(device_->CreateTexture(UINT(size.x),UINT(size.y),1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,image.GetAddressOf(),nullptr),"RmlUi D3D9 texture create");
        D3DLOCKED_RECT locked{};Check(image->LockRect(0,&locked,nullptr,0),"RmlUi D3D9 texture lock");
        for(int y=0;y<size.y;++y){auto* out=static_cast<unsigned char*>(locked.pBits)+std::ptrdiff_t(y)*locked.Pitch;const auto* in=bytes.data()+std::size_t(y)*size.x*4;
            for(int x=0;x<size.x;++x){out[4*x]=in[4*x+2];out[4*x+1]=in[4*x+1];out[4*x+2]=in[4*x];out[4*x+3]=in[4*x+3];}}
        Check(image->UnlockRect(0),"RmlUi D3D9 texture unlock");auto page=std::make_shared<Page>();page->image=std::move(image);page->width=size.x;page->height=size.y;
        return page;
    }
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> bytes,Rml::Vector2i size) override{
        return textures_.Add(CreatePage(bytes,size));
    }
    void ReleaseTexture(Rml::TextureHandle texture) override{textures_.Erase(texture);}
    void EnableScissorRegion(bool enabled) override{scissor_=enabled;State(D3DRS_SCISSORTESTENABLE,enabled?TRUE:FALSE);}
    void SetScissorRegion(Rml::Rectanglei region) override{
        const auto l=std::clamp(region.Left(),0,int(viewport_.Width)),r=std::clamp(region.Right(),0,int(viewport_.Width));
        const auto t=std::clamp(region.Top(),0,int(viewport_.Height)),b=std::clamp(region.Bottom(),0,int(viewport_.Height));empty_clip_=r<=l||b<=t;
        if(!empty_clip_){const RECT box{LONG(viewport_.X)+l,LONG(viewport_.Y)+t,LONG(viewport_.X)+r,LONG(viewport_.Y)+b};Check(device_->SetScissorRect(&box),"RmlUi D3D9 scissor");}
    }
    void SetTransform(const Rml::Matrix4f* transform) override{transformed_=transform!=nullptr;if(transform)transform_=*transform;}
};
}
struct D3D9Host::Impl {
    Renderer renderer;HostRuntime runtime;bool lost{};
    Impl(IDirect3DDevice9* d,std::string assets,const std::string& log,portable::UiReader reader):renderer(d,reader),runtime(std::move(assets),log,renderer,std::move(reader)){}
};
D3D9Host::D3D9Host(IDirect3DDevice9* d,std::string assets,const std::string& log,portable::UiReader reader):impl_(std::make_unique<Impl>(d,std::move(assets),log,std::move(reader))){}
D3D9Host::~D3D9Host()=default;
Rml::Context& D3D9Host::Context(){return impl_->runtime.Context();}
const std::string& D3D9Host::AssetRoot() const{return impl_->runtime.AssetRoot();}
void D3D9Host::Draw(const std::function<void()>& draw,bool nearest_sampling){
    if(impl_->lost)throw std::logic_error("D3D9 UI draw while device is lost");
    DeviceState restore(impl_->renderer.Device());Context().SetDimensions(impl_->renderer.Begin(nearest_sampling));draw();
}
void D3D9Host::OnLostDevice(){impl_->lost=true;}
void D3D9Host::OnResetDevice(){Check(impl_->renderer.Device().TestCooperativeLevel(),"RmlUi D3D9 reset not complete");impl_->lost=false;}
}
