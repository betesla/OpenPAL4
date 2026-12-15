#include "rmlui_combat_session.h"
#include "rmlui_combat_activities.h"
#include "rmlui_player_views.h"
#include "core/combat/system_owner.h"
#include "core/scripting/native_script_event_router.h"
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
namespace {constexpr std::uint32_t frameToken=0x90000000u;}
RmlCombatSession::RmlCombatSession(RmlChapterUi& ui,RmlCombatPages& pages,
    portable::ChapterCombatSystemOwner& system,pal4::NativeScriptEventRouter& router,RmlCombatSessionServices services)
    :ui_(ui),pages_(pages),system_(system),router_(router),services_(std::move(services)) {
    for(const auto& page:services_.pages)if(!page)throw std::invalid_argument("Combat requires all live page input owners");
    if(!services_.visibility || !services_.inputActive || !services_.choiceVisible || !services_.key || !services_.createHint ||
       !services_.cleanupHint || !services_.unsubscribeConsole || !services_.endCombat || !services_.console ||
       !services_.syncPlayers || !services_.update || !services_.mainConsoleToken)
        throw std::invalid_argument("Combat requires complete live session services");
    if(bool(services_.publishStagedPages)!=bool(services_.retireStagedPages))
        throw std::invalid_argument("Combat staged page services require matching publication and retirement");
    bool activitiesBound=false;
    try {
        if(services_.activities){services_.activities->Bind(std::move(services_.activityKeys));activitiesBound=true;}
        for(unsigned i=0;i<4;++i)pages_.Bind(static_cast<RmlCombatPages::Page>(i),services_.pages[i]);
        ui_.BindCombatInput(this,{services_.inputActive,services_.choiceVisible,[this](auto key){return DispatchKey(key);},
            [this](float x,float y){pages_.PointerMove(x,y);},[this]{return pages_.PointerDown();},
            [this]{const auto handled=pages_.PointerUp();SyncActivities();return handled;},
            [this]{pages_.PointerCancel();},
            [this](float elapsed){
                services_.update(elapsed);SyncActivities();
                if(services_.quickView && services_.quickView->Presented())services_.quickView->Draw(elapsed);
                else pages_.Draw(elapsed);
            },
            [this]{return services_.selector_key && services_.selector_key(1u);},
            [this](float steps){return pages_.ScrollModal(steps);}});
    }catch(...){
        if(activitiesBound)services_.activities->Unbind();
        for(unsigned i=0;i<4;++i)try{pages_.Bind(static_cast<RmlCombatPages::Page>(i),{});}catch(...){}
        throw;
    }
}
RmlCombatSession::~RmlCombatSession(){try{Close();}catch(...){std::terminate();}}
void RmlCombatSession::SyncActivities(){
    if(!services_.activities)return;
    std::array<bool,4> visible{};
    for(unsigned i=0;i<visible.size();++i)
        visible[i]=pages_.View(static_cast<RmlCombatPages::Page>(i)).Presented();
    services_.activities->Sync(visible);
}
bool RmlCombatSession::DispatchKey(std::uint32_t key){
    if(services_.selector_key && services_.selector_key(key))return true;
    if(!services_.activities)return services_.key(key);
    SyncActivities();
    const auto handled=services_.activities->DispatchKey(key);
    SyncActivities();
    return handled;
}
void RmlCombatSession::PublishStagedPages(){
    if(closed_ || !services_.publishStagedPages)
        throw std::logic_error("Combat staged page lifecycle is unavailable");
    services_.publishStagedPages();
    SyncActivities();
}
void RmlCombatSession::RetireStagedPages(){
    if(closed_ || !services_.retireStagedPages)return;
    pages_.PointerCancel();
    if(services_.close_selector)services_.close_selector();
    services_.retireStagedPages();
    SyncActivities();
}
void RmlCombatSession::Close(){
    if(closed_)return;
    pages_.PointerCancel();
    if(services_.quickView)services_.quickView->SetPresented(false);
    for(unsigned i=4;i-->0;){const auto page=static_cast<RmlCombatPages::Page>(i);
        services_.visibility(page,false,0);pages_.SetVisible(page,false);pages_.Bind(page,{});}
    RetireStagedPages();
    ui_.UnbindCombatInput(this);
    if(services_.activities)services_.activities->Unbind();
    services_={};closed_=true;
}
std::uint32_t RmlCombatSession::ReadWord(std::uint32_t address){
    if(address==frameToken+36u)return services_.mainConsoleToken;return system_.ReadWord(address);
}
void RmlCombatSession::WriteWord(std::uint32_t address,std::uint32_t value){system_.WriteWord(address,value);}
std::uint8_t RmlCombatSession::ReadByte(std::uint32_t address){return system_.ReadByte(address);}
void RmlCombatSession::ProcessUiEvent(std::string_view name,std::uint32_t enabled,std::uint32_t parent){
    if(enabled>1)throw std::invalid_argument("invalid Combat UI visibility");
    using Page=RmlCombatPages::Page;Page page;
    if(name=="show_combat_main_ui")page=Page::main;
    else if(name=="show_combat_action_console")page=Page::action;
    else if(name=="show_combat_role_state")page=Page::role;
    else if(name=="show_combat_ending")page=Page::ending;
    else if(name=="show_quick_combat_result"){
        if(parent)throw std::invalid_argument("foreign Quick Combat result parent");
        // Retail dispatch has no result-frame handler. The actual reward page
        // opens later through show_combat_ending and combat_prize.
        (void)router_.Dispatch(name,enabled);
        return;
    }
    else if(name=="show_quick_combat"){
        if(parent || (enabled && !services_.quickView))throw std::logic_error("Quick Combat view is unavailable");
        if(services_.quickView)services_.quickView->SetPresented(enabled!=0);
        return;
    }
    else throw std::logic_error("Combat UI event is not bound: "+std::string(name));
    if(enabled && (page==Page::action || page==Page::role) && parent!=services_.mainConsoleToken)
        throw std::invalid_argument("foreign Combat console parent");
    services_.visibility(page,enabled!=0,parent);
    SyncActivities();
}
std::uint32_t RmlCombatSession::FindFrame(std::string_view name){
    if(name!="CombatMainWindow")throw std::invalid_argument("unknown Combat frame");
    return pages_.View(RmlCombatPages::Page::main).Presented()?frameToken:0;
}
std::uint32_t RmlCombatSession::CreateHintWindow(std::uint32_t v){return services_.createHint(v);}
void RmlCombatSession::CleanupHintWindow(std::uint32_t v){services_.cleanupHint(v);}
std::uint32_t RmlCombatSession::GetConsole(){return services_.console();}
void RmlCombatSession::UnsubscribeConsoleEvents(std::uint32_t v){services_.unsubscribeConsole(v);}
std::uint32_t RmlCombatSession::GetActorManager(){throw std::logic_error("use live Combat player writeback");}
void RmlCombatSession::DispatchActorEvent36(std::uint32_t){throw std::logic_error("use live Combat player writeback");}
void RmlCombatSession::SyncPlayers(){services_.syncPlayers();}
void RmlCombatSession::EndCombat(std::uint32_t v){if(v!=system_.Token())throw std::invalid_argument("foreign Combat system");services_.endCombat(v);}
std::uint32_t RmlCombatSession::DispatchScriptEvent(std::string_view name,std::uint32_t payload){return router_.Dispatch(name,payload);}
}
