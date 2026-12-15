#pragma once
#include "native_smoke_observation.h"
#include "ui/game/inventory_view.h"
#include <filesystem>
#include <fstream>
#include <algorithm>
namespace pal4::rmlui::test {
class NativeEquipmentSmoke final {
    std::filesystem::path output_;unsigned stage_{},last_=~0u,start_{},due_{},category_{},role_{},candidate_{},candidate_category_{},slot_{},old_{},scene_frames_{};
    std::array<std::array<unsigned,6>,4> slots_{};
    std::array<std::array<unsigned,84>,4> stats_{},equipped_stats_{};
    std::map<unsigned,unsigned> inventory_;
    static void Check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
public:
    explicit NativeEquipmentSmoke(std::filesystem::path out):output_(std::move(out)){}
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){
        const auto view=o.presentation->Equipment();const auto popup=o.presentation->PopupMenu();const bool menu=popup&&popup->Presented();
        if(last_!=stage_){last_=stage_;start_=frame;std::ofstream p(output_/"equipment-progress.json");p<<"{\"stage\":"<<stage_<<",\"frame\":"<<frame<<",\"visible\":"<<o.equipment_visible<<",\"category\":"<<o.equipment_category<<",\"role\":"<<o.equipment_character<<",\"popup\":"<<menu<<",\"candidate\":"<<candidate_<<"}";}
        Check(frame-start_<180,"actual Equipment flow stalled");if(frame<due_)return false;
        const auto key=[&](unsigned vk,unsigned scan){QueueSmokeKey(o.window,vk,scan);due_=frame+2;};
        const auto click=[&](std::array<float,4> r,bool cancel=false){RECT client{};Check(GetClientRect(o.window,&client)!=FALSE,"Equipment client bounds");const float scale=std::min(client.right/800.f,client.bottom/600.f);
            const auto x=int((client.right-800*scale)/2+(r[0]+r[2]/2)*scale),y=int((client.bottom-600*scale)/2+(r[1]+r[3]/2)*scale);const auto point=unsigned((y<<16)|x);
            for(unsigned msg:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&msg==WM_LBUTTONUP)Check(PostMessageW(o.window,WM_CANCELMODE,0,0)!=FALSE,"Equipment cancel input");Check(PostMessageW(o.window,msg,msg==WM_LBUTTONDOWN?MK_LBUTTON:0,point)!=FALSE,"Equipment mouse input");}due_=frame+2;};
        const auto unchanged=[&]{Check(o.equipment_slots==slots_&&o.equipment_stats==stats_&&o.equipment_inventory==inventory_,"Equipment preview/cancel mutated live game data");};
        const auto verify=[&]{if(!(o.equipment_visible&&o.equipment_legacy_hidden&&o.equipment_legacy_absent&&o.equipment_geometry&&o.equipment_rows_valid&&o.equipment_details))throw std::runtime_error("Equipment live validation: hidden="+std::to_string(o.equipment_legacy_hidden)+" geometry="+std::to_string(o.equipment_geometry)+" rows="+std::to_string(o.equipment_rows_valid)+" details="+std::to_string(o.equipment_details)+" "+o.equipment_geometry_error);};
        const auto row=[&](unsigned sequence){const auto s=view->Snapshot();int target=-1;for(unsigned i=0;i<s.rows.size();++i)if(s.rows[i].sequence==sequence)target=int(i);Check(target>=0,"Equipment requested sequence absent from original list");
            if(s.hover==target)return true;key(s.hover<target?VK_DOWN:VK_UP,s.hover<target?208:200);return false;};
        constexpr unsigned slot_buttons[]{1,4,2,3,5,6};
        if(stage_==0&&o.scene&&o.game_state==1){key(VK_F3,61);stage_=1;}
        else if(stage_==1&&o.equipment_visible){verify();role_=o.equipment_character;slots_=o.equipment_slots;stats_=o.equipment_stats;inventory_=o.equipment_inventory;capture(output_/"equipment-open.rgba");const auto icon=view->Rectangle("tubiao");const auto hit=view->HitControl(icon[0]+icon[2]/2,icon[1]+icon[3]/2);Check(!hit.starts_with("Btn")&&!hit.starts_with("ImageRoleEquip"),"Equipment decorative icon overlaps action");click(icon);stage_=28;}
        else if(stage_==28){unchanged();Check(!menu&&!o.presentation->ActivePromptOrder(),"Equipment decorative click opened action");click(view->Rectangle("BtnEquipmentClass0"),true);stage_=281;}
        else if(stage_==281){verify();unchanged();Check(o.equipment_category==5&&o.equipment_navigation==1,"Equipment cancelled weapon must track source index without category change");key(VK_ESCAPE,1);stage_=282;}
        else if(stage_==282){verify();unchanged();Check(o.equipment_navigation==1,"Equipment release index lost before keyboard activation");key(VK_RETURN,28);stage_=283;}
        else if(stage_==283&&o.equipment_category==0){verify();unchanged();stage_=2;}
        else if(stage_==2){click(view->Rectangle("BtnEquipmentClass"+std::to_string(category_)));stage_=3;}
        else if(stage_==3&&o.equipment_category==category_){verify();unchanged();Check(o.equipment_navigation==(category_+1)%6,"Equipment source navigation order: recent, weapon, head, body, feet, accessory");capture(output_/("equipment-category-"+std::to_string(category_)+".rgba"));
            if(!candidate_)for(const auto& r:view->Snapshot().rows)if(!r.disabled&&!r.equipped&&o.equipment_row_slots.at(r.sequence)>0&&o.equipment_row_slots.at(r.sequence)<6){candidate_=r.sequence;candidate_category_=category_;slot_=o.equipment_row_slots.at(r.sequence);old_=slots_[role_][slot_];break;}
            if(++category_<6)stage_=2;else{Check(candidate_!=0,"Equipment archive needs an available unequipped candidate");click(view->Rectangle("BtnRightArrow"));stage_=4;}}
        else if(stage_==4&&o.equipment_character!=role_){verify();unchanged();click(view->Rectangle("BtnLeftArrow"));stage_=5;}
        else if(stage_==5&&o.equipment_character==role_){unchanged();click(view->Rectangle("BtnEquipmentClass"+std::to_string(candidate_category_)));stage_=6;}
        else if(stage_==6&&o.equipment_category==candidate_category_){verify();unchanged();if(!row(candidate_))return false;const auto s=view->Snapshot();const auto r=view->Rectangle("List");click({r[0]+10,r[1]+s.area[0]+s.hover*s.row_height-s.scroll+4,100,14},true);stage_=7;}
        else if(stage_==7){Check(!menu&&!o.presentation->ActivePromptOrder(),"cancelled Equipment row opened action");unchanged();key(VK_RETURN,28);stage_=8;}
        else if(stage_==8&&menu){Check(popup->Snapshot().entries.size()==2&&popup->Snapshot().entries[0].enabled,"Equipment original use permission");key(VK_ESCAPE,1);stage_=9;}
        else if(stage_==9&&!menu){unchanged();key(VK_RETURN,28);stage_=10;}
        else if(stage_==10&&menu){click(popup->Rectangle(0));stage_=11;}
        else if(stage_==11&&o.equipment_slots[role_][slot_]==candidate_){verify();Check(o.equipment_inventory==inventory_,"equip unexpectedly changed inventory");auto expected=slots_;expected[role_][slot_]=candidate_;Check(o.equipment_slots==expected,"equip changed another player/slot");equipped_stats_=o.equipment_stats;Check(view->IsEnabled("ImageRoleEquip"+std::to_string(slot_buttons[slot_])),"Equipment original policy disables selected unequip slot");capture(output_/"equipment-equipped.rgba");click(view->Rectangle("ImageRoleEquip"+std::to_string(slot_buttons[slot_])),true);stage_=12;}
        else if(stage_==12){Check(o.equipment_slots[role_][slot_]==candidate_&&o.equipment_stats==equipped_stats_,"cancelled Equipment slot changed equipment/stats");click(view->Rectangle("ImageRoleEquip"+std::to_string(slot_buttons[slot_])));stage_=13;}
        else if(stage_==13&&o.equipment_slots[role_][slot_]==0){auto expected=slots_;expected[role_][slot_]=0;Check(o.equipment_slots==expected&&o.equipment_inventory==inventory_,"unequip changed another slot or inventory");capture(output_/"equipment-unequipped.rgba");stage_=old_?14:18;}
        else if(stage_==14){if(!row(old_))return false;key(VK_RETURN,28);stage_=15;}
        else if(stage_==15&&menu){click(popup->Rectangle(0));stage_=16;}
        else if(stage_==16&&o.equipment_slots==slots_){Check(o.equipment_stats==stats_,"restoring original equipment did not restore 84-word player stats");stage_=18;}
        else if(stage_==18){unchanged();if(!row(candidate_))return false;key(VK_RETURN,28);stage_=19;}
        else if(stage_==19&&menu){Check(popup->Snapshot().entries[1].enabled,"Equipment original discard permission");click(popup->Rectangle(1));stage_=20;}
        else if(stage_==20&&o.presentation->ActivePromptOrder()){key(VK_ESCAPE,1);stage_=21;}
        else if(stage_==21&&!o.presentation->ActivePromptOrder()){unchanged();key(VK_RETURN,28);stage_=22;}
        else if(stage_==22&&menu){click(popup->Rectangle(1));stage_=23;}
        else if(stage_==23&&o.presentation->ActivePromptOrder()){key(VK_RETURN,28);stage_=24;}
        else if(stage_==24&&!o.presentation->ActivePromptOrder()){auto expected=inventory_;expected.erase(candidate_);Check(o.equipment_inventory==expected&&o.equipment_slots==slots_&&o.equipment_stats==stats_,"Equipment discard did not remove only selected instance");capture(output_/"equipment-discarded.rgba");stage_=25;}
        else if(stage_==25){if(o.equipment_visible||o.game_state==2){key(VK_ESCAPE,1);return false;}if(o.scene&&o.game_state==1){key(VK_F3,61);stage_=26;}}
        else if(stage_==26&&o.equipment_visible){Check(o.equipment_category==5,"Equipment reopen recent category");verify();capture(output_/"equipment-reopened.rgba");stage_=27;}
        else if(stage_==27){if(o.equipment_visible||o.game_state==2){key(VK_ESCAPE,1);return false;}if(o.scene&&o.game_state==1){if(++scene_frames_<30)return false;Check(!view||!view->Snapshot().document_open,"Equipment document retained after Scene return");capture(output_/"equipment-scene.rgba");
            std::ofstream report(output_/"gameplay.json");report<<"{\"status\":\"passed\",\"scope\":\"actual RmlUi Equipment equip, unequip, restore and discard\",\"menu_backend\":\"rmlui\",\"load_backend\":\"rmlui\",\"loading_backend\":\"rmlui\",\"equipment_backend\":\"rmlui\",\"all_categories\":true,\"source_geometry\":true,\"actual_rows_and_details\":true,\"legacy_hidden\":true,\"legacy_layout_absent\":true,\"category_release_tracking\":true,\"cancel_release_keyboard\":true,\"player_arrows\":true,\"preview_preserves_live_stats\":true,\"cancel_preserves_game_data\":true,\"actual_equip\":true,\"actual_unequip\":true,\"original_equipment_restored\":true,\"stats_84_words_restored\":true,\"actual_discard\":true,\"discard_sequence\":"<<candidate_<<",\"character\":"<<role_<<",\"slot\":"<<slot_<<",\"prior_sequence\":"<<old_<<",\"equip_changed_stats\":"<<(stats_!=equipped_stats_?"true":"false")<<",\"document_release\":true,\"post_action_scene_frames\":"<<scene_frames_<<",\"frames\":"<<frame<<",\"world\":\""<<o.world<<"\",\"area\":\""<<o.area<<"\",\"story\":"<<o.story<<",\"all_ui_migrated\":false,\"full_game_teardown\":false}";Check(bool(report),"Equipment actual receipt");return true;}}
        return false;
    }
};
}
