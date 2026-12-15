#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ports/windows_rw/ui/native_cegui_widget_images.h"
#include "ui/game/bitmap_font.h"
#include "ui/game/role_state_window_level_text.h"
#include "core/resources/xml_character_codec.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/views/bitmap_text.h"
#include <RmlUi/Core.h>
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
#include <cmath>
namespace {
void Check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
std::string Utf8(std::u32string_view text){std::string result;for(auto code:text){std::array<std::uint8_t,4> bytes{};unsigned count{};Check(pal4::XmlCharacterCodec::EncodeUtf8(code,bytes.data(),count),"bitmap codepoint UTF8");result.append(reinterpret_cast<const char*>(bytes.data()),count);}return result;}

void CompareRendering(pal4::test::NativeFrameSession& frame,pal4::NativeCeguiUiSession& ui,
    pal4::portable::DialogAssets& assets,HMODULE module,const std::filesystem::path& root,
    const std::filesystem::path& asset_root,const std::filesystem::path& output){
    using pal4::detail::Export;
    Check(ui.InitializeWidgetRendering(root),"bitmap StaticText factories");
    const auto manager=Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    pal4::detail::NativeString type(module,"OiramLook/StaticText"),name(module,"BitmapOracle");
    const auto window=Export<void* (__thiscall*)(void*,const void*,const void*)>(module,"?createWindow@WindowManager@CEGUI@@QAEPAVWindow@2@ABVString@2@0@Z")(manager,type.Data(),name.Data());
    Check(window,"bitmap StaticText creation");
    const auto property=[&](const char* key,const std::string& value){pal4::detail::NativeString k(module,key),v(module,value);Export<void (__thiscall*)(void*,const void*,const void*)>(module,"?setProperty@Window@CEGUI@@QAEXABVString@2@0@Z")(window,k.Data(),v.Data());};
    property("UnifiedAreaRect","{{0,100},{0,100},{0,118},{0,171}}");
    property("Font","Level_font");property("FrameEnabled","False");property("BackgroundEnabled","False");
    property("TextColours","tl:FFFFFFFF tr:FFFFFFFF bl:FFFFFFFF br:FFFFFFFF");
    const auto definition=pal4::portable::ReadBitmapFont(assets,"fonts/level_font.font");
    pal4::rmlui::D3D9Host host(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),asset_root.string(),(output/"rmlui.log").string(),[&](auto member){return ui.ReadUiResource(member);});
    auto& context=host.Context();
    unsigned cases{};
    for(unsigned v=0;v<3;++v)for(unsigned h=0;h<3;++h)for(int level:{0,1,10,54,99}){
        const auto text=pal4::RoleStateWindowLevelText::FormatText(level);
        property("Text",text);
        Export<void (__thiscall*)(void*,unsigned)>(module,"?setHorizontalFormatting@StaticText@CEGUI@@QAEXW4HorzFormatting@12@@Z")(window,h);
        Export<void (__thiscall*)(void*,unsigned)>(module,"?setVerticalFormatting@StaticText@CEGUI@@QAEXW4VertFormatting@12@@Z")(window,v);
        Check(ui.BindDialogRootParent(reinterpret_cast<unsigned>(window),true,0),"attach bitmap StaticText");
        Check(frame.Begin()&&ui.Render(),"original bitmap frame");const auto native=frame.ReadPixels();
        Check(ui.BindDialogRootParent(reinterpret_cast<unsigned>(window),false,0),"detach bitmap StaticText");
        const auto markup="<rml><head><style>body{margin:0;} #label{position:absolute;left:100px;top:100px;width:18px;height:71px;overflow:hidden;}</style></head><body><div id='label'>"+pal4::rmlui::BitmapTextMarkup(definition,std::u32string(text.begin(),text.end()),18,71,h,v)+"</div></body></rml>";
        auto* doc=context.LoadDocumentFromMemory(markup);Check(doc,"bitmap RML fixture");doc->Show();context.Update();
        Check(frame.Begin(),"modern bitmap frame");host.Draw([&]{context.Render();});const auto modern=frame.ReadPixels();doc->Close();context.Update();
        const auto stem=std::to_string(v)+"-"+std::to_string(h)+"-"+std::to_string(level);
        const auto write=[&](const char* kind,const auto& bytes){std::ofstream file(output/(stem+kind),std::ios::binary);file.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());Check(bool(file),"bitmap pixel capture");};
        write("-native.rgba",native);write("-rmlui.rgba",modern);
        Check(native.size()==800*600*4&&native.size()==modern.size(),"bitmap framebuffer size");
        unsigned ink{};for(unsigned y=100;y<171;++y)for(unsigned x=100;x<118;++x)if(native[(y*800+x)*4]||native[(y*800+x)*4+1]||native[(y*800+x)*4+2])++ink;Check(ink>0,"empty native bitmap label");
        unsigned mismatch{};for(std::size_t i=0;i<native.size();++i)if(i%4!=3&&std::abs(int(native[i])-int(modern[i]))>2)++mismatch;
        std::cout<<"bitmap pixels "<<stem<<" mismatch="<<mismatch<<std::endl;
        Check(native.size()==800*600*4&&native.size()==modern.size()&&mismatch==0,"bitmap StaticText pixels differ");++cases;
    }
    Export<void (__thiscall*)(void*,void*)>(module,"?destroyWindow@WindowManager@CEGUI@@QAEXPAVWindow@2@@Z")(manager,window);
    std::ofstream report(output/"rendering.json");report<<"{\"status\":\"passed\",\"cases\":"<<cases<<",\"channel_tolerance\":2,\"all_ui_migrated\":false}";
}

