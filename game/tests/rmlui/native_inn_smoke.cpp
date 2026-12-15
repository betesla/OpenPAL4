#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "native_inn_smoke.h"
#include "native_smoke_observation.h"
#include "ui/game/control_page_view.h"
#include "ui/game/dialog.h"
#include <algorithm>
#include <fstream>
#include <set>
namespace pal4::rmlui::test {
class NativeInnSmoke::Impl final {
    std::filesystem::path out_;unsigned stage_{},last_{~0u},start_{},due_{},scene_frames_{};int money_{};
    std::map<unsigned,NativeSmokeObservation::TradeProperty> items_;std::set<std::uint64_t> night_dialogues_;
    static void Check(bool v,const std::string& why){if(!v)throw std::runtime_error(why);}
public:
    explicit Impl(std::filesystem::path out):out_(std::move(out)){}
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){
        const auto view=o.presentation->InnSelector();const bool prompt=o.presentation->ActivePromptOrder()!=0;
        const bool changed=last_!=stage_;if(changed){last_=stage_;start_=frame;}
        if(changed||frame%60==0){std::ofstream f(out_/"inn-progress.json");f<<"{\"stage\":"<<stage_<<",\"frame\":"<<frame<<",\"state\":"<<o.game_state<<",\"area\":\""<<o.area<<"\",\"story\":"<<o.story<<",\"inn\":"<<o.inn_visible<<",\"prompt\":"<<prompt<<",\"money\":"<<o.inventory_money<<",\"event_finished\":"<<o.inn_event_finished<<",\"unlocked\":"<<o.inn_player_unlocked<<",\"hud\":"<<o.inn_hud_visible<<",\"actor\":["<<o.inn_actor_position[0]<<','<<o.inn_actor_position[1]<<','<<o.inn_actor_position[2]<<"]}";}
        Check(frame-start_<(stage_==2?300u:1200u),"Inn workflow stalled at "+std::to_string(stage_));if(frame<due_)return false;
        const auto key=[&](unsigned k,unsigned scan){QueueSmokeKey(o.window,k,scan);due_=frame+2;};
        const auto held=[&](unsigned k,unsigned scan,bool down){Check(PostMessageW(o.window,down?WM_KEYDOWN:WM_KEYUP,k,(down?1u:0xc0000001u)|(scan<<16))!=FALSE,"Inn ordinary held key");due_=frame+(down?5:2);};
        const auto click=[&](std::array<float,4> r,bool cancel=false){RECT c{};Check(GetClientRect(o.window,&c)!=FALSE,"Inn client");const auto scale=std::min(c.right/800.f,c.bottom/600.f);const int x=int((c.right-800*scale)/2+(r[0]+r[2]*.5f)*scale),y=int((c.bottom-600*scale)/2+(r[1]+r[3]*.5f)*scale);const auto point=unsigned((y<<16)|x);
            for(unsigned m:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&m==WM_LBUTTONUP)Check(PostMessageW(o.window,WM_CANCELMODE,0,0)!=FALSE,"Inn cancel");Check(PostMessageW(o.window,m,m==WM_LBUTTONDOWN?MK_LBUTTON:0,point)!=FALSE,"Inn ordinary pointer");}due_=frame+2;};
        if(o.presentation->TutorialVisible()){key(VK_RETURN,28);return false;}
        if(o.dialogue&&o.dialog){const auto d=o.dialog->View();if(stage_>=12&&o.area=="CN03Y")night_dialogues_.insert(d.id);if(stage_>=12&&!std::filesystem::exists(out_/"inn-night-dialogue.rgba"))capture(out_/"inn-night-dialogue.rgba");key(VK_RETURN,28);return false;}
        const auto unchanged=[&]{Check(o.trade_items==items_&&o.inventory_money==money_,"cancelled Inn changed actual inventory/money");};
        const auto verify=[&]{Check(o.inn_visible&&view&&view->Presented()&&o.inn_legacy_absent&&o.game_state==10&&o.inn_wait&&o.inn_event_suspended&&!o.inn_player_unlocked&&!o.inn_hud_visible,"Inn original NPC must remain suspended/locked in actual state10");};
        if(stage_==0&&o.inn_entry_prepared&&o.scene&&o.game_state==1){Check(o.world=="Q04"&&o.area=="Q04C"&&o.story==50300,"Inn requires source ChenZhou checkpoint");items_=o.trade_items;money_=o.inventory_money;held('W',17,true);stage_=1;}
        else if(stage_==1){held('W',17,false);stage_=2;}
        else if(stage_==2&&o.area=="CN03"&&o.scene&&o.game_state==1&&o.inn_npc_prepared&&o.inn_player_unlocked){unchanged();capture(out_/"inn-room-entry.rgba");held(VK_SPACE,57,true);stage_=3;}
        else if(stage_==3){held(VK_SPACE,57,false);stage_=4;}
        else if(stage_==4&&o.inn_visible){verify();unchanged();key(VK_ESCAPE,1);stage_=5;}
        else if(stage_==5&&o.scene&&o.game_state==1&&o.inn_event_finished&&o.inn_player_unlocked){unchanged();Check(!o.inn_visible&&o.inn_result==0&&o.inn_hud_visible&&!o.inn_wait&&!view->Snapshot().document_open,"Inn Escape continuation/retirement");held(VK_SPACE,57,true);stage_=6;}
        else if(stage_==6){held(VK_SPACE,57,false);stage_=7;}
        else if(stage_==7&&o.inn_visible){verify();unchanged();click(view->Rectangle("BtnSettle"),true);stage_=8;}
        else if(stage_==8){verify();unchanged();Check(!prompt,"cancelled Inn settle opened confirmation");capture(out_/"inn-open.rgba");click(view->Rectangle("BtnSettle"));stage_=9;}
        else if(stage_==9&&prompt){unchanged();Check(!o.inn_visible&&o.inn_result==1,"Inn settle must reach original confirmation");capture(out_/"inn-pay-confirm.rgba");key(VK_ESCAPE,1);stage_=10;}
        else if(stage_==10&&o.scene&&o.game_state==1&&o.inn_event_finished&&o.inn_player_unlocked&&!prompt){unchanged();held(VK_SPACE,57,true);stage_=11;}
        else if(stage_==11){held(VK_SPACE,57,false);stage_=12;}
        else if(stage_==12&&o.inn_visible){verify();unchanged();click(view->Rectangle("BtnSettle"));stage_=13;}
        else if(stage_==13&&prompt){unchanged();key(VK_RETURN,28);stage_=14;}
        else if(stage_==14){
            Check(o.trade_items==items_,"Inn payment changed property inventory");
            if(o.inventory_money==money_){Check(o.story==50300,"Inn changed story before payment");return false;}
            Check(o.inventory_money==money_-300,"original 50300 Inn must charge exactly300");stage_=15;
        }
        else if(stage_==15&&o.scene&&o.game_state==1&&o.area=="Q04CY"&&o.story==50400&&o.inn_player_unlocked&&!prompt&&!o.dialogue&&!o.loading){
            Check(o.inventory_money==money_-300&&o.trade_items==items_&&!o.inn_visible&&!o.inn_wait&&o.inn_hud_visible,"original paid Inn/night result differs");
            Check(!view||!view->Snapshot().document_open,"Inn night scene retains selector document");if(++scene_frames_<30)return false;capture(out_/"inn-night-scene.rgba");
            std::ofstream f(out_/"gameplay.json");f<<"{\"status\":\"passed\",\"scope\":\"original Q04 Inn NPC cancellation, payment and night transition\",\"menu_backend\":\"rmlui\",\"load_backend\":\"rmlui\",\"loading_backend\":\"rmlui\",\"inn_backend\":\"rmlui\",\"legacy_layout_absent\":true,\"ordinary_input\":true,\"source_geometry_component_verified\":true,\"bounded_actor_positioning\":true,\"natural_npc_flow\":false,\"original_npc_interaction\":true,\"modal_state10\":true,\"cancel_preserves_inventory\":true,\"settle_pointer_cancel\":true,\"payment_confirmation_cancel\":true,\"actual_room_service\":true,\"original_script_wait\":true,\"document_release\":true,\"money_before\":"<<money_<<",\"money_after\":"<<o.inventory_money<<",\"cost\":300,\"night_dialogue_presentations\":"<<night_dialogues_.size()<<",\"story\":"<<o.story<<",\"area\":\""<<o.area<<"\",\"post_action_scene_frames\":"<<scene_frames_<<",\"frames\":"<<frame<<",\"all_ui_migrated\":false,\"full_game_teardown\":false}";Check(bool(f),"Inn game receipt");return true;
        }
        return false;
    }
};
NativeInnSmoke::NativeInnSmoke(std::filesystem::path out):impl_(std::make_unique<Impl>(std::move(out))){}
NativeInnSmoke::~NativeInnSmoke()=default;
bool NativeInnSmoke::Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){return impl_->Observe(o,frame,capture);}
}
