#pragma once
#include "native_smoke_observation.h"
#include "ui/game/control_page_view.h"
#include "ui/game/role_selector_view.h"
#include "ui/game/popup_menu_view.h"
#include <filesystem>
#include <fstream>
namespace pal4::rmlui::test {
// Ordinary queued game input only. Read-only observations never seed skills.
class NativeMagicSmoke final {
    std::filesystem::path output_;
    unsigned stage_{},last_{~0u},start_{},due_{},category_{},role_{},scene_frames_{};
    unsigned arrow_count_{};
    unsigned learn_key_{},learn_row_{},learn_amount_{},cast_row_{},target_{};int cast_cost_{},hp_before_{},hp_after_{};
    std::array<std::map<unsigned,int>,4> collections_;
    std::array<std::vector<unsigned>,4> party_stunts_;
    std::array<std::array<int,3>,4> stats_{};
    static void Check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
public:
    explicit NativeMagicSmoke(std::filesystem::path out):output_(std::move(out)){}
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){
        const auto view=o.presentation->Magic();
        if(last_!=stage_){last_=stage_;start_=frame;std::ofstream p(output_/"magic-progress.json");p<<"{\"stage\":"<<stage_<<",\"frame\":"<<frame<<",\"visible\":"<<o.magic_visible<<",\"category\":"<<o.magic_category<<",\"role\":"<<o.magic_character<<"}";}
        Check(frame-start_<180,"Magic game smoke stalled");if(frame<due_)return false;
        const auto key=[&](unsigned k,unsigned s){QueueSmokeKey(o.window,k,s);due_=frame+2;};
        const auto click=[&](const std::array<float,4>& r,bool cancel=false){RECT c{};Check(GetClientRect(o.window,&c)!=FALSE,"Magic client size");const float scale=std::min(c.right/800.f,c.bottom/600.f);const int x=int((c.right-800*scale)/2+(r[0]+r[2]/2)*scale),y=int((c.bottom-600*scale)/2+(r[1]+r[3]/2)*scale);const auto point=unsigned((y<<16)|x);for(unsigned m:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&m==WM_LBUTTONUP)Check(PostMessageW(o.window,WM_CANCELMODE,0,0)!=FALSE,"Magic pointer cancel");Check(PostMessageW(o.window,m,m==WM_LBUTTONDOWN?MK_LBUTTON:0,point)!=FALSE,"Magic mouse input");}due_=frame+2;};
        const auto verify=[&]{if(!o.magic_visible||!o.magic_legacy_hidden||!o.magic_legacy_absent||!o.magic_geometry||!o.magic_values_valid)throw std::runtime_error("Magic live validation: hidden="+std::to_string(o.magic_legacy_hidden)+" geometry="+std::to_string(o.magic_geometry)+" values="+std::to_string(o.magic_values_valid)+" "+o.magic_geometry_error);};
        const auto unchanged=[&]{Check(o.magic_collections==collections_&&o.magic_party_stunts==party_stunts_&&o.magic_stats==stats_,"Magic browsing changed actual skill/stat state");};
        constexpr const char* categories[]{"BtnStunt","BtnMagicWater","BtnMagicFire","BtnMagicThunder","BtnMagicAir","BtnMagicEarth"};
        if(stage_==0&&o.scene&&o.game_state==1){key(VK_F4,62);stage_=1;}
        else if(stage_==1&&o.magic_visible){verify();role_=o.magic_character;collections_=o.magic_collections;party_stunts_=o.magic_party_stunts;stats_=o.magic_stats;capture(output_/"magic-open.rgba");click(view->Rectangle("BtnMagicWater"),true);stage_=101;}
        else if(stage_==101){verify();unchanged();Check(o.magic_category==0&&o.magic_navigation==1,"cancelled Water release must track without activation");key(VK_ESCAPE,1);stage_=102;}
        else if(stage_==102){verify();unchanged();Check(o.magic_navigation==1,"Water release index lost before keyboard activation");key(VK_RETURN,28);stage_=103;}
        else if(stage_==103&&o.magic_category==1){verify();unchanged();stage_=2;}
        else if(stage_==2){click(view->Rectangle(categories[category_]));stage_=3;}
        else if(stage_==3&&o.magic_category==category_){verify();unchanged();Check(o.magic_navigation==category_,"ordinary Magic category release tracking");capture(output_/("magic-category-"+std::to_string(category_)+".rgba"));if(++category_<6)stage_=2;else{click(view->Rectangle("BtnRight"));stage_=4;}}
        else if(stage_==4){verify();unchanged();if(++arrow_count_<4){click(view->Rectangle("BtnRight"));return false;}Check(o.magic_character==role_,"four Magic role arrows did not restore original caster");click(view->Rectangle("BtnRight"));stage_=19;}
        else if(stage_==19&&o.magic_character!=role_){verify();unchanged();click(view->Rectangle("BtnLeft"));stage_=5;}
        else if(stage_==5&&o.magic_character==role_){verify();unchanged();click(view->Rectangle("BtnMagicWater"));stage_=9;}
        else if(stage_==9&&o.magic_category==1){verify();unchanged();bool healer{};for(const auto& row:o.magic_rows){if(row.enabled&&row.value<int(row.threshold)&&!learn_key_){learn_key_=row.key;learn_row_=row.row;learn_amount_=row.threshold;}if(row.key==5001&&row.enabled&&row.value>=int(row.threshold)){healer=true;cast_row_=row.row;cast_cost_=row.cost;}}Check(healer&&learn_key_,"M19 Magic fixture needs legitimate healing and learning actions");click(view->Rectangle("BtnMagicPoint"+std::to_string(learn_row_)),true);stage_=10;}
        else if(stage_==10){unchanged();click(view->Rectangle("BtnMagicPoint"+std::to_string(learn_row_)));stage_=11;}
        else if(stage_==11){auto expected=collections_;expected[role_][learn_key_]+=int(learn_amount_);Check(o.magic_collections==expected&&o.magic_party_stunts==party_stunts_&&o.magic_stats==stats_,"Magic learning must add exactly original threshold to only selected role/key");Check(o.presentation->HintVisible(),"original learning hint missing");collections_=expected;capture(output_/"magic-learned.rgba");due_=frame+130;stage_=12;}
        else if(stage_==12){Check(!o.presentation->HintVisible(),"learning hint timer failed");click(view->Rectangle("BtnMagicPoint"+std::to_string(cast_row_)));stage_=13;}
        else if(stage_==13&&o.selector_visible){unchanged();capture(output_/"magic-cast-selector.rgba");key(VK_ESCAPE,1);stage_=14;}
        else if(stage_==14&&!o.selector_visible){unchanged();click(view->Rectangle("BtnMagicPoint"+std::to_string(cast_row_)));stage_=15;}
        else if(stage_==15&&o.selector_visible){unchanged();unsigned card=~0u;for(unsigned i=0;i<o.selector_cards;++i)if(o.selector_roles[i]==1)card=i;Check(card!=~0u,"M19 injured role1 is absent");target_=1;hp_before_=stats_[target_][0];click(o.presentation->RoleSelector()->Rectangle("BtnRole"+std::to_string(card)),true);stage_=16;}
        else if(stage_==16){unchanged();Check(o.selector_visible,"cancelled Magic target closed selector");unsigned card{};for(;card<o.selector_cards;++card)if(o.selector_roles[card]==target_)break;Check(card<o.selector_cards,"Magic target disappeared");click(o.presentation->RoleSelector()->Rectangle("BtnRole"+std::to_string(card)));stage_=17;}
        else if(stage_==17){auto expected=stats_;expected[role_][1]-=cast_cost_;hp_after_=o.magic_stats[target_][0];Check(hp_after_>hp_before_,"actual Magic healing did not increase target HP");expected[target_][0]=hp_after_;Check(o.magic_stats==expected&&o.magic_collections==collections_&&o.magic_party_stunts==party_stunts_,"Magic cast cost/other player stats changed unexpectedly");stats_=expected;capture(output_/"magic-healed.rgba");key(VK_ESCAPE,1);stage_=18;}
        else if(stage_==18&&!o.selector_visible){unchanged();key(VK_ESCAPE,1);stage_=6;}
        else if(stage_==6){if(o.magic_visible||o.game_state==2){key(VK_ESCAPE,1);return false;}if(o.scene&&o.game_state==1){unchanged();Check(!view||!view->Snapshot().document_open,"Magic document retained after hide");key(VK_F4,62);stage_=7;}}
        else if(stage_==7&&o.magic_visible){verify();unchanged();Check(!o.magic_stunts.empty(),"actual Stunt rows absent");capture(output_/"magic-reopened.rgba");key(VK_RETURN,28);stage_=20;}
        else if(stage_==20){const auto popup=o.presentation->PopupMenu();if(!popup||!popup->Presented())return false;unchanged();Check(popup->Snapshot().entries.size()==1,"original Stunt action count");capture(output_/"magic-stunt-keyboard-popup.rgba");key(VK_ESCAPE,1);stage_=21;}
        else if(stage_==21){const auto popup=o.presentation->PopupMenu();if(popup&&popup->Presented())return false;unchanged();click(view->Rectangle("BtnStunt0"),true);stage_=22;}
        else if(stage_==22){const auto popup=o.presentation->PopupMenu();Check(!popup||!popup->Presented(),"cancelled Stunt row opened popup");unchanged();click(view->Rectangle("BtnStunt0"));stage_=23;}
        else if(stage_==23){const auto popup=o.presentation->PopupMenu();if(!popup||!popup->Presented())return false;unchanged();Check(popup->Snapshot().entries.size()==1,"mouse Stunt popup entries");capture(output_/"magic-stunt-mouse-popup.rgba");key(VK_ESCAPE,1);stage_=8;}
        else if(stage_==8){if(o.magic_visible||o.game_state==2){key(VK_ESCAPE,1);return false;}if(o.scene&&o.game_state==1){unchanged();if(++scene_frames_<30)return false;Check(!view||!view->Snapshot().document_open,"Magic document retained after Scene return");capture(output_/"magic-scene.rgba");std::ofstream report(output_/"gameplay.json");report<<"{\"status\":\"passed\",\"scope\":\"actual Magic learning, healing and lifecycle\",\"menu_backend\":\"rmlui\",\"load_backend\":\"rmlui\",\"loading_backend\":\"rmlui\",\"magic_backend\":\"rmlui\",\"all_categories\":true,\"source_geometry\":true,\"actual_rows_and_details\":true,\"legacy_hidden\":true,\"legacy_layout_absent\":true,\"cancel_release_keyboard\":true,\"category_release_tracking\":true,\"player_arrows\":true,\"cancel_preserves_game_data\":true,\"stunt_mouse_keyboard_popup\":true,\"four_role_cycle\":true,\"source_stunt_relative_geometry\":true,\"actual_learn\":true,\"learn_key\":"<<learn_key_<<",\"learn_threshold\":"<<learn_amount_<<",\"actual_healing\":true,\"cast_key\":5001,\"cast_cost\":"<<cast_cost_<<",\"hp_before\":"<<hp_before_<<",\"hp_after\":"<<hp_after_<<",\"document_release\":true,\"post_action_scene_frames\":"<<scene_frames_<<",\"frames\":"<<frame<<",\"all_ui_migrated\":false,\"full_game_teardown\":false}";Check(bool(report),"Magic receipt");return true;}}
        return false;
    }
};
}