void Run(const std::filesystem::path& root,const std::filesystem::path& asset_root,const std::filesystem::path& output){
    Check(!std::filesystem::exists(output),"use a new bitmap oracle directory");std::filesystem::create_directories(output);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden bitmap oracle device");
    struct Filesystem{bool ready=RtFSManagerOpen(8)!=FALSE;~Filesystem(){if(ready)RtFSManagerClose();}} fs;Check(fs.ready,"bitmap filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset"),"bitmap native resources");
    pal4::portable::DialogAssets assets([&](auto name){return ui.ReadUiResource(name);});const auto module=GetModuleHandleA("CEGUIBase.dll");using pal4::detail::Export;
    const auto fonts=Export<void* (__cdecl*)()>(module,"?getSingletonPtr@FontManager@CEGUI@@SAPAV12@XZ")();
    using Metric=float (__thiscall*)(const void*,float);using Extent=float (__thiscall*)(const void*,const void*,float);
    const auto text_extent=Export<Extent>(module,"?getTextExtent@Font@CEGUI@@QBEMABVString@2@M@Z");
    unsigned total{};std::ofstream report(output/"metrics.json");report<<std::unitbuf;report<<"{\"backend\":\"cegui-dll\",\"fonts\":[";bool first_font=true;
    for(const char* file:{"Figures5.font","fontPuzzle.font","HpInc.font","level_font.font","MonsterHpDec.font","MpInc.font","RoleHpDec.font"}){
        auto definition=pal4::portable::ReadBitmapFont(assets,std::string("fonts/")+file);pal4::detail::NativeString name(module,definition.name);
        if(!Export<bool (__thiscall*)(const void*,const void*)>(module,"?isFontPresent@FontManager@CEGUI@@QBE_NABVString@2@@Z")(fonts,name.Data())){
            pal4::detail::NativeString source(module,std::string("gamedata\\ui\\fonts\\")+file),group(module,"");Check(Export<void* (__thiscall*)(void*,const void*,const void*)>(module,"?createFont@FontManager@CEGUI@@QAEPAVFont@2@ABVString@2@0@Z")(fonts,source.Data(),group.Data())!=nullptr,"original bitmap definition load");}
        const auto font=Export<void* (__thiscall*)(const void*,const void*)>(module,"?getFont@FontManager@CEGUI@@QBEPAVFont@2@ABVString@2@@Z")(fonts,name.Data());Check(font,"original bitmap font");
        const auto height=Export<Metric>(module,"?getFontHeight@Font@CEGUI@@QBEMM@Z")(font,1),baseline=Export<Metric>(module,"?getBaseline@Font@CEGUI@@QBEMM@Z")(font,1),spacing=Export<Metric>(module,"?getLineSpacing@Font@CEGUI@@QBEMM@Z")(font,1);
        if(!first_font)report<<',';first_font=false;report<<"{\"file\":\""<<file<<"\",\"height\":"<<height<<",\"baseline\":"<<baseline<<",\"spacing\":"<<spacing<<",\"glyphs\":[";
        Check(std::abs(height-definition.height)<.001f&&std::abs(baseline-definition.baseline)<.001f&&std::abs(spacing-definition.line_spacing)<.001f,"original bitmap vertical metrics differ");bool first=true;
        for(const auto& [code,glyph]:definition.glyphs){const std::u32string one(1,code),two(2,code);pal4::detail::NativeString a(module,Utf8(one),pal4::detail::NativeStringEncoding::Utf8),b(module,Utf8(two),pal4::detail::NativeStringEncoding::Utf8);
            const auto single=text_extent(font,a.Data(),1),pair=text_extent(font,b.Data(),1);Check(std::abs(single-definition.TextExtent(one))<.001f&&std::abs(pair-definition.TextExtent(two))<.001f,"original bitmap glyph advance/extent differs");
            if(!first)report<<',';first=false;report<<"{\"codepoint\":"<<unsigned(code)<<",\"advance\":"<<glyph.advance<<",\"single_extent\":"<<single<<",\"pair_extent\":"<<pair<<'}';++total;}
        report<<"]";
        if(definition.name=="Level_font"){
            report<<",\"formatted\":[";bool first_text=true;
            for(const auto& text:std::vector<std::string>{"","54","1\n","5\n0\n4\n \n ","1\n\n0\n \n ","1\n \n"}){
                pal4::detail::NativeString value(module,text);const std::array<float,4> area{0,71,0,18};
                const auto count=Export<unsigned (__thiscall*)(const void*,const void*,const void*,unsigned,float)>(module,"?getFormattedLineCount@Font@CEGUI@@QBEIABVString@2@ABVRect@2@W4TextFormatting@2@M@Z")(font,value.Data(),area.data(),2,1);
                const auto extent=Export<float (__thiscall*)(const void*,const void*,const void*,unsigned,float)>(module,"?getFormattedTextExtent@Font@CEGUI@@QBEMABVString@2@ABVRect@2@W4TextFormatting@2@M@Z")(font,value.Data(),area.data(),2,1);
                const auto layout=pal4::portable::LayoutBitmapText(definition,std::u32string(text.begin(),text.end()),18,71,2,2);
                Check(layout.lines==count&&std::abs(layout.width-extent)<.001f,"original formatted bitmap layout differs");
                if(!first_text)report<<',';first_text=false;report<<"{\"text_bytes\":"<<text.size()<<",\"lines\":"<<count<<",\"extent\":"<<extent<<'}';}
            report<<']';}
        report<<'}';
    }
    report<<"],\"status\":\"passed\",\"glyph_count\":"<<total<<'}';report.close();Check(bool(report),"bitmap oracle report");
    CompareRendering(frame,ui,assets,module,root,asset_root,output);ui.Stop();
}
}
int CppMain(int argc,char** argv)try{Check(argc==4,"usage: bitmap-font-oracle GAME_ROOT ASSETS OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));desktop.Check("bitmap font oracle");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}

// The original VC6 DLL throws across an incompatible CRT boundary. Keep that
// failure in this test process and prevent the OS/legacy runtime modal handler.
int main(int argc,char** argv){
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    __try{return CppMain(argc,argv);}
    __except(EXCEPTION_EXECUTE_HANDLER){
        std::cerr<<"original DLL SEH failure: "<<std::hex<<GetExceptionCode()<<'\n';
        return 2;
    }
}
