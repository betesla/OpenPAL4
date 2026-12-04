#include "core/combat/handoff.h"
#include "core/combat/game_combat_handoff.h"
#include "core/characters/monster_behavior_manager.h"
#include <tinyxml.h>
#include <stdexcept>
#include <string>

using namespace pal4::portable;
namespace {
void Check(bool ok) { if (!ok) throw std::runtime_error("combat handoff contract"); }
struct Host final : IChapterCombatHost {
    std::uint32_t count{}; bool fail{}; unsigned dispatches{};
    std::optional<std::int32_t> CurrentStateId() override { return 1; }
    std::string ResolveArenaPath(std::string_view arena) override { Check(arena=="M01"); return "M01"; }
    void SetCombatProperty110(std::uint32_t value) override { count=value; }
    void DispatchCombat(std::uint32_t state, const TiXmlElement& root) override {
        Check(state==3 && std::string(root.Value())=="CombatParam");
        Check(std::string(root.Attribute("CombatScene"))=="combatWorld");
        Check(std::string(root.Attribute("CombatArea"))=="M01");
        int value{}; Check(root.QueryIntAttribute("StartType",&value)==TIXML_SUCCESS && value==1);
        auto* monster=root.FirstChildElement("CbMonster"); Check(monster);
        Check(monster->QueryIntAttribute("MonsterId",&value)==TIXML_SUCCESS && value==123);
        Check(monster->QueryIntAttribute("CombatPosition",&value)==TIXML_SUCCESS && value==4);
        Check(monster->QueryIntAttribute("MonsterAbState",&value)==TIXML_SUCCESS && value==1);
        Check(!monster->NextSiblingElement()); ++dispatches;
        if (fail) throw std::runtime_error("entry failed");
    }
};
struct SharedAdapter final : pal4::IGameCombatHandoffRuntime {
    ChapterCombatHandoff& owner;
    explicit SharedAdapter(ChapterCombatHandoff& value) : owner(value) {}
    std::uint32_t StateController() override { return 1; }
    std::int32_t ControllerReady(std::uint32_t) override { return *owner.CurrentStateId(); }
    void CreateDocument(std::string_view root) override { owner.CreateDocument(root); }
    std::string ArenaName() override { return "M01"; }
    std::string ResolveArenaPath(std::string_view s,std::uint8_t) override { return owner.ResolveArenaPath(s); }
    void ClearStateText() override { owner.ClearStateNames(); }
    void AddStateText(std::uint32_t) override { owner.AddStateName("first"); }
    std::uint32_t EmptyTextAddress() override { return 0xffffffffu; }
    std::uint32_t ReadDword(std::uint32_t a) override {
        switch(a) { case 104:return 1; case 200:return 123; case 204:return 4; case 208:return 2; }
        throw std::logic_error("unexpected encounter read");
    }
    void FinalizeManagerText(pal4::MonsterBehaviorManagerState& m,std::uint32_t begin,std::uint32_t) override { m.words[0x728/4]=begin; }
    std::uint32_t StateMonsterBegin() override { return 4; }
    std::uint32_t StateMonsterEnd() override { return 28; }
    void SetCombatWorld(std::string_view n,std::string_view p,std::uint32_t m,std::int32_t c) override { owner.SetCombatWorld(n,p,m,c); }
    void SetCombatMonster(std::uint32_t id,std::uint32_t pos,std::uint32_t ab) override { owner.SetCombatMonster(id,pos,ab); }
    void InitializeCombatState(std::uint32_t state) override { owner.EnterState(state); }
    std::int32_t DestroyDocument() override { return owner.DestroyDocument(); }
};
}
int main() {
    Host host; ChapterCombatHandoff owner(host);
    Check(owner.CurrentStateId()==1 && owner.ResolveArenaPath("M01")=="M01");
    owner.ClearStateNames(); owner.AddStateName("first"); owner.AddStateName("second"); owner.AddStateName("first");
    Check(owner.StateNames().size()==2 && owner.StateNames()[0]=="first" && owner.StateNames()[1]=="second");
    owner.CreateDocument("CombatParam"); owner.SetCombatWorld("combatWorld","M01",1,2);
    owner.SetCombatMonster(123,4,1); Check(host.count==2);
    owner.EnterState(3); Check(host.dispatches==1); owner.DestroyDocument(); Check(!owner.DocumentOpen());
    owner.CreateDocument("CombatParam"); owner.SetCombatWorld("combatWorld","M01",1,2);
    owner.SetCombatMonster(123,4,1); host.fail=true;
    bool failed=false;
    try { owner.EnterState(3); } catch (const std::runtime_error&) { failed=true; }
    Check(failed);
    owner.DestroyDocument(); Check(!owner.DocumentOpen());
    SharedAdapter adapter(owner); pal4::MonsterBehaviorManagerState manager{};
    manager.words[0x724/4]=100; manager.words[0x728/4]=116;
    manager.words[0x714/4]=200; manager.words[0x718/4]=212;
    failed=false;
    try { (void)pal4::GameCombatHandoff::Process(manager,2,adapter); }
    catch (const std::runtime_error&) { failed=true; }
    Check(failed);
    Check(!owner.DocumentOpen() && manager.words[0x728/4]==100 && manager.words[0x718/4]==200);
    Check(owner.StateNames().size()==1 && owner.StateNames()[0]=="first");
}
