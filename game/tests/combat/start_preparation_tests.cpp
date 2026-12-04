#include "core/combat/start_preparation.h"
#include "core/combat/system_owner.h"
#include "core/combat/game_stats.h"
#include "core/combat/timed_events.h"
#include "core/combat/combat_system_manager_events.h"
#include "core/combat/original_combat_data.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/combat_system_session.h"
#include "core/scripting/script_task_queue.h"
#include "core/scripting/script_task_queue_sequence.h"

#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>

using namespace pal4;
using namespace pal4::portable;
static void Check(bool value) { if (!value) throw std::runtime_error("Start preparation check failed"); }
struct Cold final : ICombatSystemColdRuntime {
    std::vector<int>& calls;
    explicit Cold(std::vector<int>& c) : calls(c) {}
    void GetSkillSystem() override { calls.push_back(1); }
    void WriteByte(std::uint32_t,std::uint8_t) override { throw std::logic_error("unexpected cold write"); }
    void LogInitialization(bool) override { throw std::logic_error("unexpected cold log"); }
    std::uint32_t LogInitialized() override { throw std::logic_error("unexpected cold log"); }
    void LoadTranslator(std::uint32_t,std::string_view) override { throw std::logic_error("unexpected translator"); }
    std::uint32_t GetConsole() override { throw std::logic_error("unexpected console"); }
    void SubscribeConsoleEvents(std::uint32_t) override { throw std::logic_error("unexpected subscribe"); }
    void InitializeMatFx(std::uint32_t) override { throw std::logic_error("unexpected MatFX"); }
};
struct Tasks final : IScriptTaskQueueSequence, IScriptTaskQueueRuntime {
    ChapterCombatSystemOwner& system;
    std::vector<int>& calls;
    std::map<std::uint32_t,std::uint8_t> bytes{{116u,0u},{140u,1u},{216u,1u},{240u,1u}};
    unsigned erased{};
    Tasks(ChapterCombatSystemOwner& s,std::vector<int>& c):system(s),calls(c) {}
    std::uint32_t End() override { return 0; }
    std::uint32_t First() override { return erased == 2u ? 0u : erased + 1u; }
    std::uint32_t Next(std::uint32_t entry) override { return entry == 1u ? 2u : 0u; }
    std::uint32_t Task(std::uint32_t entry) override { return entry * 100u; }
    bool AppendOwned(std::uint32_t) override { throw std::logic_error("unexpected append"); }
    std::uint32_t EraseOwned(std::uint32_t entry) override {
        Check(entry == erased + 1u && bytes[140u] == 0u && bytes[240u] == 1u);
        Check(system.Frame().phase == 3u && system.Frame().result == 9u);
        calls.push_back(3); ++erased; return 0u;
    }
    std::uint8_t ReadByte(std::uint32_t address) override { return bytes.at(address); }
    void WriteByte(std::uint32_t address,std::uint8_t value) override { calls.push_back(2); bytes.at(address)=value; }
    std::uint32_t ReadWord(std::uint32_t) override { throw std::logic_error("unexpected read"); }
    void WriteWord(std::uint32_t,std::uint32_t) override { throw std::logic_error("unexpected write"); }
    std::uint32_t Allocate(std::uint32_t) override { throw std::logic_error("unexpected allocation"); }
    std::uint32_t Free(std::uint32_t) override { throw std::logic_error("unexpected free"); }
    std::uint32_t EventIdentity(std::uint32_t) override { throw std::logic_error("unexpected event"); }
    bool EventProcessed(std::uint32_t) override { throw std::logic_error("unexpected event"); }
    void PrepareEvent(std::uint32_t) override { throw std::logic_error("unexpected event"); }
    void SetProcessedFlag(std::uint32_t) override { throw std::logic_error("unexpected event"); }
    void GetSkillSystem() override { throw std::logic_error("unexpected task skill access"); }
    void RunNoOp() override { throw std::logic_error("unexpected no-op"); }
    void EndIdentityAction(std::uint32_t) override { throw std::logic_error("unexpected action"); }
    void UpdateContainer(std::uint32_t,float) override { throw std::logic_error("unexpected update"); }
    void StopTask(std::uint32_t) override { throw std::logic_error("unexpected stop"); }
    std::uint32_t ResultEvent(std::uint32_t) override { throw std::logic_error("unexpected result"); }
    void DeleteTask(std::uint32_t,std::uint32_t) override { throw std::logic_error("unexpected delete"); }
};
struct Platform final : ICombatSystemStartServices {
    void InitializeRequest(std::uint32_t) override {throw std::logic_error("unexpected request fallback");}
    std::int32_t ConfigChildCount(std::uint32_t) override{return 0;}
    std::optional<std::string> FindAttributeString(std::uint32_t,std::string_view) override{return {};}
    std::int32_t GetConfigInt(std::uint32_t,std::string_view,std::int32_t v) override{return v;}
    bool ColdInitialized() override{return false;}
    void InitializeCold() override{throw std::logic_error("unexpected cold fallback");}
    void ResetCollections() override{throw std::logic_error("unexpected collections fallback");}
    void ClearRosters() override{}
    void ResetConsole() override{}
    bool Inactive() override{return false;}
    void LoadWorld(std::string_view,std::string_view) override{}
    void InitializeGameManager() override{}
    void ShowUi() override{}
    void CreateMonsters(std::uint32_t,std::int32_t) override{}
    void CreatePlayers() override{}
    bool HasPlayers() override{return false;}
    bool CommitReady(std::int32_t) override{return false;}
};
struct Context final : ICombatSchedulingContext {
    ChapterCombatTimedEvents* events{}; ChapterCombatGameStats* stats{};
    bool inspect{}; unsigned resets{};
    std::uint32_t TargetId() const override{return 0;}
    void SetState(std::uint32_t) override{}
    std::uint32_t CombatState() const override{return 0;}
    void TouchSkillSystem() override{
        if(inspect){Check(events->CallbackCount()==0u && events->EventCount()==1u);
            Check(stats->Snapshot()[240u/4u]==0u);++resets;}
    }
    void TouchGlobalSystem() override{}
};
int main() {
    try {
        ChapterCombatSystemOwner system;
        system.Frame().phase=3u; system.Frame().result=9u;
        std::vector<int> calls;
        Cold cold(calls); Tasks tasks(system,calls);
        ChapterCombatStartPreparation start(system,cold,tasks,tasks);
        Check(!start.ColdInitialized() && !start.Inactive());
        start.InitializeRequest(2u);
        Check(calls == std::vector<int>({1,2,3,3}) && tasks.erased == 2u);
        Check(system.Frame().phase == 7u && system.Frame().result == 1u && start.Inactive());
        system.WriteByte(system.Token()+517u,1u);
        Check(start.ColdInitialized());

        NativeScriptEventRouter router;
        OriginalCombatData original;
        original.prizes.emplace(0,std::array<std::uint32_t,32>{});
        original.prizes.emplace(1,std::array<std::uint32_t,32>{});
        ChapterCombatTimedEvents events(system);
        ChapterCombatGameStats stats(system,original,router);
        CombatActorRegistry registry;
        Context context; context.events=&events; context.stats=&stats;
        CombatSystemManagerEvents manager(registry,router,context,system);
        Platform platform;
        ChapterCombatStartServices services(system,cold,tasks,tasks,events,stats,platform);
        bool rejected{};
        try {services.ResetCollections();} catch(const std::logic_error&) {rejected=true;}
        Check(rejected && !services.CollectionsBound());
        services.BindManager(manager);
        Check(services.CollectionsBound());
        events.Schedule("pending",1.0f,[]{});
        (void)stats.UpdateStat(0u,1u);
        Check(stats.Snapshot()[240u/4u]==1u);
        system.WriteWord(system.Token()+416u,0u);
        rejected=false;
        try {services.ResetCollections();} catch(const std::logic_error&) {rejected=true;}
        system.WriteWord(system.Token()+416u,stats.Address());
        Check(rejected && events.CallbackCount()==1u && stats.Snapshot()[240u/4u]==1u);
        context.inspect=true;
        services.ResetCollections();
        Check(context.resets==1u && events.EventCount()==1u && events.CallbackCount()==0u &&
              stats.Snapshot()[240u/4u]==0u && system.ReadWord(system.Token()+396u)==manager.Address());
        services.UnbindManager(manager);
        Check(!services.CollectionsBound());
        std::cout << "chapter Combat Start preparation passed\n";
        return 0;
    } catch(const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
