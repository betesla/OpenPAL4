#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "native_trade_smoke.h"
#include "native_trade_task_smoke.h"
#include "native_smoke_observation.h"
#include "ui/game/control_page_view.h"
#include <algorithm>
#include <fstream>
namespace pal4::rmlui::test {
class NativeTradeSmoke::Impl final {
    std::filesystem::path out_;unsigned stage_{},last_{~0u},start_{},due_{},scene_frames_{},row_{},sequence_{};
    NativeTradeTaskSmoke task_;
    int money_{},proceeds_{};std::map<unsigned,NativeSmokeObservation::TradeProperty> before_,after_;
    static void Check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
public:
    explicit Impl(std::filesystem::path out):out_(std::move(out)),task_(out_){}
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){
        const auto view=o.presentation->Trade(),selector=o.presentation->ShopSelector();
        if(o.trade_selector_visible)Check(o.trade_selector_legacy_absent,"actual Trade selector must not create any old DLL controls");
        const bool visible=view&&view->Presented(),prompt=o.presentation->ActivePromptOrder()!=0;
        const bool changed=last_!=stage_;if(changed){last_=stage_;start_=frame;}
        if(changed||frame%60==0){std::ofstream f(out_/"trade-progress.json");f<<"{\"stage\":"<<stage_<<",\"frame\":"<<frame<<",\"state\":"<<o.game_state<<",\"trade_state\":"<<o.trade_state<<",\"visible\":"<<visible<<",\"selector\":"<<o.trade_selector_visible<<",\"prompt\":"<<prompt<<",\"event_suspended\":"<<o.trade_event_suspended<<",\"event_finished\":"<<o.trade_event_finished<<",\"wait\":"<<o.trade_script_wait<<",\"player_unlocked\":"<<o.trade_player_unlocked<<",\"hud\":"<<o.trade_hud_visible<<"}";}
        Check(stage_==20||frame-start_<200,"Trade workflow stalled at "+std::to_string(stage_));if(frame<due_)return false;
        const auto key=[&](unsigned k,unsigned scan){QueueSmokeKey(o.window,k,scan);due_=frame+2;};
        const auto click=[&](const std::array<float,4>& r,bool cancel=false){
            RECT c{};Check(GetClientRect(o.window,&c)!=FALSE,"Trade client size");const float scale=std::min(c.right/800.f,c.bottom/600.f);
            const int x=int((c.right-800*scale)/2+(r[0]+r[2]*.5f)*scale),y=int((c.bottom-600*scale)/2+(r[1]+r[3]*.5f)*scale);
            const auto point=unsigned((y<<16)|x);
            for(unsigned m:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){
                if(cancel&&m==WM_LBUTTONUP)Check(PostMessageW(o.window,WM_CANCELMODE,0,0)!=FALSE,"Trade cancel input");
                Check(PostMessageW(o.window,m,m==WM_LBUTTONDOWN?MK_LBUTTON:0,point)!=FALSE,"Trade queued pointer");
            }due_=frame+2;
        };
        if(o.presentation->TutorialVisible()){key(VK_RETURN,28);return false;}
        const auto verify=[&]{Check(visible&&o.trade_active&&o.game_state==4&&o.trade_state==1&&o.trade_legacy_absent&&o.trade_geometry&&!o.trade_selector_visible,"Trade production source presentation/global route mismatch");};
        const auto unchanged=[&]{Check(o.trade_items==before_&&o.inventory_money==money_,"cancelled Trade changed actual inventory/money");};
        const auto committed=[&]{Check(o.trade_items==after_&&o.inventory_money==money_+proceeds_,"Trade actual sale differs from source count/proceeds");};
        if(stage_==0&&o.scene&&o.game_state==1&&o.trade_npc_prepared){Check(o.world=="Q02"&&o.story==20300,"Trade NPC fixture requires source Q02 checkpoint");before_=o.trade_items;money_=o.inventory_money;Check(PostMessageW(o.window,WM_KEYDOWN,VK_SPACE,1u|(57u<<16))!=FALSE,"Trade NPC Space down");due_=frame+5;stage_=100;}
        else if(stage_==100){Check(PostMessageW(o.window,WM_KEYUP,VK_SPACE,0xc0000001u|(57u<<16))!=FALSE,"Trade NPC Space up");due_=frame+2;stage_=1;}
        else if(stage_==1&&o.trade_selector_visible){unchanged();Check(o.trade_active&&o.game_state==4&&o.trade_state==0&&selector&&selector->Presented()&&o.trade_event_suspended&&o.trade_script_wait&&!o.trade_player_unlocked&&!o.trade_hud_visible,"original NPC event must remain suspended/locked in Trade selector");capture(out_/"trade-selector.rgba");click(selector->Rectangle("BtnSellProp"),true);stage_=3;}
        else if(stage_==3){unchanged();Check(o.trade_selector_visible&&!visible,"cancelled selector opened Trade");click(selector->Rectangle("BtnSellProp"));stage_=4;}
        else if(stage_==4&&visible){
            verify();unchanged();const auto s=view->ListSnapshot("List");bool found{};
            for(const auto& q:s.quantities){const auto& r=s.rows.at(q.row);const auto& quantity=r.cells.at(q.column).quantity;
                Check(quantity.has_value(),"Trade quantity cell missing state");
                if(quantity->maximum>0&&before_.contains(r.key)&&before_.at(r.key).unit_proceeds>0){row_=q.row;sequence_=r.key;proceeds_=before_.at(sequence_).unit_proceeds;
                    Check(quantity->value==0&&r.cells.at(2).text==std::to_string(before_.at(sequence_).count)&&r.cells.at(3).text==std::to_string(proceeds_),"Trade source inventory/price row mismatch");
                    auto box=q.increase;const auto list=view->Rectangle("List");box[0]+=list[0];box[1]+=list[1];capture(out_/"trade-sell-open.rgba");{std::ofstream log(out_/"trade-quantity-input.json");log<<"{\"row\":"<<row_<<",\"scroll\":"<<s.scroll<<",\"x\":"<<box[0]+box[2]*.5f<<",\"y\":"<<box[1]+box[3]*.5f<<",\"hit\":\""<<view->HitControl(box[0]+box[2]*.5f,box[1]+box[3]*.5f)<<"\"}";}click(box);found=true;break;}}
            Check(found,"archive has no visible sellable property in initial category");stage_=5;
        }
        else if(stage_==5){verify();unchanged();const auto s=view->ListSnapshot("List");capture(out_/"trade-quantity-after.rgba");Check(s.rows.at(row_).cells.at(1).quantity->value==1,"ordinary Trade quantity click must select exactly one; value="+std::to_string(s.rows.at(row_).cells.at(1).quantity->value));Check(view->Snapshot().controls.at("StaticNeedMoney").text==std::to_string(proceeds_),"Trade source total not published");key(VK_RETURN,28);stage_=6;}
        else if(stage_==6&&prompt){verify();unchanged();capture(out_/"trade-sell-confirm.rgba");key(VK_ESCAPE,1);stage_=7;}
        else if(stage_==7&&!prompt){verify();unchanged();key(VK_RETURN,28);stage_=8;}
        else if(stage_==8&&prompt){unchanged();key(VK_RETURN,28);stage_=9;}
        else if(stage_==9){verify();after_=before_;auto& item=after_.at(sequence_);Check(item.count>0,"Trade original count");if(!--item.count)after_.erase(sequence_);committed();Check(prompt,"actual Trade success must show result");capture(out_/"trade-sold.rgba");key(VK_RETURN,28);stage_=10;}
        else if(stage_==10&&!prompt){verify();committed();key(VK_ESCAPE,1);stage_=11;}
        else if(stage_==11&&o.trade_selector_visible){committed();Check(o.trade_active&&o.trade_state==0&&!visible&&o.trade_event_suspended&&o.trade_script_wait&&!o.trade_player_unlocked,"Trade close must return selector while original NPC script waits");Check(!view||!view->Snapshot().document_open,"Trade close retained document");if(view){(void)view->ListSnapshot("List");Check(!view->Snapshot().document_open,"closed Trade observation reopened document");}click(selector->Rectangle("BtnSellProp"));stage_=12;}
        else if(stage_==12&&visible){verify();committed();const auto s=view->ListSnapshot("List");for(const auto& r:s.rows)for(const auto& c:r.cells)if(c.quantity)Check(c.quantity->value==0,"Trade reopen retained old quantity");Check(view->Snapshot().controls.at("StaticMoney").text==std::to_string(money_+proceeds_),"reopened Trade money stale");capture(out_/"trade-reopened.rgba");click(view->Rectangle("BtnCancel"));stage_=13;}
        else if(stage_==13&&o.trade_selector_visible){committed();Check(!visible&&o.trade_state==0,"Trade cancel button did not return selector");click(selector->Rectangle("BtnExit"));stage_=14;}
        else if(stage_==14&&o.scene&&o.game_state==1&&o.trade_event_finished){
            committed();Check(!visible&&!o.trade_active&&!o.trade_selector_visible&&o.trade_state==2&&!prompt,"Trade selector exit did not restore actual Scene state");
            Check((!view||!view->Snapshot().document_open)&&(!selector||!selector->Snapshot().document_open),"Trade Scene return retained documents");
            Check(!o.trade_script_wait&&o.trade_player_unlocked&&o.trade_hud_visible&&o.trade_npc_restored,"original func5001 did not retire wait/reset NPC/unlock player/restore HUD");
            if(++scene_frames_<30)return false;capture(out_/"trade-scene.rgba");stage_=20;return false;
        }
        else if(stage_==20&&task_.Observe(o,frame,capture)){
            committed();std::ofstream f(out_/"gameplay.json");
            f<<"{\"status\":\"passed\",\"scope\":\"actual Q02 NPC Trade property sale and original script return\",\"menu_backend\":\"rmlui\",\"load_backend\":\"rmlui\",\"loading_backend\":\"rmlui\",\"trade_backend\":\"rmlui\",\"ordinary_input\":true,\"source_geometry\":true,\"actual_sale\":true,\"cancel_preserves_inventory\":true,\"selector_pointer_cancel\":true,\"selector_legacy_layout_absent\":true,\"legacy_layout_absent\":true,\"quantity_and_total\":true,\"document_release\":true,\"reopen\":true,\"game_state_return\":true,\"original_npc_interaction\":true,\"bounded_actor_positioning\":true,\"natural_npc_flow\":false,\"script_wait_verified\":true,\"original_task_no_yes\":true,\"original_npc_restored\":true,\"player_and_hud_restored\":true,\"sequence\":"<<sequence_<<",\"item\":"<<before_.at(sequence_).id<<",\"count_before\":"<<before_.at(sequence_).count<<",\"count_after\":"<<(after_.contains(sequence_)?after_.at(sequence_).count:0)<<",\"money_before\":"<<money_<<",\"money_after\":"<<o.inventory_money<<",\"source_unit_proceeds\":"<<proceeds_<<",\"post_action_scene_frames\":"<<scene_frames_<<",\"frames\":"<<frame<<",\"all_ui_migrated\":false,\"full_game_teardown\":false}";
            Check(bool(f),"Trade gameplay receipt");return true;
        }
        return false;
    }
};
NativeTradeSmoke::NativeTradeSmoke(std::filesystem::path out):impl_(std::make_unique<Impl>(std::move(out))){}
NativeTradeSmoke::~NativeTradeSmoke()=default;
bool NativeTradeSmoke::Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){return impl_->Observe(o,frame,capture);}
}
