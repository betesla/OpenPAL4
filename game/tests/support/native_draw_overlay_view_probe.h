#pragma once
#include "ui/game/native_ui_text_image_overlay.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_ui_presentation.h"
#include "ui/game/native_ui_world_camera.h"
#include "ui/game/draw_overlay_view.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <rwcore.h>
#include <d3d9.h>
#include <wrl/client.h>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
namespace pal4::test {
// Independent original GPU oracle. The shared overlay algorithm creates both
// batches; this fixture does not create battle outcomes or animation events.
inline void VerifyNativeDrawOverlayView(NativeCeguiUiSession& ui,const std::filesystem::path& root,const std::filesystem::path& output){
    using Microsoft::WRL::ComPtr;
    const auto check=[](bool ok,const char* m){if(!ok)throw std::runtime_error(m);};
    const auto bits=[](float f){return std::bit_cast<unsigned>(f);};
    check(ui.UiPresentation()!=nullptr,"draw overlay requires modern presentation");
    const auto view=ui.UiPresentation()->DrawOverlay();check(bool(view),"ordinary draw overlay view exists");
    check(ui.LoadImageset(root,"gamedata\\ui\\imagesets\\zi_0.imageset"),"source overlay imageset");
    NativeUiTextImageOverlay legacy(GetModuleHandleW(L"CEGUIBase.dll"),800,600),modern(nullptr,800,600,view);
    legacy.LoadCombatFonts();modern.LoadCombatFonts();check(!legacy.UsesView()&&modern.UsesView(),"explicit overlay backend injection");
    unsigned metrics{};
    for(const auto* font:{"RoleHpDec","MonsterHpDec","HpInc","MpInc"}){
        std::u32string name;for(const auto c:std::string_view(font))name.push_back(c);
        const auto a=legacy.CreateCeguiString(name),b=modern.CreateCeguiString(name);const auto old=legacy.GetFont(a),now=modern.GetFont(b);
        legacy.DestroyCeguiString(a);modern.DestroyCeguiString(b);
        check(std::fabs(legacy.FontLineSpacing(old)-modern.FontLineSpacing(now))<.001f,"source bitmap font line spacing differs");
        for(const auto* text:{"0","123","-123","+123","9999"})for(const auto scale:{.5f,1.f,2.f}){
            check(std::fabs(legacy.MeasureText(old,text,scale)-modern.MeasureText(now,text,scale))<.001f,"source numeric font extent differs");++metrics;
        }
    }
    for(const auto* font:{"system","systemBold"}){
        const std::u32string name(font,font+std::strlen(font));const auto a=legacy.CreateCeguiString(name),b=modern.CreateCeguiString(name);const auto old=legacy.GetFont(a),now=modern.GetFont(b);
        legacy.DestroyCeguiString(a);modern.DestroyCeguiString(b);
        std::cerr<<"Overlay source font line spacing "<<font<<" original="<<legacy.FontLineSpacing(old)<<" modern="<<modern.FontLineSpacing(now)<<'\n';
        check(std::fabs(legacy.FontLineSpacing(old)-modern.FontLineSpacing(now))<.001f,"source dynamic font line spacing differs");
    }
    NativeUiWorldCamera owner;check(owner.Open(nullptr,800,600),"overlay GPU camera");auto* camera=owner.Camera();
    auto* device=static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());std::filesystem::create_directories(output);
    const bool mode=ui.OverlayQueueEnabled();ui.SetOverlayQueueEnabled(true);
    struct Restore{NativeCeguiUiSession& ui;bool mode;~Restore(){ui.ClearQueuedOverlays();ui.SetOverlayQueueEnabled(mode);}} restore{ui,mode};
    const auto capture=[&](NativeUiTextImageOverlay& runtime,unsigned index,const char* backend){
        const auto kind=index%6u;const float scale=index<6u?1.f:index<12u?.5f:index<18u?2.f:1.f;
        std::array<unsigned,14> object{};const auto a=reinterpret_cast<unsigned>(object.data());
        (void)UiTextImageOverlay::Construct(a,0,runtime);
        struct Retire{NativeUiTextImageOverlay& runtime;unsigned a;~Retire(){(void)UiTextImageOverlay::Destroy(a,runtime);}} retire{runtime,a};
        (void)UiTextImageOverlay::SetPosition(a,bits(400),bits(300),runtime);
        const char* fonts[]{"RoleHpDec","MonsterHpDec","HpInc","MpInc"};
        if(kind<4)(void)UiTextImageOverlay::SetTextAndFont(a,kind<2?"-123":"+123",fonts[kind],bits(scale),runtime);
        else UiTextImageOverlay::SetImage(a,"zi0",kind==4?"zhangdoushengli":"sandeng2",bits((kind==4?1.f:.5f)*scale),runtime);
        if(index>=18u)runtime.WriteWord(a+44u,bits(.5f));
        ui.ClearQueuedOverlays();RwRGBA black{0,0,0,255};check(RwCameraClear(camera,&black,rwCAMERACLEARIMAGE|rwCAMERACLEARZ)&&RwCameraBeginUpdate(camera),"begin overlay oracle camera");
        struct End{RwCamera* camera;~End(){if(camera)RwCameraEndUpdate(camera);}} end{camera};
        RwUInt32 cull{};check(RwRenderStateGet(rwRENDERSTATECULLMODE,&cull)!=0,"save enclosing cull mode");
        struct Cull{RwUInt32 cull;~Cull(){RwRenderStateSet(rwRENDERSTATECULLMODE,reinterpret_cast<void*>(cull));}} restore_cull{cull};
        check(RwRenderStateSet(rwRENDERSTATECULLMODE,reinterpret_cast<void*>(rwCULLMODECULLNONE))!=0,"original screen-space culling");
        const auto quads=ui.QuadCalls();UiTextImageOverlay::Render(a,runtime);
        if(runtime.UsesView())check(ui.QuadCalls()==quads&&view->Pending()>0,"modern overlay never submits old DLL quads");
        else check(ui.QuadCalls()>quads,"original oracle actually submits DLL quads");
        if(index>=4){
            if(const auto image=runtime.ReadWord(a+24u)){std::cerr<<"Overlay oracle index="<<index<<" backend="<<backend<<" width="<<runtime.ImageSize(image)[0]<<" height="<<runtime.ImageSize(image)[1]<<'\n';}
            if(!runtime.UsesView()){
                const auto get=detail::Export<void* (__thiscall*)(const void*)>(GetModuleHandleW(L"CEGUIBase.dll"),"?getRenderer@System@CEGUI@@QBEPAVRenderer@2@XZ");
                const auto* renderer=static_cast<const CeguiRendererState*>(get(reinterpret_cast<const void*>(ui.SystemAddress())));
                const auto record=renderer->ReadDword(188u);std::cerr<<"Overlay oracle queued";for(unsigned offset=4;offset<40;offset+=4)std::cerr<<' '<<std::bit_cast<float>(*reinterpret_cast<const unsigned*>(record+offset));std::cerr<<'\n';
            }else{const auto draw=view->Snapshot().pending.front();std::cerr<<"Overlay modern rectangle";for(const auto v:draw.rectangle)std::cerr<<' '<<v;std::cerr<<'\n';}
        }
        check(ui.RenderQueuedOverlays(),"flush overlay at original batch boundary");
        ComPtr<IDirect3DSurface9> target,copy;check(SUCCEEDED(device->GetRenderTarget(0,&target)),"overlay target read");D3DSURFACE_DESC desc{};check(SUCCEEDED(target->GetDesc(&desc))&&desc.Width==800&&desc.Height==600,"overlay target dimensions");
        check(RwCameraEndUpdate(camera)!=nullptr,"end overlay oracle camera");end.camera=nullptr;
        check(SUCCEEDED(device->CreateOffscreenPlainSurface(800,600,desc.Format,D3DPOOL_SYSTEMMEM,&copy,nullptr))&&SUCCEEDED(device->GetRenderTargetData(target.Get(),copy.Get())),"overlay GPU readback");
        D3DLOCKED_RECT lock{};check(SUCCEEDED(copy->LockRect(&lock,nullptr,D3DLOCK_READONLY)),"overlay pixel lock");
        std::vector<unsigned> pixels(800*600);for(unsigned y=0;y<600;++y)std::memcpy(pixels.data()+y*800,static_cast<const char*>(lock.pBits)+y*lock.Pitch,800*4);copy->UnlockRect();
        std::ofstream file(output/(std::string("overlay-")+std::to_string(index)+"-"+backend+".bgra"),std::ios::binary);file.write(reinterpret_cast<const char*>(pixels.data()),pixels.size()*4);file.close();check(bool(file),"overlay framebuffer file");
        unsigned lit{};for(const auto p:pixels)lit+=(p&0xffffffu)!=0;check(lit>20,"overlay actually changes GPU pixels");ui.ClearQueuedOverlays();check(!view->Pending()&&!ui.QueuedOverlayCount(),"batch clearing releases every pending command");
    };
    for(unsigned i=0;i<24;++i){capture(legacy,i,"original");capture(modern,i,"rmlui");}
    check(!legacy.OwnedTexts()&&!modern.OwnedTexts()&&!legacy.TemporaryStrings()&&!modern.TemporaryStrings(),"source overlay text and temporary owners retire");
    const auto state=view->Snapshot();check(state.renders>=24&&state.rendered_fonts.size()==4&&state.rendered_images.size()>=2,"six batches used source images and all numeric fonts");
    std::cout<<"Native draw overlay view: font_metrics="<<metrics<<" GPU_pairs=24 zero_DLL_submission=1 no_DLL_resource_module=1 source_font_line_spacings=6 batch_clear=1 owner_cleanup=1 actual_battle=0\n";
}
}
