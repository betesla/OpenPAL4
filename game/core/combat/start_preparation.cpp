#include "core/combat/start_preparation.h"

#include "core/combat/combat_system_session.h"
#include "core/combat/system_owner.h"
#include "core/combat/game_stats.h"
#include "core/combat/timed_events.h"
#include "core/combat/combat_system_manager_events.h"
#include "core/combat/combat_task_queue.h"
#include "core/scripting/script_task_queue.h"

#include <stdexcept>

namespace pal4::portable {
void ChapterCombatStartTaskBinding::Bind(CombatTaskQueue& queue){if(queue_)throw std::logic_error("Combat Start task queue already bound");queue_=&queue;}
void ChapterCombatStartTaskBinding::Unbind(CombatTaskQueue& queue){if(queue_!=&queue)throw std::logic_error("foreign Combat Start task queue");queue_=nullptr;}
void ChapterCombatStartTaskBinding::ResetAndClear(){if(!queue_)throw std::logic_error("Combat Start task queue is not bound");queue_->ResetFlags();queue_->CleanupQueued();}
ChapterCombatStartPreparation::ChapterCombatStartPreparation(
    ChapterCombatSystemOwner& system, ICombatSystemColdRuntime& cold,
    IScriptTaskQueueSequence& tasks, IScriptTaskQueueRuntime& runtime)
    : system_(system), cold_(cold), tasks_(&tasks), task_runtime_(&runtime) {}
ChapterCombatStartPreparation::ChapterCombatStartPreparation(ChapterCombatSystemOwner& system,
    ICombatSystemColdRuntime& cold,ChapterCombatStartTaskBinding& tasks)
    :system_(system),cold_(cold),task_binding_(&tasks){}

void ChapterCombatStartPreparation::InitializeRequest(std::uint32_t mode) {
    cold_.GetSkillSystem();
    if(task_binding_)task_binding_->ResetAndClear();
    else {(void)ScriptTaskQueue::ResetFlags(*tasks_, *task_runtime_);(void)ScriptTaskQueue::Cleanup(*tasks_);}
    system_.InitializeRequest(mode);
}
bool ChapterCombatStartPreparation::ColdInitialized() const {
    return system_.ReadByte(system_.Token() + 517u) != 0u;
}
bool ChapterCombatStartPreparation::Inactive() const {
    return system_.ReadByte(system_.Token() + 516u) != 0u;
}

ChapterCombatStartServices::ChapterCombatStartServices(
    ChapterCombatSystemOwner& system, ICombatSystemColdRuntime& cold,
    IScriptTaskQueueSequence& tasks, IScriptTaskQueueRuntime& runtime,
    ChapterCombatTimedEvents& events, ChapterCombatGameStats& stats,
    ICombatSystemStartServices& downstream)
    : system_(system), cold_(cold), preparation_(system,cold,tasks,runtime),
      events_(events), stats_(stats), downstream_(downstream) {}

ChapterCombatStartServices::ChapterCombatStartServices(ChapterCombatSystemOwner& system,ICombatSystemColdRuntime& cold,
    ChapterCombatStartTaskBinding& tasks,ChapterCombatTimedEvents& events,ChapterCombatGameStats& stats,ICombatSystemStartServices& downstream)
    :system_(system),cold_(cold),preparation_(system,cold,tasks),events_(events),stats_(stats),downstream_(downstream){}

void ChapterCombatStartServices::BindManager(CombatSystemManagerEvents& manager) {
    if (manager_ || !manager.Address() ||
        system_.ReadWord(system_.Token()+396u)!=manager.Address())
        throw std::logic_error("Combat Start requires its published SystemManager");
    manager_=&manager;
}
void ChapterCombatStartServices::UnbindManager(CombatSystemManagerEvents& manager) {
    if(manager_!=&manager) throw std::logic_error("foreign Combat Start manager");
    manager_=nullptr;
}
bool ChapterCombatStartServices::CollectionsBound() const {
    return manager_ && events_.Address() && stats_.Address() && manager_->Address() &&
        system_.ReadWord(system_.Token()+412u)==events_.Address() &&
        system_.ReadWord(system_.Token()+416u)==stats_.Address() &&
        system_.ReadWord(system_.Token()+396u)==manager_->Address();
}
void ChapterCombatStartServices::InitializeRequest(std::uint32_t mode){preparation_.InitializeRequest(mode);}
std::int32_t ChapterCombatStartServices::ConfigChildCount(std::uint32_t config){return downstream_.ConfigChildCount(config);}
std::optional<std::string> ChapterCombatStartServices::FindAttributeString(std::uint32_t config,std::string_view key){return downstream_.FindAttributeString(config,key);}
std::int32_t ChapterCombatStartServices::GetConfigInt(std::uint32_t config,std::string_view key,std::int32_t fallback){return downstream_.GetConfigInt(config,key,fallback);}
bool ChapterCombatStartServices::ColdInitialized(){return preparation_.ColdInitialized();}
void ChapterCombatStartServices::InitializeCold(){(void)CombatSystemSession::Initialize(system_.Token(),cold_);}
void ChapterCombatStartServices::ResetCollections(){
    if(!CollectionsBound())
        throw std::logic_error("Combat Start collection owners are not published by this System");
    class Collections final : public ICombatSystemStartCollectionsRuntime {
    public:
        ChapterCombatSystemOwner& system; ChapterCombatTimedEvents& events;
        ChapterCombatGameStats& stats; CombatSystemManagerEvents& manager;
        Collections(ChapterCombatSystemOwner& s,ChapterCombatTimedEvents& e,
            ChapterCombatGameStats& g,CombatSystemManagerEvents& m):system(s),events(e),stats(g),manager(m){}
        std::uint32_t ReadWord(std::uint32_t address) override{return system.ReadWord(address);}
        void ProcessCollections(std::uint32_t address) override{
            if(address!=events.Address())throw std::logic_error("foreign Combat timed events");
            events.ReleaseCallbacks();}
        void InitializeGameStats(std::uint32_t address) override{
            if(address!=stats.Address())throw std::logic_error("foreign Combat stats");
            stats.Reset();}
        void UpdateSystemManager(std::uint32_t address) override{
            if(address!=manager.Address())throw std::logic_error("foreign Combat SystemManager");
            manager.Reset();}
    } collections(system_,events_,stats_,*manager_);
    CombatSystemStart::ResetCollections(system_.Token(),collections);
}
void ChapterCombatStartServices::ClearRosters(){downstream_.ClearRosters();}
void ChapterCombatStartServices::ResetConsole(){downstream_.ResetConsole();}
bool ChapterCombatStartServices::Inactive(){return preparation_.Inactive();}
void ChapterCombatStartServices::LoadWorld(std::string_view scene,std::string_view area){downstream_.LoadWorld(scene,area);}
void ChapterCombatStartServices::InitializeGameManager(){downstream_.InitializeGameManager();}
void ChapterCombatStartServices::ShowUi(){downstream_.ShowUi();}
void ChapterCombatStartServices::CreateMonsters(std::uint32_t config,std::int32_t count){downstream_.CreateMonsters(config,count);}
void ChapterCombatStartServices::CreatePlayers(){downstream_.CreatePlayers();}
bool ChapterCombatStartServices::HasPlayers(){return downstream_.HasPlayers();}
bool ChapterCombatStartServices::CommitReady(std::int32_t type){return downstream_.CommitReady(type);}
} // namespace pal4::portable
