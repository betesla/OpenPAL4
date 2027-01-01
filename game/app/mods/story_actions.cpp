#include "story_actions.h"
#include "story_nodes.h"
#include "story_action_roots.h"
#include "core/mods/story_actions.h"
#include "core/session/game_session.h"
#include "core/combat/handoff.h"
#include "dev_provider.h"
#include "p0_bridge.h"
#include <cstdlib>
#include <utility>

namespace pal4::mods {
using namespace portable;
using story::Operation;
using story::Result;
struct StoryActions::State {
    story::Actions catalog;
    StoryNodes nodes;
    story::Run run;
    story::ActionSink binding{catalog,run,contentRevision};
    std::uint64_t context{},before{};
    std::optional<CombatLineup> saved;
    PlayerRoster* players{};
    bool requested{},cancelRequested{};

    State(){
        for(const auto& [key,source]:SelectedContent("story/actions/"))
            catalog.add(source.package,key,story::Json::parse(source.text));
        if(!catalog.entries.empty())story::sink=&binding;
    }
    void restore()noexcept{
        // Teardown can happen after players has been cleared. Only move back
        // the selection if it still belongs to this exact roster.
        auto& selected=formation_detail::selection;
        if(saved && selected.owner==players){
            if(!saved->Temporary() && saved->guests.empty() && saved->limit==3 && !saved->enemy_hud)selected={};
            else selected.rules=std::move(*saved);
        }
        saved.reset();
        players=nullptr;
    }
    ~State(){
        if(story::sink==&binding)story::sink=nullptr;
        restore();
    }
    void testInput(ChapterHost& h){
        const auto* setting=std::getenv("PAL4_TEST_STORY_ACTION");
        if(!setting || cancelRequested)return;
        auto name=std::string_view(setting);
        const bool cancel=name.ends_with(":cancel");
        if(cancel)name.remove_suffix(7);
        for(const auto& action:catalog.entries)if(name==action.key){
            if(!requested){
                requested=true;
                const auto answer=InvokeUiAction(action.owner,action.start,1);
                h.trace<<"story test start="<<answer.value_or(0)<<std::endl;
            }else if(cancel && run.current()==&action && run.pending() && run.step().kind==Operation::wait &&
                     h.game->TopId()==context && h.game->WaitKind()==ScriptWaitKind::delay){
                cancelRequested=true;
                const auto answer=InvokeUiAction(action.owner,action.cancel,1);
                h.trace<<"story test cancel="<<answer.value_or(0)<<std::endl;
            }
            break;
        }
    }
    void finish(ChapterHost& h,Result result){
        const bool temporary=saved.has_value();
        restore();
        if(temporary)h.trace<<"story restored party="<<story::Json(h.players.CombatFormation().temporary_roles)
                            <<" limit="<<h.players.CombatFormation().limit<<std::endl;
        context=0;
        auto* action=run.current();
        const auto receipt=run.complete(run.pending(),result);
        if(!receipt)return;
        h.trace<<"story action="<<action->key<<" owner="<<action->owner
               <<" result="<<int(*receipt)<<std::endl;
        if(binding.revision!=contentRevision)return; // never notify a replacement guest
        try{
            const auto reply=story::Json::parse(DevRequest(story::Json{
                {"op","service.call"},{"api","story.actions"},{"owner",action->owner},
                {"handler",action->receipt},{"value",int(*receipt)}}.dump()));
            h.trace<<"story receipt="<<reply.at("result").get<int>()<<std::endl;
        }catch(const std::exception& e){
            // Current was retired before calling guest code: a callback fault
            // can never replay a battle, dialogue, or any preceding step.
            h.trace<<"story receipt rejected: "<<e.what()<<std::endl;
        }
    }
    void startBattle(ChapterHost& h,const story::Step& step){
        story::Require(h.combat_host && h.combat_scripts && h.combat_scripts->HandoffBound()
                       && h.combat_scripts->PendingMonsters().empty(),"combat service busy");
        before=h.application_states->LastCombatResult().sequence;
        // Isolated command buffer, real registered combat owner. A failed
        // world lookup must not leave monsters in the next base script call.
        ChapterCombatHandoff handoff(*h.combat_host);
        ChapterCombatScripts commands(h.trace);
        commands.BindHandoff(handoff);
        commands.Invoke({{},ScriptCall{92,h.game_globals[0],{step.monster,std::int32_t(1)}}});
        if(!step.party.empty()){
            saved=h.players.BattleLineup();
            players=&h.players;
            h.players.SetCombatFormation({std::uint32_t(step.party.size()),step.party,saved->enemy_hud});
        }
        commands.Invoke({{},ScriptCall{96,h.game_globals[0],{step.world}}});
        story::Require(h.application_states->CurrentStateId()==3u,"combat handoff refused");
        h.trace<<"story combat monster="<<step.monster<<" party="<<story::Json(step.party)<<std::endl;
    }
    void advance(ChapterHost& h,bool blocked){
        const auto* action=run.current();
        if(!action)return;
        if(binding.revision!=contentRevision)run.signal(catalog,action->owner,action->cancel,1);
        auto& stack=*h.game;
        const auto& step=run.step();
        const auto state=h.application_states->CurrentStateId();
        if(run.pending()){
            if(step.kind==Operation::battle){
                const auto last=h.application_states->LastCombatResult();
                if(last.sequence==before && state==3u)return;
                if(last.sequence==before && state==7u)return finish(h,Result::lost);
                story::Require(last.sequence==before+1 && state==1u && last.result<=2,
                               "missing or unrelated battle result");
                h.trace<<"story combat result="<<last.result<<" sequence="<<last.sequence<<std::endl;
                return finish(h,static_cast<Result>(last.result));
            }
            if(stack.TopId()!=context){
                story::Require(stack.HasActiveContext(context),"script context retired without completion");
                return;
            }
            if(stack.State()==ScriptState::finished){
                stack.PopFinished();
                stack.UnloadModule(action_roots::module(*action,step));
                return finish(h,Result::done);
            }
            story::Require(stack.State()!=ScriptState::failed,"script execution failed");
            // Only release our own timer. A dialogue still owns a real host
            // callback: drain that callback before accepting another action.
            if(run.cancelling() && step.kind==Operation::wait && stack.WaitKind()==ScriptWaitKind::delay){
                // This root contains exactly one giWait and no continuation.
                // Advance only its countdown; do not advance the world clock
                // or preempt the stack with a second, unmapped AS function.
                story::Require(stack.Tick(1.0e10,10000,ScriptRunMode::original_steps)==ScriptState::finished,
                               "timer did not retire");
                stack.PopFinished();
                stack.UnloadModule(action_roots::module(*action,step));
                return finish(h,Result::cancelled);
            }
            return;
        }
        if(run.cancelling())return finish(h,Result::cancelled);
        if(blocked || state!=1u || !h.controller.State().enabled || !h.game_effect ||
           stack.Depth()>1 || (stack.Depth() && stack.State()!=ScriptState::finished))return;
        const auto ticket=run.dispatch();
        h.trace<<"story dispatch="<<action->key<<" ticket="<<ticket<<" kind="<<int(step.kind)<<std::endl;
        if(step.kind==Operation::battle)return startBattle(h,step);
        if(stack.Depth())stack.PopFinished();
        const auto module=action_roots::module(*action,step);
        stack.Compile(module,"void step(){}");
        const auto id=stack.Push(module,"void step()",*h.game_effect);
        story::Require(id.has_value(),"script action refused");
        context=*id;
    }
};
StoryActions::StoryActions()=default;
StoryActions::~StoryActions()=default;
void StoryActions::BindNodes(ChapterHost& h,bool scriptedTest,const std::filesystem::path& root){
    if(!state_)state_=std::make_unique<State>();
    state_->nodes.tick(h,scriptedTest,root);
}
void StoryActions::Tick(ChapterHost& h,bool entryBusy,bool scriptedTest,const std::filesystem::path& root){
    if(!state_)state_=std::make_unique<State>();
    try{
        if(state_->nodes.tick(h,scriptedTest,root))return;
        if(state_->binding.revision!=contentRevision && !state_->run.current()){
            state_=std::make_unique<State>();
            if(state_->nodes.tick(h,scriptedTest,root))return;
        }
        if(scriptedTest && !state_->catalog.entries.empty())state_->testInput(h);
        state_->advance(h,entryBusy);
    }
    catch(const std::exception& e){
        h.trace<<"story action failed: "<<e.what()<<std::endl;
        if(state_->run.current())state_->finish(h,Result::error);
    }
}
}
