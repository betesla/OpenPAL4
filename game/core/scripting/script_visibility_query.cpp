#include "core/scripting/script_visibility_query.h"
#include "core/scripting/script_monster_visibility.h"

namespace pal4 {

namespace {

template<class Runtime>
std::uint32_t ResolveName(std::uint32_t payload, Runtime& runtime) {
    const auto name = runtime.ReadWord(payload + 4u);
    return name == 0u ? runtime.EmptyStringAddress() : name;
}

template<class Runtime>
bool MonsterActive(std::uint32_t payload, Runtime& runtime) {
    const auto name = ResolveName(payload, runtime);
    const auto monster = runtime.FindMonster(runtime.MonsterManager(), name);
    return monster != 0u && runtime.ReadWord(monster + 0x1f0u) != 0u;
}

}  // namespace

bool ScriptVisibilityQuery::Object(
    std::uint32_t name_payload, IScriptVisibilityQueryRuntime& runtime) {
    const auto name = ResolveName(name_payload, runtime);
    const auto object = runtime.FindObject(runtime.ObjectManager(), name);
    return object != 0u && runtime.ReadWord(object + 0x184u) != 0u;
}

bool ScriptVisibilityQuery::Monster(
    std::uint32_t name_payload, IScriptVisibilityQueryRuntime& runtime) {
    return MonsterActive(name_payload, runtime);
}

bool ScriptVisibilityQuery::Monster(
    std::uint32_t name_payload, IScriptMonsterVisibilityRuntime& runtime) {
    return MonsterActive(name_payload, runtime);
}

}  // namespace pal4
