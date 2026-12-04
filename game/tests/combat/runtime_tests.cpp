#include "core/combat/runtime.h"
#include <tinyxml.h>
#include <stdexcept>
#include <string>

using namespace pal4::portable;
namespace {
void Check(bool value) { if (!value) throw std::runtime_error("Chapter Combat runtime contract"); }
}
int main() {
    ChapterCombatRuntime* runtime{};
    std::uint32_t temporary{}, property{};
    bool assign = true, fail = false;
    ChapterCombatRuntime host(
        [] { return std::optional<std::int32_t>{1}; },
        [](std::string_view value) { return std::string(value); },
        [&](std::uint32_t value) { property = value; },
        [&](std::uint32_t state, std::uint32_t handle) {
            Check(state == 3 && runtime->Resolve(handle).FirstChildElement("CbMonster"));
            temporary = handle;
            if (assign) runtime->AssignRequest(handle);
            if (fail) throw std::runtime_error("entry failure");
        });
    runtime = &host;
    Check(host.CurrentStateId() == 1 && host.ResolveArenaPath("M01") == "M01");
    host.SetCombatProperty110(4); Check(property == 4);
    TiXmlElement request("CombatParam");
    request.LinkEndChild(new TiXmlElement("CbMonster"));
    host.DispatchCombat(3, request);
    auto assigned = host.AssignedRequest();
    Check(assigned && assigned != temporary && host.Resolve(assigned).FirstChildElement("CbMonster"));
    bool rejected = false;
    try { (void)host.Resolve(temporary); } catch (const std::out_of_range&) { rejected = true; }
    Check(rejected);
    host.ClearAssignedRequest();
    assign = false; rejected = false;
    try { host.DispatchCombat(3, request); } catch (const std::logic_error&) { rejected = true; }
    Check(rejected && !host.AssignedRequest());
    assign = true; fail = true; rejected = false;
    try { host.DispatchCombat(3, request); } catch (const std::runtime_error&) { rejected = true; }
    Check(rejected && host.AssignedRequest());
    host.ClearAssignedRequest();
}
