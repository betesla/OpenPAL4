#pragma once
#include "test_q01_rest.h"
#include "core/scripting/story_choice.h"
#include <SDL.h>
#include <stdexcept>

namespace pal4::sdl_game {
// The existing NPC interaction driver sends Space only after its real target scan.
// This helper sends normal SDL keys to the two original modal owners.
class TestInnInput final {
public:
    explicit TestInnInput(int cost):cost_(cost){if(cost<0)throw std::invalid_argument("invalid inn charge");}
    template<class Key>
    void Tick(bool interacted,const portable::StoryChoiceView& view,int money,
              const portable::PlayerRoster& roster,bool field_ready,Key key){
        if(!interacted)return;
        switch(step_){
        case Step::inn:
            if(!view.visible || view.mode!=portable::StoryChoiceMode::inn)return;
            before_money_=money;before_=TestQ01Rest::Read(roster);
            if(before_money_<cost_)throw std::runtime_error("inn checkpoint cannot afford its charge");
            key(SDLK_RETURN);step_=Step::common;return;
        case Step::common:
            if(!view.visible || view.mode!=portable::StoryChoiceMode::common_select)return;
            if(view.inn_result!=1 || money!=before_money_)throw std::runtime_error("inn selection or pre-confirmation money mismatch");
            key(SDLK_RETURN);step_=Step::return_field;return;
        case Step::return_field:
            if(!field_ready || view.visible)return;
            after_=TestQ01Rest::Read(roster);
            if(money!=before_money_-cost_)throw std::runtime_error("inn charge mismatch");
            {bool any=false;for(const auto& v:after_)if(v.active){any=true;
                if(v.hp!=static_cast<int>(v.max_hp) || v.mp!=static_cast<int>(v.max_mp))
                    throw std::runtime_error("inn rest did not restore an active player");}
             if(!any)throw std::runtime_error("inn rest has no active player");}
            step_=Step::complete;return;
        case Step::complete:return;
        }
    }
    bool Complete()const noexcept{return step_==Step::complete;}
    int BeforeMoney()const noexcept{return before_money_;}
    const TestQ01Rest::Roster& Before()const noexcept{return before_;}
    const TestQ01Rest::Roster& After()const noexcept{return after_;}
private:
    enum class Step{inn,common,return_field,complete};
    Step step_{Step::inn};int cost_{},before_money_{};
    TestQ01Rest::Roster before_{},after_{};
};
}
