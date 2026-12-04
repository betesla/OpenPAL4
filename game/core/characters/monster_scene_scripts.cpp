#include "core/characters/monster_scene_scripts.h"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
bool Equal(std::string_view a,std::string_view b) {
    const auto lower=[](unsigned char c){return c>='A' && c<='Z'?c+('a'-'A'):c;};
    return a.size()==b.size() && std::equal(a.begin(),a.end(),b.begin(),[&](auto x,auto y){return lower(x)==lower(y);});
}
}
MonsterSceneScripts::MonsterSceneScripts(ScriptStack& stack,IScriptContextServices& services,
    ScriptStack::CancelExternalWait cancel_external)
    :stack_(stack),services_(services),cancel_external_(std::move(cancel_external)) {}
std::string MonsterSceneScripts::ModulePath(std::string_view world,std::string_view scene){
    if(world.empty()||scene.empty())throw std::invalid_argument("monster script requires world and scene");
    return "PAL4-script:["+std::string(world)+"_"+std::string(scene)+"]";
}
bool MonsterSceneScripts::Push(std::string_view world,std::string_view scene,std::string_view function,
    std::span<const std::uint8_t> bytes,std::function<std::string(std::string_view)> decoder) {
    if(world.empty() || scene.empty() || function.empty() || bytes.empty())
        throw std::invalid_argument("monster scene script requires world, scene, function and CSB");
    const auto module=ModulePath(world,scene)+"["+std::string(function)+"]";
    if(std::any_of(entries_.begin(),entries_.end(),[&](const auto& e){return Equal(e.module,module);}))return false;
    const auto declaration="void "+std::string(function)+"()";
    entries_.reserve(entries_.size()+1);
    Entry entry{0,module};
    stack_.LoadCsb(module,bytes,std::move(decoder));
    try {
        const auto id=stack_.PushPreempting(module,declaration,services_,cancel_external_);
        if(!id){stack_.UnloadModule(module);return false;}
        entry.id=*id;entries_.push_back(std::move(entry));
        return true;
    } catch(...) {stack_.UnloadModule(module);throw;}
}
bool MonsterSceneScripts::RetireFinished() {
    if(stack_.State()!=ScriptState::finished)return false;
    const auto id=stack_.TopId();
    const auto found=std::find_if(entries_.begin(),entries_.end(),[&](const auto& e){return e.id==id;});
    if(found==entries_.end())return false;
    const auto module=found->module;
    stack_.PopFinished();stack_.UnloadModule(module);entries_.erase(found);return true;
}
}
