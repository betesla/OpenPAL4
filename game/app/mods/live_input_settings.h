#pragma once
#include "app/mods/dev_provider.h"
#include <nlohmann/json.hpp>
#include <SDL.h>
#include <stdexcept>

namespace pal4::mods::live_input {
using Json = nlohmann::json;
// Host-only write bridge. The signed resource's owner and setting key must be
// supplied by the host adapter, never a guest-supplied owner. Only actual user
// input edges may enter; queries, paint, preview and held-key repeats cannot.
inline Json write(const SDL_Event& event,const std::string& owner,const std::string& key,
                  const Json& value,const Json& expectedRevision){
    const bool edge=(event.type==SDL_KEYDOWN && !event.key.repeat) ||
        event.type==SDL_CONTROLLERBUTTONDOWN || event.type==SDL_FINGERUP ||
        (event.type==SDL_MOUSEBUTTONUP && event.button.button==SDL_BUTTON_LEFT && event.button.which!=SDL_TOUCH_MOUSEID);
    if(!edge)throw std::invalid_argument("Live settings require a real input edge");
    static thread_local bool active=false;
    if(active)throw std::logic_error("Nested live input transaction");
    struct Guard {bool& flag;explicit Guard(bool& value):flag(value){flag=true;}~Guard(){flag=false;}} guard(active);
    return Json::parse(DevRequest(Json{{"op","live.settings.write"},{"owner",owner},
        {"expectedRevision",expectedRevision},{"edits",{{key,value}}}}.dump()));
}
}
