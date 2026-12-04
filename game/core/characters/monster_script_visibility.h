#pragma once
#include <string_view>
#include <iosfwd>
namespace pal4::portable {
class MonsterSceneRuntime;
class MonsterSceneLifecycle;
// Script adapter over the active-arena actor, AMF, component and lifecycle owners.
// Missing names stay no-op; unbound resources reject explicitly.
bool SetMonsterScriptHide(MonsterSceneRuntime&,MonsterSceneLifecycle&,std::string_view,bool);
void WriteMonsterSceneState(MonsterSceneRuntime&,MonsterSceneLifecycle&,std::ostream&);
}
