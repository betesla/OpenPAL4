#pragma once
#include "core/mods/story_actions.h"
#include "core/scripting/script_stack.h"

namespace pal4::mods::action_roots {
// The gameplay stack executes only raw CSB or mapped roots in original_steps
// mode. Give each selected statement a private public identity, keeping its
// executable body in the same atomic root set as the chapter's other rules.
inline std::string module(const story::Action& action,const story::Step& step){
    return "@pal4/story/"+action.key+"/"+std::to_string(&step-action.steps.data());
}
inline portable::ScriptRootRule rule(const story::Action& action,const story::Step& step){
    auto script=step.script();
    constexpr std::string_view prefix="void step(){";
    const std::string_view suffix=step.kind==story::Operation::wait?"} void stop(){}":"}";
    story::Require(script.starts_with(prefix) && script.ends_with(suffix),"unexpected statement shape");
    return {module(action,step),"void step()",script.substr(prefix.size(),script.size()-prefix.size()-suffix.size())};
}
}
