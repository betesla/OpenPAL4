#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ports/windows_rw/ui/native_cegui_default_list_item.h"
#include "ports/windows_rw/ui/native_equipment_list_item.h"
#include "ports/windows_rw/ui/native_cegui_window_pointer_events.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
namespace {
void Check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
void Run(const std::filesystem::path& root,const std::filesystem::path& out,unsigned mode){
    using pal4::detail::Export;using pal4::detail::NativeString;
    Check(!std::filesystem::exists(out),"new Smith oracle output required");std::filesystem::create_directories(out);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600),"hidden Smith oracle host");
    struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}} fs;Check(fs.ready,"Smith oracle filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.HideMainLayout(),"Smith oracle original UI");
    for(const char* set:{"kuang_0","kuang2_0","zi_0","gy_0","jingquedianji_0","maimai_0","duihuakuang_0","MultiList_0"})Check(ui.LoadImageset(root,(std::string("gamedata\\ui\\imagesets\\")+set+".imageset").c_str()),"Smith oracle imageset");
    {const auto base=GetModuleHandleA("CEGUIBase.dll"),look=GetModuleHandleA("OIRAMLOOK.dll");const auto manager=Export<void* (__cdecl*)()>(base,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    NativeString path(base,"gamedata\\ui\\layouts\\SmithWindow.xml"),prefix(base,"smithOracle/"),empty(base,"");
    const auto layout=Export<void* (__thiscall*)(void*,const void*,const void*,const void*,void*,void*)>(base,"?loadWindowLayout@WindowManager@CEGUI@@QAEPAVWindow@2@ABVString@2@00P6A_NPAV32@AAV42@2PAX@Z3@Z")(manager,path.Data(),prefix.Data(),empty.Data(),nullptr,nullptr);
    Check(layout&&ui.BindDialogRootParent(reinterpret_cast<unsigned>(layout),true),"Smith oracle layout");
    std::ofstream report(out/"geometry.json");report<<std::unitbuf;report<<'[';bool comma{};
    for(const char* name:{"ListEquipment","ListPrescription"}) {
        const bool equipment=std::string_view(name)=="ListEquipment";
        NativeString key(base,std::string("smithOracle/")+name);
        const auto list=Export<void* (__thiscall*)(const void*,const void*)>(base,"?getWindow@WindowManager@CEGUI@@QBEPAVWindow@2@ABVString@2@@Z")(manager,key.Data());
        const auto count_columns=Export<unsigned (__thiscall*)(const void*)>(base,"?getColumnCount@MultiColumnList@CEGUI@@QBEIXZ");
        while(count_columns(list))Export<void (__thiscall*)(void*,unsigned)>(base,"?removeColumn@MultiColumnList@CEGUI@@QAEXI@Z")(list,0);
        const unsigned columns=equipment||mode?2:3;
        for(unsigned i=0;i<columns;++i){
            const float fraction=i==0?.5f:equipment||mode?.395f:.197f;
            Export<void (__thiscall*)(void*,const void*,unsigned,float)>(base,"?addColumn@MultiColumnList@CEGUI@@QAEXABVString@2@IM@Z")(list,empty.Data(),i,fraction);
            const char* label=i==0?"mingcheng":equipment?"dengji":mode==1?"xuyaoqianli":mode==2?"xuyaolingxu":i==1?"leibie":"dengji";
            NativeString set(base,"zi0"),image(base,label);
            Export<void (__thiscall*)(void*,unsigned,const void*,const void*)>(base,"?setColumnLabelImage@MultiColumnList@CEGUI@@QAEXIABVString@2@0@Z")(list,i,set.Data(),image.Data());
        }
        // Original Smith construction sets this policy false on both lists.
        Export<void (__thiscall*)(void*,bool)>(base,"?setShowVertScrollbar@MultiColumnList@CEGUI@@QAEX_N@Z")(list,false);
        std::vector<std::unique_ptr<pal4::NativeCeguiDefaultListItem>> plain;
        std::vector<std::unique_ptr<pal4::NativeEquipmentListItem>> names;
        for(unsigned count:{0u,1u,6u,20u}){
            Export<void (__thiscall*)(void*)>(base,"?resetList@MultiColumnList@CEGUI@@QAEXXZ")(list);plain.clear();names.clear();
            for(unsigned row=0;row<count;++row){
                (void)Export<unsigned (__thiscall*)(void*,unsigned)>(base,"?addRow@MultiColumnList@CEGUI@@QAEII@Z")(list,0);
                for(unsigned col=0;col<columns;++col){unsigned item{};
                    if(equipment&&col==0){auto cell=std::make_unique<pal4::NativeEquipmentListItem>(base,look,reinterpret_cast<unsigned>(list),"Smith equipment",row+1,row%2==0,row%3==0);item=cell->Address();names.push_back(std::move(cell));}
                    else{auto cell=std::make_unique<pal4::NativeCeguiDefaultListItem>(base,look,reinterpret_cast<unsigned>(list),col==0?"Smith recipe":col==1?"12":"54");cell->SetId(row+1);cell->SetDisabledAppearance(row%3==0);item=cell->Address();plain.push_back(std::move(cell));}
                    Export<void (__thiscall*)(void*,void*,unsigned,unsigned)>(base,"?setItem@MultiColumnList@CEGUI@@QAEXPAVListboxItem@2@II@Z")(list,reinterpret_cast<void*>(item),col,row);
                }
            }
            if(count)Export<void (__thiscall*)(void*,int)>(base,"?setHoverRowIndex@MultiColumnList@CEGUI@@QAEXH@Z")(list,0);
            Check(frame.Begin()&&ui.Render(),"Smith oracle framebuffer");const auto pixels=frame.ReadPixels();std::ofstream capture(out/(std::string(name)+"-rows-"+std::to_string(count)+".rgba"),std::ios::binary);capture.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
            std::array<float,4> area{};Export<void* (__thiscall*)(const void*,void*)>(look,"?getListRenderArea@OLMultiColumnList@CEGUI@@MBE?AVRect@2@XZ")(list,area.data());
            const auto header=Export<void* (__thiscall*)(const void*)>(look,"?getListHeader@OLMultiColumnList@CEGUI@@QBEPAVListHeader@2@XZ")(list);
            const auto pos=pal4::NativeCeguiWindowPointerEvents(base).AbsolutePosition(reinterpret_cast<unsigned>(header));
            const auto height=count?Export<float (__thiscall*)(const void*,unsigned)>(base,"?getHighestRowItemHeight@MultiColumnList@CEGUI@@IBEMI@Z")(list,0):0;
            const auto bar=*reinterpret_cast<void**>(static_cast<char*>(list)+1204);
            if(comma)report<<',';comma=true;report<<"{\"list\":\""<<name<<"\",\"rows\":"<<count<<",\"area\":["<<area[0]<<','<<area[1]<<','<<area[2]<<','<<area[3]<<"],\"header\":["<<pos.x<<','<<pos.y<<','<<*reinterpret_cast<const float*>(static_cast<char*>(header)+268)<<','<<*reinterpret_cast<const float*>(static_cast<char*>(header)+272)<<"],\"column_widths\":[";
            for(unsigned col=0;col<columns;++col){if(col)report<<',';report<<Export<float (__thiscall*)(const void*,unsigned)>(base,"?getColumnPixelWidth@ListHeader@CEGUI@@QBEMI@Z")(header,col);}
            report<<"],\"row_height\":"<<height<<",\"page_size\":"<<Export<float (__thiscall*)(const void*)>(base,"?getPageSize@Scrollbar@CEGUI@@QBEMXZ")(bar)<<",\"document_size\":"<<Export<float (__thiscall*)(const void*)>(base,"?getDocumentSize@Scrollbar@CEGUI@@QBEMXZ")(bar)<<'}';
        }
        Export<void (__thiscall*)(void*)>(base,"?resetList@MultiColumnList@CEGUI@@QAEXXZ")(list);plain.clear();names.clear();
    }report<<']';Check(bool(report),"Smith oracle report");Check(ui.BindDialogRootParent(reinterpret_cast<unsigned>(layout),false),"Smith oracle detach");Export<void (__thiscall*)(void*,void*)>(base,"?destroyWindow@WindowManager@CEGUI@@QAEXPAVWindow@2@@Z")(manager,layout);}
    ui.Stop();Check(ui.TextureCreates()==ui.TextureDestroys(),"Smith oracle normal UI stop");
}
}
int main(int argc,char** argv)try{
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    Check(argc==4,"usage: smith-list-oracle GAME_ROOT OUTPUT MODE");
    const auto mode=std::stoul(argv[3]);Check(mode<=2,"Smith oracle mode");
    pal4::test::NativeDesktopObservation desktop;
    Run(argv[1],std::filesystem::absolute(argv[2]),mode);desktop.Check("Smith list oracle");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
