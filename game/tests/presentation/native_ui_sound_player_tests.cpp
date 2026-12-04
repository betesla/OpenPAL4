#include "ui/game/native_ui_sound_player.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "core/session/native_game_allocator.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
std::uint32_t Word(std::uint32_t a){return *reinterpret_cast<const std::uint32_t*>(a);}
void Run(const std::filesystem::path& root){
    pal4::test::NativeFrameSession frame;
    Require(frame.Start(800,600),"sound test SDK startup");
    Require(!IsWindowVisible(frame.window),"sound test window stays hidden");
    pal4::NativeCeguiUiSession ui;
    Require(ui.Start(root,800,600),ui.LastError().c_str());
    const auto module=GetModuleHandleA("CEGUIBase.dll");
    using pal4::detail::Export;
    const auto manager=Export<void* (__cdecl*)()>(module,"?getSingletonPtr@WindowManager@CEGUI@@SAPAV12@XZ")();
    const auto get=Export<void* (__thiscall*)(void*)>(module,"?getDefaultSoundPlayer@WindowManager@CEGUI@@QBEPAVSoundPlayer@2@XZ");
    const auto set=Export<void (__thiscall*)(void*,void*)>(module,"?setDefaultSoundPlayer@WindowManager@CEGUI@@QAEXPAVSoundPlayer@2@@Z");
    void* prior=get(manager);
    struct Foreign{unsigned calls{};virtual void OnSound(const void*){++calls;}} foreign;
    set(manager,&foreign);
    std::vector<std::string> played;
    unsigned flags{};
    pal4::NativeUiSoundPlayer* current{};
    bool throw_playback=false,close_inside=false;
    pal4::NativeUiSoundPlayer sound(module,[&](std::string_view file,std::uint8_t flag){
        Require(flag==1,"default sound uses existing playing-handle gate");++flags;
        if(close_inside){current->Close();throw std::runtime_error("close unexpectedly allowed");}
        if(throw_playback)throw std::runtime_error("playback-failure-marker");
        played.emplace_back(file);
    });
    current=&sound;
    Require(get(manager)==reinterpret_cast<void*>(sound.Address()),"actual WindowManager binds owned game image");
    Require(Word(sound.Address()+16)==3,"actual retained map has three entries");
    bool duplicate=false;try{pal4::NativeUiSoundPlayer second(module,[](auto,auto){});}
    catch(const std::logic_error&){duplicate=true;}
    Require(duplicate && get(manager)==reinterpret_cast<void*>(sound.Address()),"duplicate owner rejected before replacing active sink");
    const auto head=Word(sound.Address()+8);
    Require(head && Word(head+4)!=head,"actual sound map is initialized");
    const auto invoke=[&](const void* key){
        auto self=get(manager);const auto vt=*reinterpret_cast<void***>(self);
        return reinterpret_cast<std::uint8_t (__thiscall*)(void*,const void*)>(vt[0])(self,key);
    };
    const std::array<const char*,3> symbols={"?SoundClicked@PushButton@CEGUI@@2VString@2@B",
        "?SoundClickDeny@PushButton@CEGUI@@2VString@2@B","?SoundSelectChanged@MultiColumnList@CEGUI@@2VString@2@B"};
    for(const auto* symbol:symbols)Require(invoke(Export<const void*>(module,symbol))==1,"DLL ABI dispatches actual sound map");
    Require(played==std::vector<std::string>{"wa01.wav","wa05.wav","wa02.wav"} && flags==3,
        "original three static CEGUI keys select original files exactly once");
    {pal4::detail::NativeString unknown(module,"UnmappedSound");
    (void)invoke(unknown.Data());}
    Require(played.size()==3 && Word(sound.Address()+16)==3,"unknown sounds neither play nor insert");
    throw_playback=true;(void)invoke(Export<const void*>(module,symbols[0]));
    bool caught=false;try{sound.RethrowCallbackError();}catch(const std::runtime_error& e){caught=std::string(e.what())=="playback-failure-marker";}
    Require(caught,"playback failure retained without crossing DLL ABI");sound.RethrowCallbackError();
    throw_playback=false;close_inside=true;(void)invoke(Export<const void*>(module,symbols[0]));
    caught=false;try{sound.RethrowCallbackError();}catch(const std::logic_error&){caught=true;}
    Require(caught && get(manager)==reinterpret_cast<void*>(sound.Address()),"active callback cannot retire itself");
    close_inside=false;
    sound.Close();sound.Close();
    Require(!sound.Address() && !sound.OutstandingAllocations() && get(manager)==&foreign,
        "close restores prior DLL sink and releases all actual map/key/file/image storage");
    {
        pal4::NativeUiSoundPlayer replacement(module,[](auto,auto){});
        set(manager,nullptr);replacement.Close();
        Require(!get(manager) && !replacement.OutstandingAllocations(),"retirement preserves a newer external binding");
    }
    set(manager,&foreign);
    const auto before_unwind=pal4_game_accounted_bytes();
    try{
        pal4::NativeUiSoundPlayer unwinding(module,[](auto,auto){});
        Require(get(manager)==reinterpret_cast<void*>(unwinding.Address()),"RAII owner installed before exceptional unwind");
        throw std::runtime_error("unwind-marker");
    }catch(const std::runtime_error& e){Require(std::string(e.what())=="unwind-marker","unexpected RAII construction failure");}
    Require(get(manager)==&foreign && pal4_game_accounted_bytes()==before_unwind,
        "exceptional destruction restores prior DLL binding and exact game allocation accounting");
    set(manager,prior);
    std::cout<<"PASS: actual default sink, three original DLL keys/files, unknown key, callback exception/reentry, prior binding and exact resource retirement\n";
    ui.Stop();
}
}
int main(int argc,char** argv){try{
    Require(argc==2,"provide original game root");
    pal4::test::NativeDesktopObservation desktop;Run(argv[1]);
    desktop.Check("UI sound binding preserves desktop focus and cursor");return 0;
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
