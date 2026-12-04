#include "core/combat/request_config.h"
#include <tinyxml.h>
#include <stdexcept>
#include <tuple>
#include <vector>

using namespace pal4::portable;
namespace { void Check(bool v) { if (!v) throw std::runtime_error("Combat config contract"); } }
int main() {
    ChapterCombatRuntime* runtime{};
    ChapterCombatRuntime host([] { return std::optional<std::int32_t>{1}; },
        [](std::string_view s) { return std::string(s); }, [](std::uint32_t) {},
        [&](std::uint32_t, std::uint32_t handle) { runtime->AssignRequest(handle); });
    runtime = &host;
    TiXmlElement root("CombatParam"); root.SetAttribute("CombatScene", "combatWorld");
    root.SetAttribute("CombatArea", "M01"); root.SetAttribute("StartType", 1);
    for (int id : {11, 12, 13}) {
        auto* child = new TiXmlElement("CbMonster");
        child->SetAttribute("MonsterId", id); child->SetAttribute("CombatPosition", 2);
        child->SetAttribute("MonsterAbState", id - 10); root.LinkEndChild(child);
    }
    host.DispatchCombat(3, root);
    ChapterCombatRequestConfig config(host);
    const auto handle = host.AssignedRequest();
    Check(config.ChildCount(handle) == 3);
    Check(config.FindAttributeString(handle, "CombatArea") == "M01");
    Check(!config.FindAttributeString(handle, "missing"));
    Check(config.GetConfigInt(handle, "StartType", 0) == 1);
    Check(config.GetConfigInt(handle, "missing", 17) == 17);
    std::vector<std::tuple<int, unsigned, int>> calls;
    config.CreateMonsters(handle, 3, [&](int id, unsigned pos, int state) {
        calls.emplace_back(id, pos, state);
    });
    Check((calls == std::vector<std::tuple<int, unsigned, int>>{
        {11, 2, 1}, {12, 6, 2}, {13, 6, 3}}));
}
