#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "native_trade_task_smoke.h"
#include "native_smoke_observation.h"
#include "ui/game/control_page_view.h"
#include <algorithm>
#include <fstream>
namespace pal4::rmlui::test {
class NativeTradeTaskSmoke::Impl final {
    std::filesystem::path out_;unsigned stage_{},last_{~0u},start_{},due_{},scene_frames_{},choice_{};
    std::uint64_t started_{},finished_{};int money_{};
    std::map<unsigned,NativeSmokeObservation::TradeProperty> items_;
    static void Check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
public:
    explicit Impl(std::filesystem::path out):out_(std::move(out)){}
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){
        const auto selector=o.presentation->ShopSelector();const bool prompt=o.presentation->ActivePromptOrder()!=0;
        const bool changed=stage_!=last_;if(changed){last_=stage_;start_=frame;}
        if(changed||frame%60==0){std::ofstream f(out_/"trade-task-progress.json");f<<"{\"stage\":"<<stage_<<",\"choice\":"<<choice_<<",\"frame\":"<<frame<<",\"state\":"<<o.game_state<<",\"quest\":"<<o.trade_quest_visible<<",\"task_active\":"<<o.trade_task_active<<",\"global\":"<<o.trade_task_global<<",\"event_finished\":"<<o.trade_event_finished<<"}";}
        Check(frame-start_<250,"Trade task stalled at "+std::to_string(stage_));if(frame<due_)return false;
        const auto key=[&](unsigned k,unsigned scan){QueueSmokeKey(o.window,k,scan);due_=frame+2;};
        const auto click=[&](std::array<float,4> r,bool cancel=false){RECT c{};Check(GetClientRect(o.window,&c)!=FALSE,"Trade task client size");const auto scale=std::min(c.right/800.f,c.bottom/600.f);
            const int x=int((c.right-800*scale)/2+(r[0]+r[2]*.5f)*scale),y=int((c.bottom-600*scale)/2+(r[1]+r[3]*.5f)*scale);const auto point=unsigned((y<<16)|x);
            for(unsigned m:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&m==WM_LBUTTONUP)Check(PostMessageW(o.window,WM_CANCELMODE,0,0)!=FALSE,"Trade task pointer cancel");Check(PostMessageW(o.window,m,m==WM_LBUTTONDOWN?MK_LBUTTON:0,point)!=FALSE,"Trade task pointer input");}due_=frame+2;
        };
        if(o.presentation->TutorialVisible()){key(VK_RETURN,28);return false;}
        if(stage_==0){Check(o.scene&&o.game_state==1&&o.trade_event_finished&&!o.trade_task_active&&o.trade_task_global==0,"Trade task requires original unaccepted Q02 quest");items_=o.trade_items;money_=o.inventory_money;started_=o.trade_tasks_started;finished_=o.trade_tasks_finished;stage_=1;}
        Check(o.trade_items==items_&&o.inventory_money==money_,"Trade question changed inventory/money");
        if(stage_==1&&o.scene&&o.game_state==1){Check(PostMessageW(o.window,WM_KEYDOWN,VK_SPACE,1u|(57u<<16))!=FALSE,"Trade task NPC Space down");due_=frame+5;stage_=2;}
        else if(stage_==2){Check(PostMessageW(o.window,WM_KEYUP,VK_SPACE,0xc0000001u|(57u<<16))!=FALSE,"Trade task NPC Space up");due_=frame+2;stage_=3;}
        else if(stage_==3&&o.trade_selector_visible){Check(o.trade_active&&o.trade_event_suspended&&o.trade_script_wait&&!o.trade_player_unlocked&&selector&&selector->IsVisible("BtnTask",true)&&selector->IsEnabled("BtnTask"),"original NPC task not available/waiting");capture(out_/("trade-task-selector-"+std::to_string(choice_)+".rgba"));click(selector->Rectangle("BtnTask"),true);stage_=4;}
        else if(stage_==4){Check(o.trade_selector_visible&&!o.trade_task_active&&o.trade_task_global==0,"cancelled task selection started script");click(selector->Rectangle("BtnTask"));stage_=5;}
        else if(stage_==5&&o.trade_quest_visible){
            Check(o.game_state==10&&o.trade_quest_modern&&prompt&&o.trade_task_active&&o.trade_event_suspended&&!o.trade_player_unlocked&&!o.trade_hud_visible&&o.trade_task_global==0&&!o.trade_active&&!o.trade_selector_visible,"Quest must own actual ModalFrame10 while original NPC event remains suspended");
            Check(o.trade_tasks_started==started_+choice_+1&&o.trade_tasks_finished==finished_+choice_,"original task child counters before answer");capture(out_/("trade-task-question-"+std::to_string(choice_)+".rgba"));click(o.trade_quest_buttons[choice_?0:1],true);stage_=6;
        }
        else if(stage_==6){Check(o.trade_quest_visible&&o.game_state==10&&prompt&&o.trade_task_active&&o.trade_event_suspended&&!o.trade_player_unlocked&&o.trade_task_global==0,"cancelled question retired or resumed an original script");if(choice_)key(VK_RETURN,28);else click(o.trade_quest_buttons[1]);stage_=7;}
        else if(stage_==7&&o.scene&&o.game_state==1&&o.trade_event_finished&&!o.trade_task_active){
            Check(!o.trade_quest_visible&&!prompt&&!o.trade_active&&!o.trade_selector_visible&&o.trade_quest_result==choice_&&o.trade_task_global==int(choice_)&&o.trade_player_unlocked&&o.trade_hud_visible&&o.trade_npc_restored&&!o.trade_script_wait,"original task result/parent unlock/NPC restoration mismatch");
            Check(o.trade_tasks_started==started_+choice_+1&&o.trade_tasks_finished==finished_+choice_+1,"original task child must finish once");
            if(++scene_frames_<30)return false;capture(out_/("trade-task-scene-"+std::to_string(choice_)+".rgba"));
            if(!choice_){choice_=1;scene_frames_=0;stage_=1;return false;}
            std::ofstream f(out_/"trade-task-results.json");f<<"{\"status\":\"passed\",\"scope\":\"original NPC4021 task child No and Yes through RmlUi\",\"quest_backend\":\"rmlui\",\"original_task\":\"Buiness_Q02_5001\",\"no_result\":0,\"yes_result\":1,\"global_before\":0,\"global_after_no\":0,\"global_after_yes\":"<<o.trade_task_global<<",\"started_before\":"<<started_<<",\"started_after\":"<<o.trade_tasks_started<<",\"finished_before\":"<<finished_<<",\"finished_after\":"<<o.trade_tasks_finished<<",\"cancel_preserves_scripts\":true,\"inventory_unchanged\":true,\"parent_waits_for_child\":true,\"modal_state10\":true,\"original_npc_player_hud_restored\":true,\"mouse_no_keyboard_yes\":true,\"scene_frames_per_choice\":30}";Check(bool(f),"Trade task results receipt");return true;
        }
        return false;
    }
};
NativeTradeTaskSmoke::NativeTradeTaskSmoke(std::filesystem::path out):impl_(std::make_unique<Impl>(std::move(out))){}
NativeTradeTaskSmoke::~NativeTradeTaskSmoke()=default;
bool NativeTradeTaskSmoke::Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){return impl_->Observe(o,frame,capture);}
}
