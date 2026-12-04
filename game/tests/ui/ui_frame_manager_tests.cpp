#include "ui_frame_manager.h"
#include "ui/session/ui_event_tree.h"
#include "combat_role_click.h"
#include "core/combat/combat_console.h"
#include <stdexcept>
#include <vector>
namespace {
void Check(bool v){if(!v)throw std::runtime_error("UI frame manager contract failed");}
struct Services final:ChapterUiInputServices {
    unsigned screenshot{},close{},mode{};bool movie{};
    std::uint32_t CurrentModeObject()override{return mode?1:0;}
    std::uint32_t QueryMode(std::uint32_t)override{return mode;}
    std::uint32_t BinkPlayer()override{return 100;}
    bool BinkIsPlaying(std::uint32_t p)override{Check(p==104);return movie;}
    void CloseVideo(std::uint32_t p)override{Check(p==100);++close;movie=false;}
    void CaptureScreenshot()override{++screenshot;}
    bool IsTimerFrameVisible(std::uint32_t)override{return false;}
    void DispatchTimerEvent(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected timer shortcut");}
    std::uint32_t FindFrame(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected frame");}
    std::uint32_t CreateDocument()override{throw std::logic_error("unexpected document");}
    std::uint32_t FindAttribute(std::uint32_t,std::string_view)override{throw std::logic_error("unexpected attribute");}
    void SetAttributeInt(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected attribute");}
    void AddAttributeInt(std::uint32_t,std::string_view,std::uint32_t)override{throw std::logic_error("unexpected attribute");}
    void ChangeGameState(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected state");}
    void DestroyDocument(std::uint32_t)override{throw std::logic_error("unexpected document");}
};
struct MainInput final:pal4::ICombatConsoleEventRuntime,pal4::ICombatConsoleResultRuntime {
    ChapterUiFrameManager& manager;std::vector<int>& calls;
    MainInput(ChapterUiFrameManager& m,std::vector<int>& c):manager(m),calls(c){}
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(a==0x1000+216)return 0x2000;
        if(a==0x1000+268)return 42;
        if(a==0x1000+272)return 7;
        return manager.Memory().ReadDword(a);
    }
    void WriteWord(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected write");}
    void SetVisible(std::uint32_t,bool)override{throw std::logic_error("unexpected visibility");}
    std::uint32_t ActorFromEvent(std::uint32_t)override{throw std::logic_error("unexpected actor event");}
    std::uint32_t CombatSystem()override{return 1;}
    bool IsVisible(std::uint32_t w,bool)override{Check(w==0x2000);return true;}
    std::uint32_t ActorManager()override{throw std::logic_error("unexpected actor manager");}
    std::uint32_t CreateCombatAction(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected action");}
    void RegisterCombatAction(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected action");}
    std::uint32_t CompleteCombatResult(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected result");}
    std::uint8_t DispatchSelectJoinAttack(std::uint32_t a,std::uint32_t v,std::uint32_t mode)override{Check(a==42&&v==7&&mode==1);calls.push_back(1);return 1;}
    void DispatchInputEvent(std::string_view,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected event");}
    void DispatchActorEvent(std::string_view,std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected event");}
    pal4::ICombatConsoleResultRuntime& ResultRuntime()override{return *this;}
    std::unique_ptr<pal4::ICombatConsoleActorIterator> RoleActors()override{throw std::logic_error("unexpected iterator");}
    void StartCombat(std::uint32_t)override{throw std::logic_error("unexpected cancel");}
    void ConfirmCombat(std::uint32_t c)override{Check(c==1);calls.push_back(2);}
    std::uint32_t CurrentTarget(std::uint32_t)override{throw std::logic_error("unexpected target");}
    std::unique_ptr<pal4::ICombatConsoleActorIterator> TargetCandidates(std::uint32_t)override{throw std::logic_error("unexpected iterator");}
    bool IsValidTarget(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected target");}
    std::int32_t ActorOrder(std::uint32_t)override{throw std::logic_error("unexpected target");}
    void SelectTarget(std::uint32_t,std::uint32_t)override{throw std::logic_error("unexpected target");}
};
}
int main(){
    Services services;ChapterUiFrameManager ui(services);std::vector<unsigned> calls;
    Check(ui.Memory().ReadDword(ui.Address()+416)==ui.Timer().Address());
    unsigned role_clicks{};
    ui.Events().Register("switch_combat_event_output",[&](const auto& payload){Check(payload[0]==0u && payload[1]==0u);++role_clicks;return std::uint8_t{1};});
    Check(DispatchChapterCombatRoleClick(ui)==1u && role_clicks==1u);
    Check(ui.Events().Remove("switch_combat_event_output"));
    Check(!ui.Enabled());ui.SetEnabled(true);Check(ui.Memory().ReadByte(ui.Address()+545)==1);
    auto handler=[&](unsigned id){ChapterUiFrameManager::Handler h;
        h.on_push=[&,id]{calls.push_back(id*10+1);return id;};h.on_resume=[&,id]{calls.push_back(id*10+2);return id;};
        h.on_update=[&,id]{calls.push_back(id*10+3);return id;};
        h.key=[&,id](auto event){calls.push_back(id*100+ui.Memory().ReadDword(event+16));return std::uint8_t{1};};
        h.contains_top=[](auto){return std::uint8_t{0};};h.contains=[](auto){return std::uint8_t{0};};return h;};
    const auto main=ui.Register(handler(1)),action=ui.Register(handler(2));
    Check(ui.Push(main)==1);Check(ui.Active()==main&&ui.DispatchKey(28)&&calls.back()==128);
    Check(ui.Push(action)==2);Check(ui.Active()==action&&ui.DispatchKey(28)&&calls.back()==228);
    calls.clear();(void)ui.NotifyActiveHandlers();Check(calls==std::vector<unsigned>({13,23}));
    Check(ui.Remove(action)==1);Check(ui.Active()==main&&calls.back()==12);
    ui.Push(action);ui.Remove(main);Check(ui.Active()==0);ui.Unregister(action);ui.Unregister(main);
    auto releaseHandler=[&](unsigned id){auto h=handler(id);
        h.key=[&,id](auto e){Check(ui.Memory().ReadDword(e+16)==3);calls.push_back(id*100);return std::uint8_t{0};};
        h.contains_top=[&,id](auto e){Check(ui.Memory().ReadDword(e+16)==3);calls.push_back(id*10+4);return std::uint8_t{0};};
        h.contains=[&,id](auto e){Check(ui.Memory().ReadDword(e+16)==3);calls.push_back(id*10+8);return std::uint8_t(id==1);};return h;};
    const auto parent=ui.Register(releaseHandler(1)),child=ui.Register(releaseHandler(2));ui.Push(parent);ui.Push(child);
    calls.clear();Check(!ui.DispatchKey(3));Check(calls==std::vector<unsigned>({200}));
    calls.clear();Check(ui.DispatchKeyUp(3));Check(calls==std::vector<unsigned>({24,28,18}));
    ui.Remove(parent);ui.Unregister(child);ui.Unregister(parent);
    std::vector<int> order;MainInput input(ui,order);auto combat=handler(3);
    combat.key=[&](auto e){return std::uint8_t(pal4::CombatConsoleWindow::ProcessCombatEvent(0x1000,e,input));};
    const auto combatId=ui.Register(std::move(combat));ui.Push(combatId);
    Check(ui.DispatchKey(28)&&order==std::vector<int>({1,2}));ui.Remove(combatId);ui.Unregister(combatId);
    unsigned fired{};ui.Timer().Schedule("test",0.1f,[&]{++fired;});ui.SetEnabled(false);ui.Advance(.2f);Check(fired==1);
    Check(!ui.DispatchKey(66)&&services.screenshot==1);services.movie=true;Check(!ui.DispatchKey(1)&&services.close==1);
}
