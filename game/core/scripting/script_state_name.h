#pragma once
#include "core/scripting/script.h"
namespace pal4::portable {
inline const char* ScriptStateName(ScriptState state){
    switch(state){case ScriptState::idle:return "idle";case ScriptState::prepared:return "prepared";
    case ScriptState::suspended:return "suspended";case ScriptState::finished:return "finished";
    case ScriptState::failed:return "failed";}return "unknown";
}
}
