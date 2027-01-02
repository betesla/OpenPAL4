#include "core/session/state_registry.h"
#include "core/effects/frame_deferred.h"
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Host final:IChapterStateHost {
    bool ready{true};std::vector<std::string> calls;
    std::string_view expected_from{"PALIV_SCENE"},expected_to{"PALIV_SYSTEM"};
    void RegisterStateLabelCleanup(std::uint32_t callback) override{Check(callback==0x5b67a0u,"label cleanup");calls.push_back("labels");}
    void SetDefaultCursor() override{calls.push_back("cursor");}
    void LogStateExchange(std::string_view from,std::string_view to,std::uint32_t line) override{
        Check(from==expected_from && to==expected_to && line==0x1a1,"exchange data");calls.push_back("log");
    }
    std::uint32_t TimeGetTime() override{calls.push_back("clock");return 123;}
    void WriteGameStateWord(std::uint32_t offset,std::uint32_t value) override{
        Check((offset==0x574 || offset==0x56c) && value==123,"time fields");calls.push_back("time");
    }
    void ValidateCombatServices() const override{if(!ready)throw std::logic_error("Combat services missing");}
    void ValidateCombatCleanup() const override{if(!ready)throw std::logic_error("Combat cleanup incomplete");}
};
struct State final:IChapterState {
    std::uint32_t id;ChapterStateRegistry* registry{};std::vector<std::string>& calls;
    bool defer_frame{},fail_frame{};
    bool switch_on_update{},reenter_on_update{},entered{},fail_entry{},throw_entry{},throw_leave{},reject_render_reentry{},reject_entry_reentry{},require_leave{};
    State(std::uint32_t value,std::vector<std::string>& trace):id(value),calls(trace){}
    std::uint32_t Id() const noexcept override{return id;}
    bool Enter(std::uint32_t,std::uint32_t) override{calls.push_back("enter"+std::to_string(id));if(reject_entry_reentry){bool rejected=false;try{(void)registry->Transition(2,0);}catch(const std::logic_error&){rejected=true;}Check(rejected,"nested Entry transition accepted");}if(throw_entry)throw std::runtime_error("Entry failure");if(fail_entry)return false;entered=true;return true;}
    void Leave(std::uint32_t) override{Check(entered,"Leave without Entry");calls.push_back("leave"+std::to_string(id));if(throw_leave)throw std::runtime_error("Leave failure");entered=false;}
    std::uint32_t Update(float) override{calls.push_back("update"+std::to_string(id));if(switch_on_update)Check(registry->Transition(2,77),"synchronous transition failed");if(reenter_on_update)Check(registry->Transition(id,77),"same-state transition failed");return 42;}
    void Render(std::uint32_t) override{
        if(defer_frame)throw FrameDeferred{};
        if(fail_frame)throw std::runtime_error("render failed");
        calls.push_back("render"+std::to_string(id));if(reject_render_reentry){bool rejected=false;try{(void)registry->Transition(1,0);}catch(const std::logic_error&){rejected=true;}Check(rejected,"render transition reentry accepted");}}
    bool NeedsLeave() const noexcept override{return entered;}
    bool CanRetire() const noexcept override{return !require_leave || !entered;}
};
}
int main(){try{
    Host host;ChapterStateRegistry registry(host);
    auto scene=std::make_shared<State>(1,host.calls),system=std::make_shared<State>(2,host.calls);
    const auto scene_generation=registry.Register(scene),system_generation=registry.Register(system);
    Check(scene_generation && system_generation>scene_generation && registry.IsRegistered(1,scene_generation),"registration generation");
    bool rejected=false;try{(void)registry.Register(std::make_shared<State>(1,host.calls));}catch(const std::logic_error&){rejected=true;}
    Check(rejected && registry.IsRegistered(1,scene_generation),"duplicate registration");
    Check(!registry.Transition(8,0) && !registry.CurrentStateId(),"missing target changed state");
    scene->registry=&registry;scene->reject_entry_reentry=true;
    Check(registry.Transition(1,9) && registry.CurrentStateId()==1,"scene transition");
    scene->defer_frame=true;
    for(unsigned frame=1;frame<=2;++frame){
        Check(registry.UpdateFrame(.017f).render,"scene not ready for render");
        bool deferred=false;
        try{registry.Render(frame);}catch(const FrameDeferred&){deferred=true;}
        Check(deferred && !registry.Faulted() && scene->entered,"deferred display faulted scene");
    }
    scene->defer_frame=false;
    Check(registry.UpdateFrame(.017f).render,"scene did not resume");
    registry.Render(3);
    Check(host.calls.back()=="render1","resumed scene not rendered");
    scene->switch_on_update=true;
    const auto* scene_identity=registry.CurrentStateIdentity();
    const auto transition=registry.UpdateFrame(.1f);
    Check(transition.result==42 && !transition.render && registry.CurrentStateId()==2 &&
          registry.CurrentStateIdentity()!=scene_identity,"switch frame must not render the new state");
    Check(!scene->entered && system->entered,"state lifecycle not transferred");
    system->registry=&registry;system->reject_render_reentry=true;
    const auto next=registry.UpdateFrame(.2f);
    Check(next.result==42 && next.render,"new state update must precede its first render");
    registry.Render(11);
    Check(host.calls.back()=="render2" && host.calls[host.calls.size()-2]=="update2","new state render order");
    system->reenter_on_update=true;
    host.expected_from="PALIV_SYSTEM";
    const auto* system_identity=registry.CurrentStateIdentity();
    const auto reentered=registry.UpdateFrame(.3f);
    Check(reentered.render && registry.CurrentStateIdentity()==system_identity,"same object reentry changed frame identity");
    system->reenter_on_update=false;
    host.expected_from="PALIV_SCENE";
    auto combat=std::make_shared<ChapterCombatState>(registry,host);
    const auto generation=registry.Register(combat);
    auto foreign=std::make_shared<ChapterCombatState>(registry,host);
    rejected=false;try{foreign->Prepare(generation);}catch(const std::logic_error&){rejected=true;}
    Check(rejected,"foreign Combat owner accepted");
    combat->Prepare(generation);host.ready=false;rejected=false;
    try{combat->ValidateRegisteredCombatOwner(generation,3);}catch(const std::logic_error&){rejected=true;}
    Check(rejected,"missing Combat services accepted");host.ready=true;
    Check(combat->IsRegisteredCombatOwner(generation,3),"Combat registration missing");
    registry.Shutdown();Check(!combat->IsRegisteredCombatOwner(generation,3),"Combat remained registered");
    combat->Unbind();
    Host failed_host;ChapterStateRegistry failed(failed_host);
    auto old=std::make_shared<State>(1,failed_host.calls),target=std::make_shared<State>(2,failed_host.calls);
    (void)failed.Register(old);(void)failed.Register(target);Check(failed.Transition(1,0),"old Entry");
    target->fail_entry=true;Check(!failed.Transition(2,0),"failed Entry accepted");
    rejected=false;try{(void)failed.Update(.1f);}catch(const std::logic_error&){rejected=true;}
    Check(rejected && !old->entered,"failed transition allowed stale state update");
    failed.LeaveFaulted(2);failed.Shutdown();
    Host render_host;ChapterStateRegistry render_registry(render_host);
    auto bad_render=std::make_shared<State>(1,render_host.calls);
    (void)render_registry.Register(bad_render);Check(render_registry.Transition(1,0),"render fixture Entry");
    bad_render->fail_frame=true;rejected=false;
    try{render_registry.Render(1);}catch(const std::runtime_error&){rejected=true;}
    Check(rejected && render_registry.Faulted(),"real render failure did not fault registry");
    render_registry.LeaveFaulted(2);render_registry.Shutdown();
    Host throwing_host;ChapterStateRegistry throwing(throwing_host);
    auto first=std::make_shared<State>(1,throwing_host.calls),broken=std::make_shared<State>(2,throwing_host.calls);
    (void)throwing.Register(first);(void)throwing.Register(broken);Check(throwing.Transition(1,0),"throwing fixture Entry");
    broken->throw_entry=true;rejected=false;try{(void)throwing.Transition(2,0);}catch(const std::runtime_error&){rejected=true;}
    Check(rejected && !first->entered,"throwing target did not leave old owner");
    throwing.LeaveFaulted(2);throwing.Shutdown();
    Host leave_host;ChapterStateRegistry leave_registry(leave_host);
    auto leaving=std::make_shared<State>(1,leave_host.calls),destination=std::make_shared<State>(2,leave_host.calls);
    (void)leave_registry.Register(leaving);(void)leave_registry.Register(destination);Check(leave_registry.Transition(1,0),"leave fixture Entry");
    leaving->throw_leave=true;rejected=false;try{(void)leave_registry.Transition(2,0);}catch(const std::runtime_error&){rejected=true;}
    Check(rejected && leaving->entered,"failed Leave lost active owner");
    rejected=false;try{leave_registry.LeaveFaulted(2);}catch(const std::runtime_error&){rejected=true;}
    Check(rejected && leaving->entered,"failed cleanup lost owner");
    leaving->throw_leave=false;leave_registry.LeaveFaulted(2);Check(!leaving->entered,"faulted Leave retry failed");leave_registry.Shutdown();
    Host logo_host;
    ChapterStateRegistry logo_registry(logo_host);
    auto game_over=std::make_shared<State>(7u,logo_host.calls);
    auto logo=std::make_shared<State>(0u,logo_host.calls);
    game_over->require_leave=logo->require_leave=true;
    (void)logo_registry.Register(game_over);
    const auto logo_generation=logo_registry.Register(logo);
    Check(logo_registry.Transition(7u,0u),"GameOver Entry");
    rejected=false;try{(void)logo_registry.TransferLogoForShutdown(*logo);}catch(const std::logic_error&){rejected=true;}
    Check(rejected && game_over->entered,"transfer accepted inactive Logo");
    logo_host.expected_from="PALIV_GAME_OVER";logo_host.expected_to="PALIV_LOGO";
    Check(logo_registry.Transition(0u,0u) && !game_over->entered && logo->entered,"GameOver to Logo transition");
    auto app_logo=logo_registry.TransferLogoForShutdown(*logo);
    Check(app_logo==logo && logo->entered && !logo_registry.CurrentStateId() &&
          !logo_registry.IsRegistered(0u,logo_generation),"transfer must retain the active Logo and close the old registry");
    rejected=false;try{(void)logo_registry.Update(.1f);}catch(const std::logic_error&){rejected=true;}
    Check(rejected && app_logo->Update(.1f)==42,"only transferred owner can dispatch Logo");
    app_logo->Render(11u);
    app_logo->Leave(1u);
    Check(logo->CanRetire() && logo_host.calls.back()=="leave0","application must perform the sole Logo Leave");
    logo_registry.Shutdown();
    std::cout<<"PALGameIV state registry and synchronous transition passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
