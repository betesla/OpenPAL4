#include "ending_sequence.h"
#include "ending_tasks.h"
#include "combat_ending_window_port.h"
#include "core/combat/combat_ending_task_sequence.h"
#include "core/combat/combat_ending_result_shower.h"
#include "core/session/game_data_role_database.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_task_queue.h"
#include <bit>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>

struct ChapterCombatEndingSequence::Impl final : pal4::ICombatEndingTaskSequenceRuntime {
    using Lease = pal4::portable::CombatActorRegistry::Lease;
    struct Cursor { std::vector<std::uint32_t> actors; std::vector<Lease> leases; std::size_t index{}; };
    ICombatEndingWindowPort& window; ChapterCombatEndingTasks& tasks;
    pal4::portable::CombatTaskQueue& ending; pal4::portable::CombatTaskQueue& battle;
    pal4::portable::CombatStartOwner& start; pal4::portable::ChapterCombatSystemOwner& system;
    IChapterCombatEndingActorServices& services;IChapterCombatEndingResultServices& result_services;
    std::vector<pal4::GameDataUpgradeRecordView> upgrades;
    std::map<std::uint32_t,Cursor> cursors; std::set<std::uint32_t> children,unlinked;
    std::uint32_t next_cursor{1u},root{},last{},pending{};
    bool busy{},closed{},published{},flags_reset{},pending_start{};

