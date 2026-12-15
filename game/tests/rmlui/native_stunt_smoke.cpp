#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "native_stunt_smoke.h"
#include <algorithm>
#include "native_smoke_observation.h"
#include "ui/game/control_page_view.h"
#include "ui/game/popup_menu_view.h"
#include "ui/game/role_selector_view.h"
#include <filesystem>
#include <fstream>
namespace pal4::rmlui::test {
// This gate consumes only skills, rage and inventory restored from the archive.
// It never learns a skill, seeds a resource or invokes an action owner directly.
class NativeStuntSmoke::Impl final {
    std::filesystem::path output_;
    unsigned stage_{},last_{~0u},start_{},due_{},roles_{},caster_{~0u},scene_frames_{};
    ObservedStuntRow skill_{};
    std::array<std::array<int,3>,4> stats_{},before_{};
    std::array<std::map<unsigned,int>,4> collections_;
    std::array<std::vector<unsigned>,4> party_stunts_;
    std::map<unsigned,unsigned> inventory_;
    int money_{};bool effect_{};unsigned casts_{},keyboard_casts_{};
    std::map<unsigned,unsigned> before_inventory_;
    static void Check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
public:
    explicit Impl(std::filesystem::path out):output_(std::move(out)){}
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){
        const auto view=o.presentation->Magic();const auto popup=o.presentation->PopupMenu();const auto selector=o.presentation->RoleSelector();
        const bool menu=popup&&popup->Presented();
        if(last_!=stage_){last_=stage_;start_=frame;std::ofstream f(output_/"stunt-progress.json");f<<"{\"stage\":"<<stage_<<",\"frame\":"<<frame<<",\"role\":"<<o.magic_character<<",\"candidate\":"<<skill_.key<<",\"popup\":"<<menu<<",\"selector\":"<<o.selector_visible<<"}";}
        Check(frame-start_<180,"Stunt actual game flow stalled");if(frame<due_)return false;
        const auto key=[&](unsigned vk,unsigned scan){QueueSmokeKey(o.window,vk,scan);due_=frame+2;};
        const auto click=[&](const std::array<float,4>& r,bool cancel=false){RECT c{};Check(GetClientRect(o.window,&c)!=FALSE,"Stunt client size");const float scale=std::min(c.right/800.f,c.bottom/600.f);const int x=int((c.right-800*scale)/2+(r[0]+r[2]/2)*scale),y=int((c.bottom-600*scale)/2+(r[1]+r[3]/2)*scale);const auto p=unsigned((y<<16)|x);for(unsigned m:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&m==WM_LBUTTONUP)Check(PostMessageW(o.window,WM_CANCELMODE,0,0)!=FALSE,"Stunt cancel input");Check(PostMessageW(o.window,m,m==WM_LBUTTONDOWN?MK_LBUTTON:0,p)!=FALSE,"Stunt mouse input");}due_=frame+2;};
        const auto unchanged=[&]{Check(o.magic_stats==stats_&&o.magic_collections==collections_&&o.magic_party_stunts==party_stunts_&&o.stunt_inventory==inventory_&&o.inventory_money==money_,"Stunt browsing/cancel changed game data");};
        const auto verify=[&]{Check(o.magic_visible&&o.magic_legacy_hidden&&o.magic_legacy_absent&&o.magic_geometry&&o.magic_values_valid,"Stunt source presentation mismatch");};
        if(stage_==0&&o.scene&&o.game_state==1){key(VK_F4,62);stage_=1;}
        else if(stage_==1&&o.magic_visible){verify();before_=stats_=o.magic_stats;collections_=o.magic_collections;party_stunts_=o.magic_party_stunts;before_inventory_=inventory_=o.stunt_inventory;money_=o.inventory_money;click(view->Rectangle("BtnStunt"));stage_=2;}
        else if(stage_==2&&o.magic_category==0){verify();unchanged();std::ofstream log(output_/"stunt-archive-skills.jsonl",std::ios::app);
            for(const auto& row:o.stunt_rows){log<<"{\"role\":"<<o.magic_character<<",\"key\":"<<row.key<<",\"kind\":"<<row.kind<<",\"rage\":"<<o.magic_stats[o.magic_character][2]<<",\"rage_cost\":"<<row.rage_cost<<",\"effect\":"<<row.effect<<",\"target\":"<<row.target_type<<",\"usable\":"<<(row.usable?"true":"false")<<"}\n";if(caster_==~0u&&row.usable&&row.kind==2){caster_=o.magic_character;skill_=row;}}
            if(++roles_<4){click(view->Rectangle("BtnRight"));return false;}Check(caster_!=~0u,"archive has no legitimately usable menu Stunt; inspect stunt-archive-skills.jsonl");stage_=3;}
        else if(stage_==3){verify();unchanged();if(o.magic_character!=caster_){click(view->Rectangle("BtnRight"));return false;}capture(output_/"stunt-before.rgba");click(view->Rectangle("BtnStunt"+std::to_string(skill_.row)),true);stage_=4;}
        else if(stage_==4){unchanged();Check(!menu,"cancelled Stunt row opened action");click(view->Rectangle("BtnStunt"+std::to_string(skill_.row)));stage_=5;}
        else if(stage_==5&&menu){unchanged();Check(popup->Snapshot().entries.size()==1&&popup->Snapshot().entries[0].enabled,"legitimate Stunt popup policy");capture(output_/"stunt-popup.rgba");click(popup->Rectangle(0),true);stage_=6;}
        else if(stage_==6){unchanged();Check(menu&&!o.selector_visible,"cancelled Stunt action changed modal state");click(popup->Rectangle(0));stage_=7;}
        else if(stage_==7&&o.selector_visible){unchanged();capture(output_/"stunt-selector.rgba");key(VK_ESCAPE,1);stage_=8;}
        else if(stage_==8&&!o.selector_visible){unchanged();click(view->Rectangle("BtnStunt"+std::to_string(skill_.row)));stage_=9;}
        else if(stage_==9&&menu){click(popup->Rectangle(0));stage_=10;}
        else if(stage_==10&&o.selector_visible){unchanged();unsigned card=~0u;for(unsigned i=0;i<o.selector_cards;++i)if(o.selector_roles[i]==1)card=i;Check(card!=~0u,"Stunt fixture needs the injured canonical role1");click(selector->Rectangle("BtnRole"+std::to_string(card)),true);stage_=11;}
        else if(stage_==11){unchanged();Check(o.selector_visible,"cancelled Stunt target closed selector");unsigned card=~0u;for(unsigned i=0;i<o.selector_cards;++i)if(o.selector_roles[i]==1)card=i;Check(card!=~0u,"Stunt target disappeared");click(selector->Rectangle("BtnRole"+std::to_string(card)));stage_=12;}
        else if(stage_==12){Check(o.magic_collections==collections_&&o.magic_party_stunts==party_stunts_,"Stunt changed learned Magic/Stunt values");
            auto expected_inventory=inventory_;for(unsigned i=0;i<skill_.item_ids.size();++i){const auto id=skill_.item_ids[i];if(!id||!skill_.item_counts[i])continue;Check(expected_inventory.contains(id)&&expected_inventory.at(id)>=unsigned(skill_.item_counts[i]),"Stunt source item budget changed");expected_inventory[id]-=unsigned(skill_.item_counts[i]);if(!expected_inventory[id])expected_inventory.erase(id);}Check(o.stunt_inventory==expected_inventory,"Stunt did not consume only original item costs");
            Check(o.inventory_money==std::max(0,money_-skill_.counter_cost),"Stunt original counter cost");
            for(unsigned i=0;i<4;++i){Check(o.magic_stats[i][2]==stats_[i][2]-(i==caster_?skill_.rage_cost:0),"Stunt original rage cost/other-role rage");if(skill_.target_type!=3&&i!=1)Check(o.magic_stats[i][0]==stats_[i][0]&&o.magic_stats[i][1]==stats_[i][1],"single-target Stunt changed another role");effect_|=o.magic_stats[i][0]>stats_[i][0]||o.magic_stats[i][1]>stats_[i][1];}
            Check(effect_,"actual Stunt did not recover HP/MP on any original target");stats_=o.magic_stats;inventory_=expected_inventory;money_=o.inventory_money;++casts_;
            if(casts_==1)capture(output_/"stunt-effect.rgba");
            if(stats_[caster_][2]>=skill_.rage_cost){Check(casts_<20,"Stunt original rage cost must eventually exhaust restored budget");unsigned card=~0u;for(unsigned i=0;i<o.selector_cards;++i)if(o.selector_roles[i]==1)card=i;Check(card!=~0u,"Stunt repeat target disappeared");if(casts_==1&&skill_.target_type==3){key(VK_RETURN,28);++keyboard_casts_;}else click(selector->Rectangle("BtnRole"+std::to_string(card)));return false;}
            capture(output_/"stunt-rage-exhausted.rgba");key(VK_RETURN,28);stage_=15;}
        else if(stage_==15&&o.presentation->ActivePromptOrder()){unchanged();capture(output_/"stunt-insufficient-rage.rgba");key(VK_RETURN,28);stage_=16;}
        else if(stage_==16&&!o.presentation->ActivePromptOrder()){unchanged();Check(o.selector_visible,"Stunt failed cast must retain selector");key(VK_ESCAPE,1);stage_=13;}
        else if(stage_==13&&!o.selector_visible){unchanged();click(view->Rectangle("BtnStunt"+std::to_string(skill_.row)));stage_=17;}
        else if(stage_==17&&menu){unchanged();Check(popup->Snapshot().entries.size()==1&&!popup->Snapshot().entries[0].enabled,"exhausted Stunt popup must be disabled");capture(output_/"stunt-disabled-popup.rgba");key(VK_RETURN,28);stage_=18;}
        else if(stage_==18){unchanged();Check(!menu&&!o.selector_visible,"empty enabled-navigation Stunt menu must close without dispatch");key(VK_ESCAPE,1);stage_=14;}
        else if(stage_==14){if(o.magic_visible||o.game_state==2){key(VK_ESCAPE,1);return false;}if(o.scene&&o.game_state==1){unchanged();if(++scene_frames_<30)return false;Check(!view||!view->Snapshot().document_open,"Stunt document retained after Scene return");capture(output_/"stunt-scene.rgba");std::ofstream f(output_/"gameplay.json");f<<"{\"status\":\"passed\",\"scope\":\"actual archived Stunt popup, costs and effect\",\"menu_backend\":\"rmlui\",\"load_backend\":\"rmlui\",\"loading_backend\":\"rmlui\",\"stunt_backend\":\"rmlui\",\"ordinary_input\":true,\"cancel_preserves_game_data\":true,\"actual_stunt_effect\":true,\"original_rage_cost\":true,\"original_inventory_cost\":true,\"stunt_key\":"<<skill_.key<<",\"effect_key\":"<<skill_.effect<<",\"caster\":"<<caster_<<",\"rage_before\":"<<before_[caster_][2]<<",\"rage_after\":"<<stats_[caster_][2]<<",\"rage_cost\":"<<skill_.rage_cost<<",\"target_hp_before\":"<<before_[1][0]<<",\"target_hp_after\":"<<stats_[1][0]<<",\"target_mp_before\":"<<before_[1][1]<<",\"target_mp_after\":"<<stats_[1][1]<<",\"actual_cast_count\":"<<casts_<<",\"keyboard_cast_count\":"<<keyboard_casts_<<",\"late_insufficient_rage\":true,\"disabled_after_exhaustion\":true,\"consumed_items\":[";bool comma{};for(unsigned i=0;i<skill_.item_ids.size();++i){const auto id=skill_.item_ids[i];if(!id||!skill_.item_counts[i])continue;if(comma)f<<',';comma=true;f<<"{\"id\":"<<id<<",\"cost_per_cast\":"<<skill_.item_counts[i]<<",\"before\":"<<before_inventory_.at(id)<<",\"after\":"<<(inventory_.contains(id)?inventory_.at(id):0)<<"}";}f<<"],\"document_release\":true,\"post_action_scene_frames\":"<<scene_frames_<<",\"frames\":"<<frame<<",\"all_ui_migrated\":false,\"full_game_teardown\":false}";Check(bool(f),"Stunt receipt");return true;}}
        return false;
    }
};
NativeStuntSmoke::NativeStuntSmoke(std::filesystem::path out):impl_(std::make_unique<Impl>(std::move(out))){}
NativeStuntSmoke::~NativeStuntSmoke()=default;
bool NativeStuntSmoke::Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){return impl_->Observe(o,frame,capture);}

}
