#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "core/session/native_game_allocator.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <rtfsyst.h>
#include <iostream>
#include <stdexcept>

namespace {
void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
std::uint32_t Word(std::uint32_t a){return *reinterpret_cast<const std::uint32_t*>(a);}
struct Filesystem{bool open{};~Filesystem(){if(open)RtFSManagerClose();}};
void Run(const std::filesystem::path& root){
    pal4::NativeCeguiPackageResourceProvider invalid;
    Require(!invalid.CreateOwned(GetModuleHandleA("kernel32.dll")) && !invalid.OwnedAddress() && !invalid.LastError().empty(),
        "missing public constructor exports reject before allocating a provider");
    invalid.ReleaseOwned();
    pal4::test::NativeFrameSession frame;Require(frame.Start(800,600),"owned provider SDK frame startup");
    Require(!IsWindowVisible(frame.window),"owned provider window remains hidden");
    Filesystem files;files.open=RtFSManagerOpen(8)!=FALSE;Require(files.open,"owned provider filesystem startup");
    pal4::InitializeNativeGameAllocatorPolicy();
    const auto before=pal4_game_accounted_bytes();
    pal4::NativeCeguiUiSession ui;
    for(unsigned cycle=0;cycle<2;++cycle){
        Require(ui.Start(root,800,600),ui.LastError().c_str());
        const auto module=GetModuleHandleA("CEGUIBase.dll");
        using pal4::detail::Export;
        const auto provider=ui.ResourceProviderAddress();
        Require(provider && pal4_game_usable_size(reinterpret_cast<void*>(provider))==156,
            "System construction calls renderer factory for actual156-byte game allocation");
        const auto actual=Export<void* (__thiscall*)(void*)>(module,"?getResourceProvider@System@CEGUI@@QBEPAVResourceProvider@2@XZ")(
            reinterpret_cast<void*>(ui.SystemAddress()));
        Require(reinterpret_cast<std::uint32_t>(actual)==provider,"actual DLL System consumes owned provider directly");
        Require(Word(provider+4)==0 && Word(provider+8)==32 && !Word(provider+12) && !Word(provider+16) && !Word(provider+20) && !Word(provider+24),
            "public DLL constructor preserves original empty retained String fields");
        const auto vt=Word(provider);
        Require(Word(vt) && Word(vt+4) && Word(vt+8)==reinterpret_cast<std::uint32_t>(Export<void*>(module,
            "?unloadRawDataContainer@ResourceProvider@CEGUI@@UAEXAAVRawDataContainer@2@@Z")),
            "actual deleting/load slots and public base unload match provider contract");
        pal4::NativeCeguiPackageResourceProvider duplicate;
        Require(!duplicate.CreateOwned(module) && !duplicate.OwnedAddress(),"duplicate factory rejected without replacing System owner");
        Require(!ui.LoadImageset(root/"PAL4_MISSING_PROVIDER_ROOT","gamedata\\ui\\fonts\\fontPuzzle_0.imageset") &&
            ui.ResourceProviderAddress()==provider,"failed package binding preserves actual provider for retry or System cleanup");
        const auto prior_textures=ui.TextureLoads();
        Require(ui.LoadOriginalPuzzleFont(root),ui.LastError().c_str());
        std::cout<<"owned provider cycle="<<cycle<<" loads="<<ui.ResourceLoads()<<" textures="<<ui.TextureLoads()
                 <<" address="<<ui.ResourceProviderAddress()<<" expected="<<provider<<'\n';
        Require(ui.ResourceLoads()==2 && ui.TextureLoads()==prior_textures+1 && ui.ResourceProviderAddress()==provider,
            "same provider actually loads original XML font/imageset and PNG resources");
        ui.Stop();ui.Stop();
        Require(!ui.ResourceProviderAddress() && !ui.ResourceProviderFallbackReleaseCount() && pal4_game_accounted_bytes()==before,
            "System itself invokes deleting callback exactly once; no fallback or leaked game allocation");
    }
    struct Module {HMODULE value{};~Module(){if(value)FreeLibrary(value);}};
    Module library{LoadLibraryExW((root/"CEGUIBase.dll").c_str(),nullptr,LOAD_WITH_ALTERED_SEARCH_PATH)};
    Require(library.value!=nullptr,"fallback test retains public DLL lifetime");
    {
        pal4::NativeCeguiPackageResourceProvider pending;
        const auto pointer=pending.CreateOwned(library.value);Require(pointer!=nullptr,"prepare provider before System publication");
        pending.Unbind();Require(pending.OwnedAddress()==reinterpret_cast<std::uint32_t>(pointer),
            "unbinding reads preserves System deleting callback and owned image");
        pending.ReleaseOwned();pending.ReleaseOwned();
        Require(!pending.OwnedAddress() && pending.FallbackReleaseCount()==1 && pal4_game_accounted_bytes()==before,
            "failed-System fallback releases once and balances game allocator");
    }
    try{
        pal4::NativeCeguiPackageResourceProvider unwinding;
        Require(unwinding.CreateOwned(library.value)!=nullptr,"prepare provider for constructor interruption");
        throw std::runtime_error("provider-unwind-marker");
    }catch(const std::runtime_error& e){Require(std::string(e.what())=="provider-unwind-marker","unexpected provider preparation failure");}
    Require(pal4_game_accounted_bytes()==before,"exceptional host unwinding reclaims unpublished provider before DLL unload");
    std::cout<<"PASS: renderer factory, actual System-owned156-byte provider, retained DLL String, real CPK font/PNG load, failed bind retry and two exact shutdown/restart cycles\n";
}
}
int main(int argc,char** argv){try{
    Require(argc==2,"provide original game directory");pal4::test::NativeDesktopObservation desktop;
    Run(argv[1]);desktop.Check("owned provider test preserves desktop focus and cursor");return 0;
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