    Impl(ICombatEndingWindowPort& w,ChapterCombatEndingTasks& t,
         pal4::portable::CombatTaskQueue& e,pal4::portable::CombatTaskQueue& b,
         pal4::portable::CombatStartOwner& s,pal4::portable::ChapterCombatSystemOwner& sys,
         std::span<const pal4::portable::UpgradeRecord> rows,IChapterCombatEndingActorServices& a,IChapterCombatEndingResultServices& results)
        :window(w),tasks(t),ending(e),battle(b),start(s),system(sys),services(a),result_services(results) {
        if(!w.UsesQueue(e) || !t.UsesWindow(w) || rows.empty())
            throw std::invalid_argument("Ending sequence requires its real window, queue and upgrade data");
        for(std::size_t i=0;i<rows.size();++i) {
            const auto& r=rows[i];
            upgrades.push_back({static_cast<std::uint32_t>(i+1u),r.role_id,
                std::bit_cast<std::int32_t>(r.level),std::bit_cast<std::int32_t>(r.experience)});
        }
    }
    pal4::portable::CombatPlayerModel& Actor(std::uint32_t a) { return start.Registry().Player(a); }
    std::uint32_t ReadWord(std::uint32_t a) override {
        if(a>=window.Address() && a-window.Address()<720u && !(a%4u)) return window.PresentationWord(a-window.Address());
        if(a>=1192u && start.Registry().Contains(a-1192u)) return Actor(a-1192u).RoleData().words[4];
        throw std::invalid_argument("Ending sequence word read boundary");
    }
    std::uint32_t ChildBase(std::uint32_t a) {
        auto it=children.upper_bound(a); if(it==children.begin()) throw std::invalid_argument("foreign Ending child"); return *--it;
    }
    void WriteWord(std::uint32_t a,std::uint32_t v) override {
        if(a==window.Address()+716u) { window.WritePresentationWord(716u,v); return; }
        const auto c=ChildBase(a); tasks.ConfigureWord(c,a-c,v);
    }
    void WriteByte(std::uint32_t a,std::uint8_t v) override { const auto c=ChildBase(a); tasks.ConfigureByte(c,a-c,v); }
    std::uint32_t CreateSequence() override { if(root) throw std::logic_error("Ending parent already exists"); return root=tasks.CreateSequence(); }
    std::uint32_t Allocate(std::uint32_t) override { throw std::logic_error("Ending parent is typed"); }
    void InitializeContainer(std::uint32_t) override { throw std::logic_error("Ending parent is typed"); }
    void InitializeName(std::uint32_t,const char*) override { throw std::logic_error("Ending parent is typed"); }
    bool CombatInactive() override { return system.ReadByte(system.Token()+516u)!=0u; }
    std::string GlobalName(std::uint32_t a) override {
        switch(a) { case 0x8f94f4u:return "uiShowScoreText"; case 0x8f94e0u:return "uiShowScoreLvText";
        case 0x8f956cu:return "uiShowWindowTask"; case 0x8f9530u:return "uiMoveDownWindowTask";
        case 0x8f9544u:return "uiUpdateExpTask"; case 0x8f9580u:return "uiSetupShowStep";
        case 0x8f9508u:return "uiShowPrizePropTask"; case 0x8f9558u:return "uiCloseSystemTask"; }
        throw std::invalid_argument("unknown Ending task name");
    }
    std::uint32_t CreateTask(pal4::CombatEndingTaskType type) override {
        const auto a=tasks.CreateChild(type);
        try { children.insert(a); unlinked.insert(a); } catch(...) { children.erase(a); tasks.DestroyChild(a); throw; } return a;
    }
    void AddTask(std::uint32_t container,std::uint32_t child,const std::string& name,std::int32_t mode,float time,std::int32_t reserved) override {
        if(container!=root+4u || mode!=2 || reserved || !unlinked.contains(child)) throw std::invalid_argument("Ending child ownership");
        tasks.Add(root,child,name,time); unlinked.erase(child);
    }
    std::uint32_t BeginActors(std::uint32_t query) override {
        Cursor c;
        if(query==37u) { for(const auto& p:start.Roster().Players()) if(p.source_index<4) c.actors.push_back(p.actor); }
        else if(query==38u) { auto* stage=start.StageEntry(); if(!stage) throw std::logic_error("Ending stage missing"); c.actors=stage->PlayerStage(); }
        else throw std::invalid_argument("Ending actor query");
        for(auto a:c.actors) { (void)Actor(a); c.leases.push_back(start.Registry().Retain(a)); }
        if(!next_cursor) throw std::overflow_error("Ending iterator tokens exhausted");
        const auto id=next_cursor++; cursors.emplace(id,std::move(c)); return id;
    }
    bool ActorsDone(std::uint32_t c) override { const auto& x=cursors.at(c); return x.index==x.actors.size(); }
    std::uint32_t CurrentActor(std::uint32_t c) override { const auto& x=cursors.at(c); return x.actors.at(x.index); }
    void AdvanceActor(std::uint32_t c) override { auto& x=cursors.at(c); if(x.index>=x.actors.size()) throw std::out_of_range("Ending iterator"); ++x.index; }
    int ReleaseActors(std::uint32_t c) override { if(cursors.erase(c)!=1u) throw std::invalid_argument("Ending iterator"); return 0; }
    std::int32_t ActorStat(std::uint32_t a,std::uint32_t stat) override { return Actor(a).CurrentStat(stat); }
    std::int32_t RequiredExperience(std::uint32_t key,std::int32_t level) override { return pal4::GameDataUpgradeSelector::NextValue(upgrades,key,level); }
    std::uint32_t ActorRoleKey(std::uint32_t a) override { return Actor(a).RoleData().words[5]; }
    std::optional<pal4::CombatEndingAttributeRecord> FindAttribute(std::uint32_t id,std::int32_t previous) override {
        const auto a=pal4::GameDataUpgradeSelector::FindNextRecord(upgrades,id,previous); if(!a) return std::nullopt;
        const auto& r=upgrades.at(a-1u); return pal4::CombatEndingAttributeRecord{std::bit_cast<std::uint32_t>(r.level),r.value};
    }
    void SetVisible(std::uint32_t w,bool v) override { if(w!=window.PresentationWord(88u) || v) throw std::invalid_argument("Ending prize panel"); window.SetControlVisible(w,v); }
    void ResetFlags(std::uint32_t a) override { if(a!=window.Address()+44u) throw std::invalid_argument("Ending queue identity"); ending.ResetFlags(); }
    void RegisterSequence(std::uint32_t a,std::uint32_t task) override {
        if(a!=window.Address()+44u || task!=root || published) throw std::invalid_argument("Ending parent identity");
        if(!ending.Register(task)) { root=0u; children.clear(); unlinked.clear(); throw std::bad_alloc(); }
        published=true; last=task;
    }
    void ResetActorManagerFlags() override { if(!flags_reset) battle.ResetFlags(); }
    bool ActorStateNotThree(std::uint32_t a) override { (void)Actor(a); return services.IsNotStateThree(a); }
    void ResetObjectProperties(std::uint32_t a) override { (void)Actor(a); services.ResetProperties(a); }
    std::uint32_t CombatWinAction(std::uint32_t a) override { (void)Actor(a); if(pending) throw std::logic_error("Win candidate pending"); return pending=services.CreateWin(a); }
    void RegisterActorEvent(std::uint32_t task) override {
        if(task!=pending) throw std::invalid_argument("Win candidate identity");
        // Quick Win has no actor animation. Original RegisterEvent accepts that null result.
        if(!task){
            if(CombatInactive())return;
            throw std::invalid_argument("Win candidate identity");
        }
        if(!battle.Register(task)) { pending=0u; throw std::bad_alloc(); }
        pending=0u;
    }
    void Cleanup() {
        if(pending && !battle.Contains(pending)) services.CancelWin(pending);
        pending=0u;
        for(auto c:unlinked) tasks.DestroyChild(c);
        unlinked.clear();
        if(root && !published) tasks.Cancel(root);
        root=0u;
        children.clear();
    }
    struct Result final:pal4::ICombatEndingResultShowRuntime {
        Impl& p;explicit Result(Impl& owner):p(owner){}
        std::uint32_t CreateSequence()override{return p.CreateSequence();}
        std::uint32_t ReadWord(std::uint32_t a)override{return p.ReadWord(a);}
        void WriteWord(std::uint32_t a,std::uint32_t v)override{p.WriteWord(a,v);}
        void WriteByte(std::uint32_t a,std::uint8_t v)override{p.WriteByte(a,v);}
        void CleanupCombatConsole()override{p.result_services.CleanupCombatConsole();}
        std::uint32_t Allocate(std::uint32_t n)override{return p.Allocate(n);}
        void InitializeContainer(std::uint32_t a)override{p.InitializeContainer(a);}
        void InitializeName(std::uint32_t a,const char* text)override{p.InitializeName(a,text);}
        void SetVisible(std::uint32_t w,bool v)override{p.window.SetControlVisible(w,v);}
        void SetYPosition(std::uint32_t w,float y)override{p.window.SetControlY(w,y);}
        void SetText(std::uint32_t w,std::string_view text)override{p.window.SetControlText(w,text);}
        std::uint32_t BeginActors()override{return p.BeginActors(37u);}
        bool ActorsDone(std::uint32_t c)override{return p.ActorsDone(c);}
        std::uint32_t CurrentActor(std::uint32_t c)override{return p.CurrentActor(c);}
        void AdvanceActor(std::uint32_t c)override{p.AdvanceActor(c);}
        int ReleaseActors(std::uint32_t c)override{return p.ReleaseActors(c);}
        std::int32_t ActorStat(std::uint32_t a,std::uint32_t stat)override{return p.ActorStat(a,stat);}
        std::int32_t RequiredExperience(std::uint32_t key,std::int32_t level)override{return p.RequiredExperience(key,level);}
        void HandleLevelUp(std::uint32_t row,std::int32_t level,std::uint32_t a,std::uint32_t hint,std::uint32_t record)override{p.result_services.HandleLevelUp(row,level,a,hint,record);}
        std::string GlobalName(std::uint32_t a)override{return p.GlobalName(a);}
        std::uint32_t CreateTask(pal4::CombatEndingTaskType type)override{return p.CreateTask(type);}
        void AddTask(std::uint32_t c,std::uint32_t a,const std::string& n,std::int32_t mode,float time,std::int32_t reserved)override{p.AddTask(c,a,n,mode,time,reserved);}
        void ResetFlags(std::uint32_t a)override{p.ResetFlags(a);}
        int RegisterSequence(std::uint32_t a,std::uint32_t task)override{p.RegisterSequence(a,task);return 0;}
    };
    void ComposeResult(bool show){
        if(closed || busy || ending.IsDispatching() || battle.IsDispatching())throw std::logic_error("Ending result closed or active");
        busy=true;published=false;Result runtime(*this);
        try{if(show)(void)pal4::CombatEndingResultShower::Show(window.Address(),runtime);else (void)pal4::CombatEndingResultShower::Hide(window.Address(),runtime);Cleanup();}
        catch(...){Cleanup();busy=false;throw;}
        busy=false;
    }
};

