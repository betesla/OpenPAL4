#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/views/menu_views.h"
#include <RmlUi/Core.h>
#include <d3d9.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
using Microsoft::WRL::ComPtr;
void Check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
void Hr(HRESULT r,const char* message){Check(SUCCEEDED(r),message);}
std::vector<unsigned char> Pixels(IDirect3DDevice9& d,IDirect3DSurface9& target){
    D3DSURFACE_DESC desc{};Hr(target.GetDesc(&desc),"target description");ComPtr<IDirect3DSurface9> read;Hr(d.CreateOffscreenPlainSurface(desc.Width,desc.Height,desc.Format,D3DPOOL_SYSTEMMEM,read.GetAddressOf(),nullptr),"readback surface");Hr(d.GetRenderTargetData(&target,read.Get()),"actual target readback");
    D3DLOCKED_RECT lock{};Hr(read->LockRect(&lock,nullptr,D3DLOCK_READONLY),"readback lock");std::vector<unsigned char> bytes(std::size_t(desc.Width)*desc.Height*4);
    for(UINT y=0;y<desc.Height;++y){const auto* p=static_cast<const unsigned char*>(lock.pBits)+std::ptrdiff_t(y)*lock.Pitch;auto* out=bytes.data()+std::size_t(y)*desc.Width*4;for(UINT x=0;x<desc.Width;++x){out[4*x]=p[4*x+2];out[4*x+1]=p[4*x+1];out[4*x+2]=p[4*x];out[4*x+3]=p[4*x+3];}}
    Hr(read->UnlockRect(),"readback unlock");return bytes;
}
void Save(const std::filesystem::path& p,const std::vector<unsigned char>& bytes){std::ofstream f(p,std::ios::binary);f.write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size()));Check(bool(f),"capture write");}
struct Snapshot {
    DWORD fvf{},blend{},source{},destination{},z{},write{},cull{},scissor{},fill{},srgb{},alpha{},stage{},sampler{};UINT offset{},stride{};RECT rect{};D3DVIEWPORT9 viewport{};
    ComPtr<IDirect3DBaseTexture9> texture;ComPtr<IDirect3DVertexBuffer9> vertex;ComPtr<IDirect3DIndexBuffer9> index;ComPtr<IDirect3DVertexShader9> vs;ComPtr<IDirect3DPixelShader9> ps;ComPtr<IDirect3DVertexDeclaration9> declaration;
    explicit Snapshot(IDirect3DDevice9& d){Hr(d.GetFVF(&fvf),"FVF read");
        d.GetRenderState(D3DRS_ALPHABLENDENABLE,&blend);d.GetRenderState(D3DRS_SRCBLEND,&source);d.GetRenderState(D3DRS_DESTBLEND,&destination);d.GetRenderState(D3DRS_ZENABLE,&z);d.GetRenderState(D3DRS_ZWRITEENABLE,&write);d.GetRenderState(D3DRS_CULLMODE,&cull);d.GetRenderState(D3DRS_SCISSORTESTENABLE,&scissor);d.GetRenderState(D3DRS_FILLMODE,&fill);d.GetRenderState(D3DRS_SRGBWRITEENABLE,&srgb);d.GetRenderState(D3DRS_ALPHATESTENABLE,&alpha);
        d.GetTextureStageState(0,D3DTSS_COLOROP,&stage);d.GetSamplerState(0,D3DSAMP_MINFILTER,&sampler);d.GetScissorRect(&rect);d.GetViewport(&viewport);d.GetTexture(0,texture.GetAddressOf());d.GetStreamSource(0,vertex.GetAddressOf(),&offset,&stride);d.GetIndices(index.GetAddressOf());d.GetVertexShader(vs.GetAddressOf());d.GetPixelShader(ps.GetAddressOf());d.GetVertexDeclaration(declaration.GetAddressOf());}
    void Compare(IDirect3DDevice9& d){Snapshot b(d);Check(fvf==b.fvf&&blend==b.blend&&source==b.source&&destination==b.destination&&z==b.z&&write==b.write&&cull==b.cull&&scissor==b.scissor&&fill==b.fill&&srgb==b.srgb&&alpha==b.alpha&&stage==b.stage&&sampler==b.sampler,"D3D9 UI render states leaked");
        Check(texture.Get()==b.texture.Get()&&vertex.Get()==b.vertex.Get()&&index.Get()==b.index.Get()&&vs.Get()==b.vs.Get()&&ps.Get()==b.ps.Get()&&declaration.Get()==b.declaration.Get()&&offset==b.offset&&stride==b.stride,"D3D9 UI bindings leaked");Check(EqualRect(&rect,&b.rect)&&viewport.X==b.viewport.X&&viewport.Y==b.viewport.Y&&viewport.Width==b.viewport.Width&&viewport.Height==b.viewport.Height,"D3D9 UI scissor or viewport leaked");}
};
int main(int argc,char** argv){try{
    Check(argc==3,"usage: d3d9-host-tests CONVERTED_UI OUTPUT");const auto output=std::filesystem::absolute(argv[2]);std::filesystem::create_directories(output);
    WNDCLASSW wc{};wc.lpfnWndProc=DefWindowProcW;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"Pal4RmlUiD3D9Hidden";Check(RegisterClassW(&wc)!=0,"hidden class");
    const auto window=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,wc.lpszClassName,L"PAL4 hidden RmlUi D3D9",WS_OVERLAPPEDWINDOW,0,0,800,600,nullptr,nullptr,wc.hInstance,nullptr);Check(window!=nullptr&&!IsWindowVisible(window),"hidden D3D9 window");
    {
        ComPtr<IDirect3D9> api;api.Attach(Direct3DCreate9(D3D_SDK_VERSION));Check(bool(api),"Direct3D9 API");D3DPRESENT_PARAMETERS pp{};pp.Windowed=TRUE;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;pp.hDeviceWindow=window;pp.BackBufferWidth=800;pp.BackBufferHeight=600;pp.BackBufferFormat=D3DFMT_A8R8G8B8;pp.PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
        ComPtr<IDirect3DDevice9> device;Hr(api->CreateDevice(D3DADAPTER_DEFAULT,D3DDEVTYPE_HAL,window,D3DCREATE_SOFTWARE_VERTEXPROCESSING|D3DCREATE_FPU_PRESERVE,&pp,device.GetAddressOf()),"hidden HAL D3D9 device");
        pal4::rmlui::D3D9Host host(device.Get(),argv[1],(output/"rmlui.log").string());
        ComPtr<IDirect3DSurface9> back,target;Hr(device->GetRenderTarget(0,back.GetAddressOf()),"original target");Hr(device->CreateRenderTarget(900,700,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,target.GetAddressOf(),nullptr),"borrowed non-default target");Hr(device->SetRenderTarget(0,target.Get()),"bind borrowed target");
        const D3DVIEWPORT9 vp{50,40,800,600,0,1};Hr(device->SetViewport(&vp),"offset viewport");
        auto* doc=host.Context().LoadDocumentFromMemory("<rml><head><style>body{margin:0;font-family:pal4-system;font-size:13px;}div{position:absolute;}span{position:absolute;left:10px;top:80px;width:300px;white-space:pre;color:white;}</style></head><body><div style='left:10px;top:10px;width:20px;height:20px;background-color:#00ff0080;'/><div style='left:50px;top:10px;width:10px;height:10px;overflow:hidden;clip:always;'><div style='left:0;top:0;width:40px;height:40px;background-color:blue;'/></div><div style='left:90px;top:20px;width:20px;height:20px;transform:translate(10px,0px);background-color:#00ffff;'/><span>RmlUi font 仙剑</span></body></rml>");Check(doc!=nullptr,"real RmlUi document");doc->Show();
        ComPtr<IDirect3DTexture9> external_texture;ComPtr<IDirect3DVertexBuffer9> external_vertex;ComPtr<IDirect3DIndexBuffer9> external_index;
        Hr(device->CreateTexture(1,1,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,external_texture.GetAddressOf(),nullptr),"caller texture");Hr(device->CreateVertexBuffer(256,0,D3DFVF_XYZ,D3DPOOL_MANAGED,external_vertex.GetAddressOf(),nullptr),"caller vertex buffer");Hr(device->CreateIndexBuffer(64,0,D3DFMT_INDEX16,D3DPOOL_MANAGED,external_index.GetAddressOf(),nullptr),"caller index buffer");
        ComPtr<ID3DBlob> vertex_code,pixel_code,errors;const char vertex_source[]="float4 main(float4 p:POSITION):POSITION{return p;}";const char pixel_source[]="float4 main():COLOR0{return float4(1,0,0,1);}";
        Hr(D3DCompile(vertex_source,sizeof(vertex_source)-1,nullptr,nullptr,nullptr,"main","vs_2_0",0,0,vertex_code.GetAddressOf(),errors.GetAddressOf()),"compile caller vertex shader");errors.Reset();
        Hr(D3DCompile(pixel_source,sizeof(pixel_source)-1,nullptr,nullptr,nullptr,"main","ps_2_0",0,0,pixel_code.GetAddressOf(),errors.GetAddressOf()),"compile caller pixel shader");
        ComPtr<IDirect3DVertexShader9> vs;ComPtr<IDirect3DPixelShader9> ps;
        Hr(device->CreateVertexShader(static_cast<const DWORD*>(vertex_code->GetBufferPointer()),vs.GetAddressOf()),"caller vertex shader");Hr(device->CreatePixelShader(static_cast<const DWORD*>(pixel_code->GetBufferPointer()),ps.GetAddressOf()),"caller pixel shader");
        Hr(device->Clear(0,nullptr,D3DCLEAR_TARGET,D3DCOLOR_ARGB(255,255,0,0),1,0),"clear caller target");
        device->SetFVF(D3DFVF_XYZ);device->SetTexture(0,external_texture.Get());device->SetStreamSource(0,external_vertex.Get(),16,12);device->SetIndices(external_index.Get());device->SetVertexShader(vs.Get());device->SetPixelShader(ps.Get());
        device->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE);device->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_DESTCOLOR);device->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_ONE);device->SetRenderState(D3DRS_ZENABLE,TRUE);device->SetRenderState(D3DRS_ZWRITEENABLE,TRUE);device->SetRenderState(D3DRS_CULLMODE,D3DCULL_CW);device->SetRenderState(D3DRS_FILLMODE,D3DFILL_WIREFRAME);device->SetRenderState(D3DRS_ALPHATESTENABLE,TRUE);device->SetRenderState(D3DRS_SCISSORTESTENABLE,TRUE);const RECT clip{2,3,8,9};device->SetScissorRect(&clip);device->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_ADD);device->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_POINT);
        {
            Snapshot before(*device.Get());Hr(device->BeginScene(),"begin game scene");host.Draw([&]{host.Context().Update();host.Context().Render();});before.Compare(*device.Get());Hr(device->EndScene(),"end game scene");
            ComPtr<IDirect3DSurface9> actual;Hr(device->GetRenderTarget(0,actual.GetAddressOf()),"target after UI");Check(actual.Get()==target.Get(),"UI changed caller render target");
            const auto pixels=Pixels(*device.Get(),*target.Get());Save(output/"render-contract-900x700.rgba",pixels);
            const auto rgb=[&](unsigned x,unsigned y,unsigned r,unsigned g,unsigned b){const auto* p=pixels.data()+(std::size_t(y)*900+x)*4;Check(std::abs(int(p[0])-int(r))<=1&&std::abs(int(p[1])-int(g))<=1&&std::abs(int(p[2])-int(b))<=1,"D3D9 blend/clip/transform readback mismatch");};
            rgb(65,55,127,128,0);rgb(105,55,0,0,255);rgb(115,55,255,0,0);rgb(155,65,0,255,255);
            Hr(device->BeginScene(),"begin exception scene");try{host.Draw([]{throw std::logic_error("caller callback failure");});Check(false,"UI callback exception swallowed");}catch(const std::logic_error&){}before.Compare(*device.Get());Hr(device->EndScene(),"end exception scene");
        }
        doc->Close();host.Context().Update();Hr(device->SetRenderTarget(0,back.Get()),"restore target before reset");target.Reset();back.Reset();const D3DVIEWPORT9 full{0,0,800,600,0,1};device->SetViewport(&full);
        auto menu=pal4::rmlui::CreateMainMenuView(host.Context(),host.AssetRoot());
        auto* font_doc=host.Context().LoadDocumentFromMemory("<rml><head><style>body{pointer-events:none;font-family:pal4-system;font-size:16px;}span{position:absolute;left:12px;top:12px;width:300px;white-space:pre;color:white;pointer-events:none;}</style></head><body><span>Reset 字体纹理</span></body></rml>");Check(font_doc!=nullptr,"reset font document");font_doc->SetProperty("z-index","1000");font_doc->Show();
        auto draw_menu=[&]{Hr(device->Clear(0,nullptr,D3DCLEAR_TARGET,D3DCOLOR_ARGB(255,20,30,40),1,0),"menu clear");Hr(device->BeginScene(),"menu begin");host.Draw([&]{menu->Draw(0);});Hr(device->EndScene(),"menu end");};
        menu->MoveSelection(0);menu->PointerDown();menu->PointerCancel();menu->PointerUp();Check(!menu->TakeAction(),"D3D9 menu cancel produced action");
        draw_menu();ComPtr<IDirect3DSurface9> active;device->GetRenderTarget(0,active.GetAddressOf());const auto pre=Pixels(*device.Get(),*active.Get());font_doc->Hide();draw_menu();Check(pre!=Pixels(*device.Get(),*active.Get()),"reset fixture did not draw font texture");font_doc->Show();draw_menu();Check(pre==Pixels(*device.Get(),*active.Get()),"font fixture did not restore");Save(output/"menu-before-reset.rgba",pre);active.Reset();
        host.OnLostDevice();bool refused=false;try{host.Draw([]{});}catch(const std::logic_error&){refused=true;}Check(refused,"lost device permitted UI draw");Hr(device->Reset(&pp),"actual device reset");host.OnResetDevice();draw_menu();device->GetRenderTarget(0,active.GetAddressOf());const auto post=Pixels(*device.Get(),*active.Get());Save(output/"menu-after-reset.rgba",post);Check(pre==post,"D3D9 menu changed after actual Reset");active.Reset();
        for(unsigned i=0;i<8;++i){menu->MoveSelection(i?1:0);menu->ActivateSelection();Check(menu->TakeAction()==static_cast<MainMenuAction>(i)&&!menu->TakeAction(),"D3D9 menu action timing or once-only consumption");}
        menu->SuspendUi();menu->ResumeUi();draw_menu();font_doc->Close();menu.reset();host.Context().Update();Check(host.Context().GetNumDocuments()==0,"D3D9 view document leaked");
        std::ofstream receipt(output/"receipt.json");receipt<<"{\"status\":\"passed\",\"backend\":\"d3d9\",\"pointer_bits\":"<<sizeof(void*)*8<<",\"hidden_window\":true,\"caller_target_state_blend_clip_transform\":true,\"actual_reset_pixels_equal\":true,\"managed_font_texture_reset\":true,\"original_menu_actions\":8,\"native_game_integration\":false,\"all_ui_migrated\":false}";
    }
    DestroyWindow(window);UnregisterClassW(wc.lpszClassName,wc.hInstance);std::cout<<"PASS D3D9 target/state/alpha/clip/transform/reset/menu\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
