#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ports/windows_rw/ui/native_cegui_default_list_item.h"
#include "ui/game/native_rich_text_list_item.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
namespace {
void Check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
void Run(const std::filesystem::path& root,const std::filesystem::path& out,bool long_text){
    using pal4::detail::Export;using pal4::detail::NativeString;
    Check(!std::filesystem::exists(out),"new Mission oracle output required");std::filesystem::create_directories(out);
    pal4::test::NativeFrameSession frame;Check(frame.Start(800,600),"hidden Mission oracle host");
    struct Fs{bool ready=RtFSManagerOpen(8)!=FALSE;~Fs(){if(ready)RtFSManagerClose();}} fs;Check(fs.ready,"Mission oracle filesystem");
    pal4::NativeCeguiUiSession ui;Check(ui.Start(root,800,600)&&ui.LoadImageset(root,"gamedata\\ui\\fonts\\fontPuzzle_0.imageset")&&ui.InitializeWidgetRendering(root)&&ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset")&&ui.LoadOriginalMainLayout()&&ui.HideMainLayout(),"Mission oracle original UI");
    for(const char* set:{"kuang_0","kuang2_0","zi_0","gy_0","jingquedianji_0","maimai_0","MultiList_0"})Check(ui.LoadImageset(root,(std::string("gamedata\\ui\\imagesets\\")+set+".imageset").c_str()),"Mission oracle imageset");
    {const auto base=GetModuleHandleA("CEGUIBase.dll"),look=GetModuleHandleA("OIRAMLOOK.dll");const auto manager=Export<void* (__cdecl*)()>(base,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    NativeString path(base,"gamedata\\ui\\layouts\\MissionWindow.xml"),prefix(base,"missionOracle/"),empty(base,"");
    const auto layout=Export<void* (__thiscall*)(void*,const void*,const void*,const void*,void*,void*)>(base,"?loadWindowLayout@WindowManager@CEGUI@@QAEPAVWindow@2@ABVString@2@00P6A_NPAV32@AAV42@2PAX@Z3@Z")(manager,path.Data(),prefix.Data(),empty.Data(),nullptr,nullptr);
    Check(layout&&ui.BindDialogRootParent(reinterpret_cast<unsigned>(layout),true),"Mission oracle layout");
    std::ofstream report(out/"geometry.json");report<<std::unitbuf;report<<'[';bool comma{};
    for(const char* name:{"List","ListStory"}){std::cerr<<"Oracle list "<<name<<std::endl;NativeString key(base,std::string("missionOracle/")+name);const auto list=Export<void* (__thiscall*)(const void*,const void*)>(base,"?getWindow@WindowManager@CEGUI@@QBEPAVWindow@2@ABVString@2@@Z")(manager,key.Data());
        while(const auto before=Export<unsigned (__thiscall*)(const void*)>(base,"?getColumnCount@MultiColumnList@CEGUI@@QBEIXZ")(list)){Export<void (__thiscall*)(void*,unsigned)>(base,"?removeColumn@MultiColumnList@CEGUI@@QAEXI@Z")(list,0);Check(Export<unsigned (__thiscall*)(const void*)>(base,"?getColumnCount@MultiColumnList@CEGUI@@QBEIXZ")(list)<before,"oracle initial column removal made no progress");}
        for(const char* fn:{"?setUserColumnSizingEnabled@MultiColumnList@CEGUI@@QAEX_N@Z","?setUserColumnDraggingEnabled@MultiColumnList@CEGUI@@QAEX_N@Z","?setUserSortControlEnabled@MultiColumnList@CEGUI@@QAEX_N@Z"})Export<void (__thiscall*)(void*,bool)>(base,fn)(list,false);
        NativeString title(base,"Mission");Export<void (__thiscall*)(void*,const void*,unsigned,float)>(base,"?addColumn@MultiColumnList@CEGUI@@QAEXABVString@2@IM@Z")(list,title.Data(),0,.9f);*reinterpret_cast<unsigned char*>(static_cast<char*>(list)+1239)=0;
        std::vector<std::unique_ptr<pal4::NativeCeguiDefaultListItem>> plain;std::vector<std::unique_ptr<pal4::NativeRichTextListItem>> rich;
        const float width=Export<float (__thiscall*)(const void*,unsigned)>(base,"?getColumnHeaderWidth@MultiColumnList@CEGUI@@QBEMI@Z")(list,0);std::array<float,2> relative{width,0},absolute{};Export<void* (__thiscall*)(const void*,void*,const void*)>(base,"?relativeToAbsolute@Window@CEGUI@@QBE?AVVector2@2@ABV32@@Z")(list,absolute.data(),relative.data());
        for(unsigned count:(std::string_view(name)=="List"?std::vector<unsigned>{0,1,6}:std::vector<unsigned>{0,1})){std::cerr<<"Rows "<<count<<std::endl;Export<void (__thiscall*)(void*)>(base,"?resetList@MultiColumnList@CEGUI@@QAEXXZ")(list);plain.clear();rich.clear();
            for(unsigned i=0;i<count;++i){std::cerr<<"Item "<<i<<std::endl;(void)Export<unsigned (__thiscall*)(void*,unsigned)>(base,"?addRow@MultiColumnList@CEGUI@@QAEII@Z")(list,0);unsigned item{};if(std::string_view(name)=="List"){auto cell=std::make_unique<pal4::NativeCeguiDefaultListItem>(base,look,reinterpret_cast<unsigned>(list),"Mission");cell->SetId(i+1);cell->SetMissionAvailability(i%2==0);item=cell->Address();plain.push_back(std::move(cell));}else{auto cell=std::make_unique<pal4::NativeRichTextListItem>(base,look,long_text?std::string(4000,'W'):std::string("Chapter <dc1>original</dc1> description."),absolute[0]);cell->SetId(i+1);item=cell->Address();rich.push_back(std::move(cell));}Export<void (__thiscall*)(void*,void*,unsigned,unsigned)>(base,"?setItem@MultiColumnList@CEGUI@@QAEXPAVListboxItem@2@II@Z")(list,reinterpret_cast<void*>(item),0,i);}
            if(!rich.empty()){const auto item=rich[0]->Address();const auto parent=*reinterpret_cast<const unsigned*>(item+316);std::array<float,4> parent_rect{};using ParentRect=void* (__thiscall*)(const void*,void*);reinterpret_cast<ParentRect>((*reinterpret_cast<void***>(parent))[69])(reinterpret_cast<const void*>(parent),parent_rect.data());std::array<float,2> raw_size{};using Size=void* (__thiscall*)(const void*,void*);reinterpret_cast<Size>((*reinterpret_cast<void***>(item))[1])(reinterpret_cast<const void*>(item),raw_size.data());std::cerr<<"Rich parent "<<parent_rect[0]<<","<<parent_rect[1]<<","<<parent_rect[2]<<","<<parent_rect[3]<<" raw="<<raw_size[0]<<","<<raw_size[1]<<std::endl;}
            std::array<float,4> area{};Export<void* (__thiscall*)(const void*,void*)>(look,"?getListRenderArea@OLMultiColumnList@CEGUI@@MBE?AVRect@2@XZ")(list,area.data());const auto height=count?Export<float (__thiscall*)(const void*,unsigned)>(base,"?getHighestRowItemHeight@MultiColumnList@CEGUI@@IBEMI@Z")(list,0):0;const auto bar=*reinterpret_cast<void**>(static_cast<char*>(list)+1204);
            if(comma)report<<',';comma=true;report<<"{\"list\":\""<<name<<"\",\"rows\":"<<count<<",\"area\":["<<area[0]<<','<<area[1]<<','<<area[2]<<','<<area[3]<<"],\"column_width\":"<<absolute[0]<<",\"row_height\":"<<height<<",\"page_size\":"<<Export<float (__thiscall*)(const void*)>(base,"?getPageSize@Scrollbar@CEGUI@@QBEMXZ")(bar)<<",\"document_size\":"<<Export<float (__thiscall*)(const void*)>(base,"?getDocumentSize@Scrollbar@CEGUI@@QBEMXZ")(bar)<<'}';
        }std::cerr<<"Clear "<<name<<std::endl;Export<void (__thiscall*)(void*)>(base,"?resetList@MultiColumnList@CEGUI@@QAEXXZ")(list);plain.clear();rich.clear();
    }report<<']';Check(bool(report),"Mission oracle report");Check(ui.BindDialogRootParent(reinterpret_cast<unsigned>(layout),false),"Mission oracle detach");Export<void (__thiscall*)(void*,void*)>(base,"?destroyWindow@WindowManager@CEGUI@@QAEXPAVWindow@2@@Z")(manager,layout);}
    ui.Stop();Check(ui.TextureCreates()==ui.TextureDestroys(),"Mission oracle normal UI stop");
}
}
int main(int argc,char** argv)try{SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);Check(argc==3||(argc==4&&std::string_view(argv[3])=="--long"),"usage: mission-list-oracle GAME_ROOT OUTPUT [--long]");pal4::test::NativeDesktopObservation desktop;Run(argv[1],std::filesystem::absolute(argv[2]),argc==4);desktop.Check("Mission list oracle");return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
