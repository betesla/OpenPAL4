#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/rmlui/host/win32_ui.h"
#include "../../ports/windows_rw/ui/cegui_exports_native.h"
#include "../support/native_cegui_frame_session.h"
#include "../support/native_desktop_observation.h"
#include <rtfsyst.h>
#include <fstream>
#include <iostream>
#include <utility>

namespace {
using Events = std::vector<std::pair<unsigned, unsigned>>;
void Check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
struct Sentinel {
    Events& events;
    unsigned kind;
    Sentinel(Events& events, unsigned kind) : events(events), kind(kind) {}
    virtual bool OnEvent(const void* event) const {
        const auto* words = static_cast<const unsigned*>(event);
        events.emplace_back(kind, words[kind == WM_CHAR ? 3u : 4u]);
        return false;
    }
    virtual ~Sentinel() = default;
};
struct Connections {
    HMODULE module;
    std::vector<void*> owned;
    ~Connections() {
        for (auto* connection : owned) {
            reinterpret_cast<void (__thiscall*)(void*)>((*reinterpret_cast<void***>(connection))[2])(connection);
            pal4::detail::Export<void (__thiscall*)(void*)>(module,"?release@Referenced@CEGUI@@QBEXXZ")(connection);
        }
    }
};
void Run(const std::filesystem::path& root, const std::filesystem::path& assets,
         const std::filesystem::path& out) {
    Check(!std::filesystem::exists(out), "use a new keyboard evidence directory");
    std::filesystem::create_directories(out);
    pal4::test::NativeFrameSession frame;
    Check(frame.Start(800, 600) && !IsWindowVisible(frame.window), "hidden keyboard frame");
    struct Fs { bool ready = RtFSManagerOpen(8) != FALSE; ~Fs() { if (ready) RtFSManagerClose(); } } fs;
    Check(fs.ready, "keyboard filesystem");
    pal4::NativeCeguiUiSession ui;
    if (!ui.Start(root,800,600) || !ui.LoadOriginalPuzzleFont(root) ||
        !ui.InitializeWidgetRendering(root) ||
        !ui.LoadImageset(root,"gamedata\\ui\\imagesets\\OiramLook.imageset") ||
        !ui.LoadOriginalMainLayout() || !ui.HideMainLayout()) throw std::runtime_error(ui.LastError());
    const auto module = GetModuleHandleW(L"CEGUIBase.dll");
    Events observed, callbacks;
    auto* sheet = pal4::detail::Export<void* (__thiscall*)(const void*)>(module,
        "?getGUISheet@System@CEGUI@@QBEPAVWindow@2@XZ")(reinterpret_cast<void*>(ui.SystemAddress()));
    pal4::detail::Export<void (__thiscall*)(void*)>(module,"?activate@Window@CEGUI@@QAEXXZ")(sheet);
    {
        Connections connections{module};
        const auto subscribe = reinterpret_cast<void* (__thiscall*)(void*,void**,const void*,void*)>((*reinterpret_cast<void***>(sheet))[2]);
        const char* names[]{"?EventKeyDown@Window@CEGUI@@2VString@2@B", "?EventKeyUp@Window@CEGUI@@2VString@2@B", "?EventCharacterKey@Window@CEGUI@@2VString@2@B"};
        const unsigned kinds[]{WM_KEYDOWN, WM_KEYUP, WM_CHAR};
        for (unsigned i=0; i<3; ++i) {
            void* connection{};
            subscribe(sheet,&connection,GetProcAddress(module,names[i]),new Sentinel(observed,kinds[i]));
            Check(connection != nullptr,"keyboard sentinel subscribed");
            connections.owned.push_back(connection);
        }
        const auto bind = [&] {
            Check(ui.BindKeyboardHandlers([&](unsigned event) {
                callbacks.emplace_back(WM_KEYDOWN,*reinterpret_cast<const unsigned*>(event+16)); return true;
            },[&](unsigned event) {
                callbacks.emplace_back(WM_KEYUP,*reinterpret_cast<const unsigned*>(event+16)); return true;
            }),"bind keyboard game callbacks");
        };
        const auto exercise = [&] {
            std::vector<bool> results;
            // Navigation aliases, direct navigation, global services, ordinary and unknown keys.
            for (unsigned key : {unsigned('W'),unsigned('A'),unsigned('S'),unsigned('D'),unsigned(VK_SPACE),unsigned(VK_RETURN),unsigned(VK_TAB),unsigned(VK_UP),unsigned(VK_LEFT),unsigned(VK_DOWN),unsigned(VK_RIGHT),unsigned(VK_F8),unsigned(VK_F9),unsigned('Q'),0xffu}) {
                const auto before=callbacks.size();
                results.push_back(ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,key,0));
                Check(callbacks.size()==before+1,"down dispatch completes synchronously");
                results.push_back(ui.ProcessKeyboardMessage(frame.window,WM_KEYUP,key,0));
                Check(callbacks.size()==before+2,"up dispatch completes synchronously");
            }
            const auto before=callbacks.size();
            results.push_back(ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,VK_ESCAPE,0));
            Check(callbacks.size()==before,"Escape down deferred");
            results.push_back(ui.ProcessKeyboardMessage(frame.window,WM_KEYUP,VK_ESCAPE,0));
            Check(callbacks.size()==before+2 && callbacks[before]==std::pair<unsigned,unsigned>{WM_KEYDOWN,1} && callbacks.back()==std::pair<unsigned,unsigned>{WM_KEYUP,1},"Escape release down before up");
            return results;
        };
        bind();
        Check(ui.LegacyKeyboardSubscriptionCount()==2,"legacy game subscriptions owned");
        const auto original_results=exercise();
        const auto original_callbacks=callbacks;
        Check(observed==callbacks && callbacks.size()==32,"original DLL independent keyboard sequence");
        // Unicode is a character event, not a down/up callback.
        const auto before_char=callbacks.size();
        (void)ui.ProcessKeyboardMessage(frame.window,WM_CHAR,0x4e2d,0);
        Check(callbacks.size()==before_char && observed.back()==std::pair<unsigned,unsigned>{WM_CHAR,0x4e2d},"original separate Unicode event");
        observed.clear();callbacks.clear();
        ui.SetUiPresentation(pal4::rmlui::CreateWin32Ui(static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice()),assets.string(),(out/"rmlui.log").string(),[](int){throw std::logic_error("keyboard leaked to menu");},[&](auto member){return ui.ReadUiResource(member);}));
        Check(ui.LegacyKeyboardSubscriptionCount()==0,"modern attachment retires legacy subscriptions");
        // Direct original injection still reaches the independent sentinel but not game callbacks.
        (void)pal4::detail::Export<bool (__thiscall*)(void*,unsigned)>(module,"?injectKeyDown@System@CEGUI@@QAE_NI@Z")(reinterpret_cast<void*>(ui.SystemAddress()),42);
        Check(observed==Events{{WM_KEYDOWN,42}} && callbacks.empty(),"retired subscriber cannot receive DLL events");
        observed.clear();
        bind();
        Check(exercise()==original_results && callbacks==original_callbacks,"modern callback results and sequence match DLL oracle");
        Check(observed.empty() && ui.LegacyKeyboardSubscriptionCount()==0,"modern keys never reach DLL sentinel");
        Check(!ui.ProcessKeyboardMessage(frame.window,WM_CHAR,0x4e2d,0) && observed.empty() && callbacks==original_callbacks,"modern character does not fabricate a game key or inject DLL");
        ui.ClearKeyboardHandlers();
        callbacks.clear();
        Check(!ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,'Q',0) && callbacks.empty(),"clear removes callbacks");
        Check(ui.BindKeyboardHandlers([](unsigned)->bool{throw std::runtime_error("keyboard callback failure");},{}),"bind throwing callback");
        bool threw{};
        try { (void)ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,'Q',0); }
        catch (const std::runtime_error& error) { threw=std::string(error.what())=="keyboard callback failure"; }
        Check(threw,"callback exception rethrown by host");
        bind();
        Check(ui.ProcessKeyboardMessage(frame.window,WM_KEYDOWN,'Q',0) && callbacks.size()==1 && observed.empty(),"rebind clears failure and stays ordinary");
        // Unbind during Escape down: its following up must not call the retired owner.
        Check(ui.BindKeyboardHandlers([&](unsigned){ui.ClearKeyboardHandlers();return true;},[&](unsigned){throw std::logic_error("retired up callback");return false;}),"bind self-retiring callback");
        Check(!ui.ProcessKeyboardMessage(frame.window,WM_KEYUP,VK_ESCAPE,0),"Escape up observes synchronous unbinding");
        ui.ClearKeyboardHandlers();
    }
    ui.Stop();
    Check(ui.LegacyKeyboardSubscriptionCount()==0,"stop clears subscription ownership");
    std::ofstream report(out/"receipt.json");
    report << R"({"status":"passed","hidden_window":true,"source_key_pairs":16,"original_callbacks":32,"synchronous":true,"escape_release_order":true,"legacy_connections_retired":true,"dll_sentinel_modern_events":0,"unicode_game_key_fabricated":false,"rebind_and_exception":true,"self_unbinding":true,"actual_gameplay":false,"all_ui_migrated":false})";
}
}
int main(int argc,char** argv) try {
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    Check(argc==4,"keyboard-view GAME_ROOT ASSETS OUTPUT");
    pal4::test::NativeDesktopObservation desktop;
    Run(argv[1],argv[2],std::filesystem::absolute(argv[3]));
    desktop.Check("keyboard component");return 0;
} catch(const std::exception& error) { std::cerr<<error.what()<<'\n';return 1; }
