#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ports/windows_rw/ui/native_cegui_default_list_item.h"
#include "ports/windows_rw/ui/native_equipment_list_item.h"
#include "../../ports/windows_rw/ui/cegui_font_native.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
#include "native_equipment_hit_oracle.h"
namespace {
#ifdef PAL4_EQUIPMENT_LIST_ORACLE
constexpr const char* Layout="EquipmentWindow";constexpr const char* List="List";
constexpr const char* RightHeader="dengji";constexpr const char* RightText="54";constexpr bool Equipment=true;
constexpr float Columns[]{.60000002f,.34999999f};constexpr const char* TextPanels[]{"StaticDescription","StaticProperty","StaticAttr1"};
#else
constexpr const char* Layout="PropertyWindow";constexpr const char* List="PropertyList";
constexpr const char* RightHeader="shuliang";constexpr const char* RightText="85";constexpr bool Equipment=false;
constexpr float Columns[]{.5f,.40000001f};constexpr const char* TextPanels[]{"PropertyDescription","PropertyProp"};
#endif
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void Run(const std::filesystem::path& root,const std::filesystem::path& output){
    using pal4::detail::Export;using pal4::detail::NativeString;
    Check(!std::filesystem::exists(output),"use a new Property oracle directory");std::filesystem::create_directories(output);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600)&&!IsWindowVisible(frame.window),"hidden Property oracle");
    struct Filesystem{bool ready=RtFSManagerOpen(8)!=FALSE;~Filesystem(){if(ready)RtFSManagerClose();}} fs;Check(fs.ready,"Property filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.HideMainLayout(),"Property oracle resources");
    for(const auto* set:{"kuang2_0","zi_0","gy_0","jingquedianji_0","maimai_0","MultiList_0"})Check(ui.LoadImageset(root,(std::string("gamedata\\ui\\imagesets\\")+set+".imageset").c_str()),"Property oracle imageset");
    const auto base=GetModuleHandleA("CEGUIBase.dll"),look=GetModuleHandleA("OIRAMLOOK.dll");
    {const auto manager=Export<void* (__cdecl*)()>(base,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    if(Equipment)pal4::detail::EnsureOriginalLevelFont(base);
    NativeString path(base,std::string("gamedata\\ui\\layouts\\")+Layout+".xml"),prefix(base,"inventoryOracle/"),empty(base,"");
    const auto layout=Export<void* (__thiscall*)(void*,const void*,const void*,const void*,void*,void*)>(base,"?loadWindowLayout@WindowManager@CEGUI@@QAEPAVWindow@2@ABVString@2@00P6A_NPAV32@AAV42@2PAX@Z3@Z")(manager,path.Data(),prefix.Data(),empty.Data(),nullptr,nullptr);Check(layout,"Property oracle layout");
    NativeString name(base,std::string("inventoryOracle/")+List);const auto list=Export<void* (__thiscall*)(const void*,const void*)>(base,"?getWindow@WindowManager@CEGUI@@QBEPAVWindow@2@ABVString@2@@Z")(manager,name.Data());
    const auto columns=Export<unsigned (__thiscall*)(const void*)>(base,"?getColumnCount@MultiColumnList@CEGUI@@QBEIXZ");while(columns(list))Export<void (__thiscall*)(void*,unsigned)>(base,"?removeColumn@MultiColumnList@CEGUI@@QAEXI@Z")(list,0);
    for(unsigned i=0;i<2;++i){Export<void (__thiscall*)(void*,const void*,unsigned,float)>(base,"?addColumn@MultiColumnList@CEGUI@@QAEXABVString@2@IM@Z")(list,empty.Data(),i,Columns[i]);NativeString set(base,"zi0"),image(base,i?RightHeader:"mingcheng");Export<void (__thiscall*)(void*,unsigned,const void*,const void*)>(base,"?setColumnLabelImage@MultiColumnList@CEGUI@@QAEXIABVString@2@0@Z")(list,i,set.Data(),image.Data());}
    Check(ui.BindDialogRootParent(reinterpret_cast<unsigned>(layout),true,0),"Property oracle parent");
    std::vector<std::unique_ptr<pal4::NativeEquipmentListItem>> equipment_items;
    std::vector<std::unique_ptr<pal4::NativeCeguiDefaultListItem>> items;std::ofstream report(output/"geometry.json");const auto font=Export<const void* (__thiscall*)(const void*,bool)>(base,"?getFont@Window@CEGUI@@QBEPBVFont@2@_N@Z")(list,true);Check(font,"Property oracle font");
    const auto font_height=Export<float (__thiscall*)(const void*,float)>(base,"?getFontHeight@Font@CEGUI@@QBEMM@Z")(font,1);const auto font_line=Export<float (__thiscall*)(const void*,float)>(base,"?getLineSpacing@Font@CEGUI@@QBEMM@Z")(font,1);
    const auto baseline=Export<float (__thiscall*)(const void*,float)>(base,"?getBaseline@Font@CEGUI@@QBEMM@Z")(font,1);
    std::ofstream colours(output/"list-colours.json");colours<<"{";
    for(unsigned i=0;i<2;++i){if(i)colours<<',';colours<<(i?"\"disabled\":[":"\"normal\":[");const auto colour=static_cast<const char*>(list)+(i?0x704:0x764);unsigned n{};
        for(const char* symbol:{"?getRed@colour@CEGUI@@QBEMXZ","?getGreen@colour@CEGUI@@QBEMXZ","?getBlue@colour@CEGUI@@QBEMXZ","?getAlpha@colour@CEGUI@@QBEMXZ"}){if(n++)colours<<',';colours<<Export<float (__thiscall*)(const void*)>(base,symbol)(colour);}colours<<']';}
    colours<<'}';colours.close();Check(bool(colours),"inventory oracle item colours");
    report<<"{\"layout\":\""<<Layout<<"\",\"font_baseline\":"<<baseline<<",\"backend\":\"cegui-dll\",\"font_height\":"<<font_height<<",\"font_line_spacing\":"<<font_line<<",\"samples\":[";
    for(unsigned count:{0u,1u,6u,20u}){
        Export<void (__thiscall*)(void*)>(base,"?resetList@MultiColumnList@CEGUI@@QAEXXZ")(list);items.clear();equipment_items.clear();
        for(unsigned row=0;row<count;++row){
            (void)Export<unsigned (__thiscall*)(void*,unsigned)>(base,"?addRow@MultiColumnList@CEGUI@@QAEII@Z")(list,0);
            for(unsigned col=0;col<2;++col){unsigned address{};
                if(Equipment&&col==0){auto item=std::make_unique<pal4::NativeEquipmentListItem>(base,look,reinterpret_cast<unsigned>(list),"Equipment",row+1,row==0||row==2,row==1||row==2);address=item->Address();equipment_items.push_back(std::move(item));}
                else{auto item=std::make_unique<pal4::NativeCeguiDefaultListItem>(base,look,reinterpret_cast<unsigned>(list),col?RightText:"Property");if(Equipment)item->SetDisabledAppearance(row==1||row==2);address=item->Address();items.push_back(std::move(item));}
                Export<void (__thiscall*)(void*,void*,unsigned,unsigned)>(base,"?setItem@MultiColumnList@CEGUI@@QAEXPAVListboxItem@2@II@Z")(list,reinterpret_cast<void*>(address),col,row);
            }
        }
        if(count)Export<void (__thiscall*)(void*,int)>(base,"?setHoverRowIndex@MultiColumnList@CEGUI@@QAEXH@Z")(list,0);
        Check(frame.Begin()&&ui.Render(),"Property oracle render");const auto bytes=frame.ReadPixels();std::ofstream image(output/("rows-"+std::to_string(count)+".rgba"),std::ios::binary);image.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
        std::array<float,4> area{};Export<void* (__thiscall*)(const void*,void*)>(look,"?getListRenderArea@OLMultiColumnList@CEGUI@@MBE?AVRect@2@XZ")(list,area.data());const auto header=Export<void* (__thiscall*)(const void*)>(look,"?getListHeader@OLMultiColumnList@CEGUI@@QBEPAVListHeader@2@XZ")(list);
        const auto header_position=pal4::NativeCeguiWindowPointerEvents(base).AbsolutePosition(reinterpret_cast<unsigned>(header));const auto header_width=*reinterpret_cast<const float*>(static_cast<const char*>(header)+268),header_height=*reinterpret_cast<const float*>(static_cast<const char*>(header)+272);
        const auto width=Export<float (__thiscall*)(const void*,unsigned)>(base,"?getColumnPixelWidth@ListHeader@CEGUI@@QBEMI@Z");const auto height=count?Export<float (__thiscall*)(const void*,unsigned)>(base,"?getHighestRowItemHeight@MultiColumnList@CEGUI@@IBEMI@Z")(list,0):0;
        const auto bar=*reinterpret_cast<void**>(static_cast<char*>(list)+1204);const auto metric=[&](const char* symbol){return Export<float (__thiscall*)(const void*)>(base,symbol)(bar);};
        if(count)report<<',';report<<"{\"rows\":"<<count<<",\"header\":["<<header_position.x<<','<<header_position.y<<','<<header_width<<','<<header_height<<"],\"area\":["<<area[0]<<','<<area[1]<<','<<area[2]<<','<<area[3]<<"],\"column_widths\":["<<width(header,0)<<','<<width(header,1)<<"],\"row_height\":"<<height<<",\"page_size\":"<<metric("?getPageSize@Scrollbar@CEGUI@@QBEMXZ")<<",\"document_size\":"<<metric("?getDocumentSize@Scrollbar@CEGUI@@QBEMXZ")<<'}';
    }
    if(Equipment)EquipmentHitOracle(base,look,manager,output);
    {std::ofstream text_report(output/"text-panels.json");text_report<<"[";bool comma{};
    for(const char* control:TextPanels){
        NativeString key(base,std::string("inventoryOracle/")+control);
        const auto edit=Export<void* (__thiscall*)(const void*,const void*)>(base,"?getWindow@WindowManager@CEGUI@@QBEPAVWindow@2@ABVString@2@@Z")(manager,key.Data());
        for(bool long_text:{false,true}){
            const std::string value=long_text?std::string(4096,'W'):"Property";NativeString text(base,value);
            Export<void (__thiscall*)(void*,const void*)>(base,"?setText@Window@CEGUI@@QAEXABVString@2@@Z")(edit,text.Data());
            std::array<float,4> area{};Export<void* (__thiscall*)(const void*,void*)>(look,"?getTextRenderArea@OLMultiLineEditbox@CEGUI@@MBE?AVRect@2@XZ")(edit,area.data());
            const auto height=Export<float (__thiscall*)(const void*)>(look,"?getTextHeight@OLFormatEditbox@CEGUI@@QBEMXZ")(edit);
            if(comma)text_report<<',';comma=true;text_report<<"{\"control\":\""<<control<<"\",\"long\":"<<(long_text?"true":"false")<<",\"area\":["<<area[0]<<','<<area[1]<<','<<area[2]<<','<<area[3]<<"],\"content_height\":"<<height<<'}';
        }
    }text_report<<']';Check(bool(text_report),"Property text oracle report");}
    report<<"],\"status\":\"passed\"}";report.close();Check(bool(report),"Property oracle receipt");Export<void (__thiscall*)(void*)>(base,"?resetList@MultiColumnList@CEGUI@@QAEXXZ")(list);items.clear();equipment_items.clear();Check(ui.BindDialogRootParent(reinterpret_cast<unsigned>(layout),false,0),"Property oracle detach");Export<void (__thiscall*)(void*,void*)>(base,"?destroyWindow@WindowManager@CEGUI@@QAEXPAVWindow@2@@Z")(manager,layout);}
    ui.Stop();Check(ui.TextureCreates()==ui.TextureDestroys(),"Property oracle normal cleanup");std::ofstream receipt(output/"receipt.json");receipt<<R"({"status":"passed","normal_ui_stop":true})";
}
}
int CppMain(int argc,char** argv)try{Check(argc==3,"usage: Property-list-oracle GAME_ROOT OUTPUT");pal4::test::NativeDesktopObservation desktop;Run(argv[1],std::filesystem::absolute(argv[2]));desktop.Check("Property list oracle");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
int main(int argc,char** argv){SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);__try{return CppMain(argc,argv);}__except(EXCEPTION_EXECUTE_HANDLER){std::cerr<<"Property oracle DLL exception "<<std::hex<<GetExceptionCode()<<'\n';return 2;}}
