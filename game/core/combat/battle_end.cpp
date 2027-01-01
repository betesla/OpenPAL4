#include "core/combat/battle_end.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/system_owner.h"
#include "core/combat/timed_events.h"
#include "core/session/system_ui.h"
#include "core/combat/combat_battle_end_dispatcher.h"
#include "core/combat/combat_system_ui.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/guest_source.h"
#include "core/mods/reward_port.h"
#include <array>
#include <algorithm>
#include <optional>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
struct ChapterCombatBattleEnd::Impl final:pal4::ICombatBattleEndRuntime {
    static constexpr std::uint32_t game_token=0x61000000u,result_token=0x62000000u,
        report_token=0x63000000u,copy_token=0x64000000u,prize_token=0x65000000u,task_token=0x66000000u;
    ChapterCombatBattleEndInputs in;unsigned guestExperience{};std::optional<ChapterCombatReport> report,copy,prize;
    std::array<std::uint32_t,6> task{};std::uint32_t result{},subscription{};bool busy{},closed{},task_live{},close_scheduled{},award_settled{};
    explicit Impl(ChapterCombatBattleEndInputs inputs):in(std::move(inputs)){
        if(!in.show_ending || !in.defeat || !in.request_end)throw std::invalid_argument("Combat ending needs presentation, defeat and end owners");
        subscription=in.router.Subscribe(in.router.Key("combat_over"),2u,[this](std::uint32_t payload){Handle(payload);});
    }
    ~Impl(){try{Close();}catch(...){std::terminate();}}
    void Handle(std::uint32_t payload){
        if(closed || busy)throw std::logic_error("Combat end dispatch reentered");
        result=in.system.Memory().ReadDword(payload);busy=true;
        struct Guard{bool& b;~Guard(){b=false;}} guard{busy};
        const bool apply=result==1u && in.system.Frame().phase!=6u;
        (void)pal4::CombatBattleEndDispatcher::Handle(result_token,*this);
        if(apply && formation_detail::settle && !in.start.Roster().ManagedGuests()){
            std::vector<CombatGuest> receipt;
            for(const auto& entry:in.start.Roster().Players())if(auto* g=entry.model->Guest()){
                auto& value=receipt.emplace_back(*g);
                value.hp=entry.model->CurrentStat(7);value.mp=entry.model->CurrentStat(9);
            }
            if(!receipt.empty())formation_detail::settle(receipt);
        }
        if(apply && formation_detail::award && !in.start.Roster().TemporaryParty()){
                for(const auto& entry:in.start.Roster().Players())if(auto* g=entry.model->Guest())
                    formation_detail::award(g->key,guestExperience,
                        static_cast<unsigned>(std::max(0,entry.model->CurrentStat(8))));
        }
        if(apply && !award_settled && mods::rewardPort){
            award_settled=true;
            mods::rewardPort->finish();
        }
    }
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(a==result_token)return result;
        if(a==in.system.Token()+412u)return in.timers.Address();
        if(a==in.system.Token()+508u)return in.system.ReadWord(a);
        throw std::out_of_range("Combat end read");
    }
    void WriteWord(std::uint32_t a,std::uint32_t v)override{
        if(a==in.system.Token()+508u){in.system.WriteWord(a,v);return;}
        if(a==prize_token+16u && prize){prize->SetResult(v);return;}
        if(task_live && a>=task_token && a<task_token+24u && (a-task_token)%4u==0u){task[(a-task_token)/4u]=v;return;}
        throw std::out_of_range("Combat end write");
    }
    std::uint32_t CombatSystemInstance()override{return in.system.Token();}
    std::uint32_t GameDataInstance()override{return game_token;}
    std::uint32_t GameEntry(std::uint32_t g,std::uint32_t i)override{if(g!=game_token)throw std::invalid_argument("Combat end game");const auto v=in.game.Get(i);if(!v)throw std::logic_error("Combat end counter unavailable");return *v;}
    void SetGameEntry(std::uint32_t g,std::uint32_t i,std::uint32_t v)override{if(g!=game_token)throw std::invalid_argument("Combat end game");if(!in.start.Roster().TemporaryParty())in.game.Set(i,v);}
    std::uint32_t CombatConsole()override{return in.ui.GetConsole();}
    void UnsubscribeConsole(std::uint32_t c)override{in.ui.UnsubscribeConsoleEvents(c);}
    bool IsCombatInactive(std::uint32_t s)override{if(s!=in.system.Token())throw std::invalid_argument("Combat end system");return in.system.ReadByte(s+516u)!=0u;}
    std::uint32_t PrepareReport()override{if(report || copy || prize)throw std::logic_error("Combat report still borrowed");report=PrepareChapterCombatReport(in.system,in.stats,in.start,in.skills);return report_token;}
    std::uint32_t CopyReport(std::uint32_t a)override{if(a!=report_token || !report || copy)throw std::invalid_argument("Combat report copy");copy=*report;return copy_token;}
    std::uint32_t ProcessRewards(std::uint32_t a)override{
        if(a!=copy_token || !copy || prize)throw std::invalid_argument("Combat reward report");
        if(!award_settled && mods::rewardPort)mods::rewardPort->prepare(in.start,*copy);
        prize=ProcessChapterCombatRewards(*copy,in.system,in.start,in.skills,in.execution,in.formulas,in.game,in.inventory,in.players,in.equipment,in.equipment_catalog,in.database,in.upgrades,in.growth);
        if(formation_detail::award)guestExperience=prize->Word(12u);
        if(!award_settled && mods::rewardPort)mods::rewardPort->stage(*prize);
        return prize_token;
    }
    void ShowEnding(std::uint32_t s,std::uint32_t a)override{if(s!=in.system.Token() || a!=prize_token || !prize)throw std::invalid_argument("Combat ending report");in.show_ending(*prize);}
    void DestroyPrize(std::uint32_t a)override{if(a!=prize_token || !prize)throw std::invalid_argument("Combat prize release");prize.reset();}
    void DestroyCopiedReport(std::uint32_t a)override{if(a!=copy_token || !copy)throw std::invalid_argument("Combat report copy release");copy.reset();}
    std::uint32_t DestroyReport(std::uint32_t a)override{if(a!=report_token || !report)throw std::invalid_argument("Combat report release");report.reset();return 0u;}
    void ShowDefeatBanner(std::string_view set,std::string_view image,float scale,float x,float y)override{in.defeat(set,image,scale,x,y);}
    std::uint32_t Allocate(std::uint32_t n)override{if(n!=24u || task_live)throw std::invalid_argument("Combat end task allocation");task={};task_live=true;return task_token;}
    void Queue(std::uint32_t token,float delay){
        if(token!=task_token || !task_live || task[0]!=pal4::CombatBattleEndDispatcher::kCallbackVtable || task[1]!=in.system.Token() || task[2]!=pal4::CombatBattleEndDispatcher::kEndCallback || task[3])throw std::invalid_argument("Combat end task");
        const auto value=task[4];
        in.timers.Schedule("EventCloseSystem",delay,[this,value]{close_scheduled=false;in.request_end(value);});
        close_scheduled=true;task_live=false;
    }
    std::uint32_t ScheduleClose(std::uint32_t owner,std::uint32_t key,float delay,std::uint32_t token)override{if((owner!=in.timers.Address() && owner!=in.system.Token()) || key!=pal4::CombatBattleEndDispatcher::kCloseEventKey)throw std::invalid_argument("Combat end schedule");Queue(token,delay);return in.timers.EventCount();}
    void EnqueueClose(std::uint32_t queue,std::uint32_t key,std::uint32_t token)override{if(queue!=in.timers.Address()+12u || key!=pal4::CombatBattleEndDispatcher::kCloseEventKey)throw std::invalid_argument("Combat end queue");Queue(token,0.f);}
    std::uint32_t CleanupQueuedEvent()override{return 0u;}
    void Close(){if(closed)return;if(busy)throw std::logic_error("Combat end is dispatching");if(subscription){(void)in.router.Unsubscribe(subscription);subscription=0u;}if(close_scheduled){(void)in.timers.CancelEvent("EventCloseSystem");close_scheduled=false;}task_live=false;closed=true;}
};
ChapterCombatBattleEnd::ChapterCombatBattleEnd(ChapterCombatBattleEndInputs in):impl_(std::make_unique<Impl>(std::move(in))){}
ChapterCombatBattleEnd::~ChapterCombatBattleEnd()=default;
void ChapterCombatBattleEnd::Close(){impl_->Close();}
}