ChapterCombatEndingSequence::ChapterCombatEndingSequence(ICombatEndingWindowPort& w,ChapterCombatEndingTasks& t,
    pal4::portable::CombatTaskQueue& e,pal4::portable::CombatTaskQueue& b,pal4::portable::CombatStartOwner& s,
    pal4::portable::ChapterCombatSystemOwner& sys,std::span<const pal4::portable::UpgradeRecord> rows,IChapterCombatEndingActorServices& a,IChapterCombatEndingResultServices& results)
    :impl_(std::make_unique<Impl>(w,t,e,b,s,sys,rows,a,results)) {}
ChapterCombatEndingSequence::~ChapterCombatEndingSequence() = default;
void ChapterCombatEndingSequence::Start(bool reset) {
    auto& p=*impl_; if(p.closed || p.busy || p.ending.IsDispatching() || p.battle.IsDispatching()) throw std::logic_error("Ending sequence closed or active");
    p.busy=true; p.published=false; p.flags_reset=reset;
    try { (void)pal4::CombatEndingTaskSequence::Start(p.window.Address(),p); p.Cleanup(); }
    catch(...) { p.Cleanup(); p.busy=false; p.flags_reset=false; throw; }
    p.busy=false; p.flags_reset=false;
}
void ChapterCombatEndingSequence::RequestStart(){
    auto& p=*impl_;if(p.closed || p.busy || p.pending_start)throw std::logic_error("Ending sequence start unavailable");
    if(p.battle.IsDispatching()){p.battle.ResetFlags();p.pending_start=true;return;}
    Start(false);
}
void ChapterCombatEndingSequence::StartPending(){
    auto& p=*impl_;if(!p.pending_start)return;if(p.battle.IsDispatching())return;
    Start(true);p.pending_start=false;
}
bool ChapterCombatEndingSequence::PendingStart()const noexcept{return impl_->pending_start;}
std::uint32_t ChapterCombatEndingSequence::LastSequence() const noexcept { return impl_->last; }
void ChapterCombatEndingSequence::ShowResult(){impl_->ComposeResult(true);}
void ChapterCombatEndingSequence::HideResult(){impl_->ComposeResult(false);}
void ChapterCombatEndingSequence::Close() { auto& p=*impl_; if(p.closed) return; if(p.busy || !p.cursors.empty()) throw std::logic_error("Ending sequence active"); p.Cleanup();p.pending_start=false;p.closed=true; }
