#include "rmlui_combat_ending_session.h"
#include "rmlui_combat_ending_input.h"
#include "rmlui_combat_pages.h"
#include "../../app/combat/ending_presentation.h"
#include "../../app/combat/ending_tasks.h"
#include "core/combat/combat_system_ui.h"
#include "core/combat/battle_end.h"
#include "core/combat/growth.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_task_queue.h"
#include <cmath>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
struct RmlCombatEndingSession::Impl {
    RmlCombatEndingSessionInputs in;
    pal4::portable::CombatTaskQueue ending;
    std::unique_ptr<pal4::portable::ChapterCombatGrowth> growth;
    std::unique_ptr<RmlCombatEndingInput> input;
    std::unique_ptr<RmlCombatEndingWindow> window;
    std::unique_ptr<ChapterCombatEndingLevelUp> level;
    std::unique_ptr<ChapterCombatEndingTasks> tasks;
    std::unique_ptr<ChapterCombatEndingSequence> sequence;
    std::unique_ptr<ChapterCombatEndingPresentation> presentation;
    std::unique_ptr<pal4::portable::ChapterCombatBattleEnd> battle_end;
    bool domain_bound{},presentation_bound{},closed{},ticking{};
    void RequestEnd(std::uint32_t value){input->RequestEnd(value);}
    explicit Impl(RmlCombatEndingSessionInputs value)
        :in(std::move(value)),ending(in.start.Registry(),in.skills){
        if(!in.focus_actor || !in.score_visual || !in.rank_visual || !in.defeat_visual ||
           !in.battle.Uses(in.start.Registry(),in.skills))throw std::invalid_argument("Ending session requires actual battle, visuals and focus owners");
        try{
            growth=std::make_unique<pal4::portable::ChapterCombatGrowth>(in.start,in.execution,in.database,in.upgrades,in.focus_actor);
            const auto page=RmlCombatPages::Page::ending;
            input=std::make_unique<RmlCombatEndingInput>(in.pages.View(page),in.system,RmlCombatEndingInputServices{
                [this]{return window->PresentationWord(716u);},
                [this]{sequence->ShowResult();},
                [this]{sequence->HideResult();},
                [this](std::uint32_t result){window->WritePresentationWord(436u,result);}});
            if(in.windowServices.setResult || in.windowServices.processPrize)
                throw std::invalid_argument("Ending session owns result and prize dispatch");
            in.windowServices.setResult=[this](auto value){input->SetResult(value);};
            in.windowServices.processPrize=[this](auto payload){
                if(!presentation)throw std::logic_error("Ending presentation unavailable");
                presentation->ProcessPrize(payload);
            };
            window=std::make_unique<RmlCombatEndingWindow>(in.pages,in.pages.RetainView(page),std::move(in.reader),
                in.players,in.ui,in.activities,ending,in.sound,in.router,std::move(in.windowServices));
            level=std::make_unique<ChapterCombatEndingLevelUp>(*window,std::move(in.levelHints),in.start,in.system,
                in.battle,in.sound,in.database,std::move(in.level_actions));
            ChapterCombatEndingTaskServices services{
                [this]{in.score_visual();},
                [this](std::uint32_t child){in.rank_visual(child,*tasks,*window);},
                [this](std::uint32_t row,std::int32_t value,std::uint32_t actor,std::uint32_t hint,std::uint32_t record){level->HandleLevelUp(row,value,actor,hint,record);},
                [this](std::uint32_t result){RequestEnd(result);}};
            tasks=std::make_unique<ChapterCombatEndingTasks>(*window,in.start,in.system,in.sound,in.upgrades,std::move(services));
            ending.BindDomain(*tasks);domain_bound=true;
            sequence=std::make_unique<ChapterCombatEndingSequence>(*window,*tasks,ending,in.battle,in.start,in.system,in.upgrades,in.actor_services,*level);
            presentation=std::make_unique<ChapterCombatEndingPresentation>(in.ui,in.system,in.start,in.database,in.equipment_catalog,[this]{sequence->RequestStart();});
            presentation->BindWindow(*window);presentation_bound=true;
            pal4::portable::ChapterCombatBattleEndInputs end{
                in.system,in.stats,in.start,in.skills,in.execution,in.formulas,in.game,in.inventory,in.players,in.equipment,
                in.equipment_catalog,in.database,in.upgrades,*growth,in.timers,in.router,in.ui,
                [this](const pal4::portable::ChapterCombatReport& report){presentation->Show(report);},in.defeat_visual,
                [this](std::uint32_t value){RequestEnd(value);}};
            battle_end=std::make_unique<pal4::portable::ChapterCombatBattleEnd>(std::move(end));
        }catch(...){Close();throw;}
    }
    void Tick(float elapsed){
        if(closed || ticking || !std::isfinite(elapsed) || elapsed<0.f)throw std::logic_error("Ending session tick unavailable");
        if(!window->Visible())return;
        if(in.battle.IsDispatching())throw std::logic_error("Ending session tick during battle dispatch");
        ticking=true;struct Guard{bool& value;~Guard(){value=false;}} guard{ticking};
        sequence->StartPending();ending.Update(elapsed);
    }
    void Close(){
        if(closed)return;
        if(ticking || ending.IsDispatching() || in.battle.IsDispatching())throw std::logic_error("Ending session is dispatching");
        if(battle_end)battle_end->Close();
        if(window && window->Visible())window->SetVisible(false);
        ending.Clear();
        if(sequence)sequence->Close();
        if(domain_bound){ending.UnbindDomain(*tasks);domain_bound=false;}
        if(tasks)tasks->Close();
        if(presentation_bound){presentation->UnbindWindow();presentation_bound=false;}
        if(window)window->Close();
        if(input)input->Close();
        closed=true;
    }
    ~Impl(){try{Close();}catch(...){std::terminate();}}
};
RmlCombatEndingSession::RmlCombatEndingSession(RmlCombatEndingSessionInputs in):impl_(std::make_unique<Impl>(std::move(in))){}
RmlCombatEndingSession::~RmlCombatEndingSession()=default;
void RmlCombatEndingSession::Tick(float elapsed){impl_->Tick(elapsed);}
void RmlCombatEndingSession::SetVisible(bool visible){
    if(impl_->closed)throw std::logic_error("Combat Ending session is closed");
    impl_->window->SetVisible(visible);
}
bool RmlCombatEndingSession::Key(std::uint32_t key){return impl_->input->Key(key);}
bool RmlCombatEndingSession::Pointer(const portable::ControlPointerEvent& event){return impl_->input->Pointer(event);}
std::optional<std::uint32_t> RmlCombatEndingSession::ResultStep()const{if(impl_->closed || !impl_->window->Visible())return std::nullopt;return impl_->window->PresentationWord(716u);}
std::optional<std::uint32_t> RmlCombatEndingSession::TakeEndRequest(){if(impl_->ticking || impl_->ending.IsDispatching() || impl_->in.battle.IsDispatching())throw std::logic_error("Ending end request during dispatch");return impl_->input->TakeEndRequest();}
void RmlCombatEndingSession::Close(){impl_->Close();}
}
