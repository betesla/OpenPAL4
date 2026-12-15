#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "native_smith_smoke.h"
#include "native_smoke_observation.h"
#include "native_smith_expected_effect.h"
#include "ui/game/control_page_view.h"
#include <algorithm>
#include <fstream>
namespace pal4::rmlui::test {
class NativeSmithSmoke::Impl final {
    std::filesystem::path out_;unsigned stage_{},last_{~0u},start_{},due_{},scene_frames_{},target_{},rows_{};ObservedSmithRecipe recipe_;
    std::map<unsigned,unsigned> items_,equipment_;int money_{},cost_{};unsigned crafted_{};bool preview_{};
    bool exhausted_checked_{};unsigned upgrade_mode_{1},upgrade_sequence_{},upgrade_row_{},category_tries_{};ObservedSmithRecipe upgrade_;std::map<unsigned,ObservedSmithEquipment> values_;
    std::array<unsigned,2> upgrade_keys_{},upgrade_sequences_{};
    static void Check(bool v,const std::string& text){if(!v)throw std::runtime_error(text);}
public:
    explicit Impl(std::filesystem::path out):out_(std::move(out)){}
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){
        const auto view=o.presentation->Smith();const bool prompt=o.presentation->ActivePromptOrder()!=0;
        if(last_!=stage_){last_=stage_;start_=frame;std::ofstream f(out_/"smith-progress.json");f<<"{\"stage\":"<<stage_<<",\"frame\":"<<frame<<",\"visible\":"<<o.smith_visible<<",\"mode\":"<<o.smith_mode<<",\"state\":"<<o.game_state<<",\"prompt\":"<<prompt<<"}";}
        Check(frame-start_<200,"Smith workflow stalled at "+std::to_string(stage_));if(frame<due_)return false;
        const auto key=[&](unsigned k,unsigned scan){QueueSmokeKey(o.window,k,scan);due_=frame+2;};
        const auto click=[&](const std::array<float,4>& r,bool cancel=false){RECT c{};Check(GetClientRect(o.window,&c)!=FALSE,"Smith client size");const float scale=std::min(c.right/800.f,c.bottom/600.f);const int x=int((c.right-800*scale)/2+(r[0]+r[2]*.5f)*scale),y=int((c.bottom-600*scale)/2+(r[1]+r[3]*.5f)*scale);const auto point=unsigned((y<<16)|x);
            for(unsigned m:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&m==WM_LBUTTONUP)Check(PostMessageW(o.window,WM_CANCELMODE,0,0)!=FALSE,"Smith cancel input");Check(PostMessageW(o.window,m,m==WM_LBUTTONDOWN?MK_LBUTTON:0,point)!=FALSE,"Smith queued mouse");}due_=frame+2;};
        if(o.presentation->TutorialVisible()){const auto path=out_/("smith-tutorial-"+std::to_string(o.tutorial_key)+".rgba");if(!std::filesystem::exists(path))capture(path);key(VK_RETURN,28);return false;}
        const auto verify=[&]{Check(o.smith_visible&&o.smith_legacy_absent&&o.smith_geometry&&o.smith_values_valid&&o.smith_details_valid,"Smith source presentation mismatch "+o.smith_error);};
        const auto unchanged=[&]{Check(o.smith_items==items_&&o.smith_equipment==equipment_&&o.inventory_money==money_&&o.smith_equipment_values==values_,"cancelled Smith operation changed live inventory");};
        if(stage_==0&&o.scene&&o.game_state==1){values_=o.smith_equipment_values;items_=o.smith_items;equipment_=o.smith_equipment;money_=o.inventory_money;key(VK_F5,63);stage_=1;}
        else if(stage_==1&&o.smith_visible){verify();unchanged();rows_=unsigned(o.smith_recipes.size());cost_=o.smith_system?0:80;Check(rows_>0,"archive lacks learned Smith recipes");preview_=o.smith_preview&&o.smith_effect;Check(preview_,"Smith model/base/LH not created");capture(out_/"smith-foundry.rgba");click(view->Rectangle("ButtonSmithery"),true);stage_=2;}
        else if(stage_==2){verify();unchanged();Check(o.smith_mode==0,"cancelled Smith tab changed mode");Check(o.smith_navigation==1,"cancelled Smith release must track the original tab index");click(view->Rectangle("ButtonSmithery"));stage_=3;}
        else if(stage_==3&&o.smith_mode==1){verify();unchanged();capture(out_/"smith-strengthen.rgba");key('3',4);stage_=4;}
        else if(stage_==4&&o.smith_mode==2){verify();unchanged();capture(out_/"smith-enchant.rgba");key('1',2);stage_=5;}
        else if(stage_==5&&o.smith_mode==0){verify();unchanged();std::ofstream log(out_/"smith-archive-recipes.jsonl");bool found{};
            for(const auto& r:o.smith_recipes){log<<"{\"key\":"<<r.key<<",\"row\":"<<r.row<<",\"usable\":"<<r.usable<<",\"element\":"<<r.element<<",\"limit\":"<<r.limit<<"}\n";if(!found&&r.usable&&!r.element&&!r.limit){recipe_=r;target_=r.row;found=true;}}
            Check(found&&money_>=cost_,"archive has no usable learned plain Smith recipe; inspect candidate log");stage_=6;}
        else if(stage_==6){verify();unchanged();const auto s=view->ListSnapshot("ListPrescription");if(s.hover!=int(target_)){key(s.hover<int(target_)?VK_DOWN:VK_UP,s.hover<int(target_)?208:200);return false;}
            const auto rect=view->Rectangle("ListPrescription");const float y=s.area[0]+s.tops[target_]-s.scroll+13;click({rect[0]+20,rect[1]+y,10,2},true);stage_=7;}
        else if(stage_==7){verify();unchanged();Check(!prompt,"cancelled Smith row opened dialog");key(VK_RETURN,28);stage_=8;}
        else if(stage_==8&&prompt){unchanged();capture(out_/"smith-craft-confirm.rgba");key(VK_ESCAPE,1);stage_=9;}
        else if(stage_==9&&!prompt){verify();unchanged();key(VK_RETURN,28);stage_=10;}
        else if(stage_==10&&prompt){key(VK_RETURN,28);stage_=11;}
        else if(stage_==11){auto expected=items_;for(const auto& [id,count]:recipe_.materials){Check(expected.contains(id)&&expected.at(id)>=count,"Smith source materials");expected.at(id)-=count;if(!expected.at(id))expected.erase(id);}
            Check(o.smith_items==expected&&o.inventory_money==money_-cost_,"actual Smith material/money cost differs");Check(o.smith_equipment.size()==equipment_.size()+1,"Smith must create one equipment instance");
            for(const auto& [seq,id]:equipment_)Check(o.smith_equipment.contains(seq)&&o.smith_equipment.at(seq)==id,"Smith changed unrelated instance");for(const auto& [seq,id]:o.smith_equipment)if(!equipment_.contains(seq)){Check(id==recipe_.product,"Smith created wrong product");crafted_=seq;}
            {std::ofstream costs(out_/"smith-craft-costs.json");costs<<"{\"money_before\":"<<money_<<",\"money_after\":"<<o.inventory_money<<",\"items\":[";bool comma{};for(const auto& [id,count]:recipe_.materials){if(comma)costs<<',';comma=true;const auto after=o.smith_items.find(id);costs<<"{\"id\":"<<id<<",\"cost\":"<<count<<",\"before\":"<<items_.at(id)<<",\"after\":"<<(after==o.smith_items.end()?0:after->second)<<'}';}costs<<"]}";Check(bool(costs),"Smith cost receipt");}
            values_=o.smith_equipment_values;items_=o.smith_items;equipment_=o.smith_equipment;money_=o.inventory_money;Check(prompt,"Smith success result prompt missing");capture(out_/"smith-crafted.rgba");key(VK_RETURN,28);stage_=12;}
        else if(stage_==12&&!prompt){verify();unchanged();click(view->Rectangle("ButtonSmithery"));stage_=120;}
        else if(stage_==120&&o.smith_mode==1){verify();unchanged();key(VK_RETURN,28);stage_=121;}
        else if(stage_==121&&o.smith_selection){verify();unchanged();Check(o.smith_activity==0xf0&&view->IsVisible("ImgDisusedMask"),"Smith strengthen selection activity/mask");capture(out_/"smith-strengthen-selection.rgba");const auto r=view->Rectangle("ListPrescription");click({r[0]+20,r[1]+35,10,2});stage_=1211;}
        else if(stage_==1211){verify();unchanged();Check(o.smith_selection&&!prompt,"Smith mask allowed underlying recipe click");key(VK_UP,200);stage_=122;}
        else if(stage_==122){verify();unchanged();key(VK_RIGHT,205);stage_=123;}
        else if(stage_==123){verify();unchanged();key(VK_DOWN,208);stage_=124;}
        else if(stage_==124){verify();unchanged();key(VK_ESCAPE,1);stage_=125;}
        else if(stage_==125&&!o.smith_selection){verify();unchanged();Check(!view->IsVisible("ImgDisusedMask"),"Smith strengthen cancellation mask");click(view->Rectangle("ButtonAddMagic"));stage_=126;}
        else if(stage_==126&&o.smith_mode==2){verify();unchanged();key(VK_RETURN,28);stage_=127;}
        else if(stage_==127&&o.smith_selection){verify();unchanged();Check(o.smith_activity==0xf0&&view->IsVisible("ImgDisusedMask"),"Smith enchant selection activity/mask");capture(out_/"smith-enchant-selection.rgba");key(VK_ESCAPE,1);stage_=128;}
        else if(stage_==128&&!o.smith_selection){verify();unchanged();Check(!view->IsVisible("ImgDisusedMask"),"Smith enchant cancellation mask");click(view->Rectangle("ButtonSmithery"));stage_=200;}
        else if(stage_==200&&o.smith_mode==upgrade_mode_){verify();unchanged();bool found{};std::ofstream log(out_/("smith-upgrade-candidates-"+std::to_string(upgrade_mode_)+".jsonl"));
            for(const auto& r:o.smith_recipes){log<<"{\"key\":"<<r.key<<",\"usable\":"<<r.usable<<",\"targets\":"<<r.eligible_targets.size()<<"}\n";if(!found&&r.usable&&!r.element&&!r.eligible_targets.empty()&&(upgrade_mode_!=1||r.words[0x144/4]==0)){for(auto seq:r.eligible_targets)if(upgrade_mode_!=1||o.smith_equipment_values.at(seq).potential==r.words[0x6c/4]){upgrade_=r;upgrade_row_=r.row;upgrade_sequence_=seq;found=true;break;}}}
            Check(found,"archive has no legitimately eligible Smith upgrade; inspect candidate log");category_tries_=0;stage_=201;}
        else if(stage_==201){verify();unchanged();const auto s=view->ListSnapshot("ListPrescription");if(s.hover!=int(upgrade_row_)){key(s.hover<int(upgrade_row_)?VK_DOWN:VK_UP,s.hover<int(upgrade_row_)?208:200);return false;}key(VK_RETURN,28);stage_=202;}
        else if(stage_==202&&o.smith_selection){verify();unchanged();const auto s=view->ListSnapshot("ListEquipment");int row=-1;for(unsigned i=0;i<s.rows.size();++i)if(s.rows[i].key==upgrade_sequence_)row=int(i);
            if(row<0){Check(++category_tries_<=7,"Smith eligible target absent from category pages");click(view->Rectangle("ButtonRight"));return false;}
            if(s.hover!=row){key(s.hover<row?VK_DOWN:VK_UP,s.hover<row?208:200);return false;}capture(out_/("smith-upgrade-before-"+std::to_string(upgrade_mode_)+".rgba"));key(VK_RETURN,28);stage_=203;}
        else if(stage_==203&&prompt){unchanged();key(VK_ESCAPE,1);stage_=204;}
        else if(stage_==204&&!prompt){verify();unchanged();Check(o.smith_selection,"Smith cancelled upgrade should retain target panel");key(VK_RETURN,28);stage_=205;}
        else if(stage_==205&&prompt){unchanged();key(VK_RETURN,28);stage_=206;}
        else if(stage_==206){Check(prompt,"Smith upgrade result prompt absent");Check(o.smith_equipment==equipment_,"Smith upgrade replaced instance identity");
            auto expected_items=items_;for(const auto& [id,count]:upgrade_.materials){Check(expected_items.contains(id)&&expected_items.at(id)>=count,"Smith upgrade source material budget");expected_items.at(id)-=count;if(!expected_items.at(id))expected_items.erase(id);}
            Check(o.smith_items==expected_items&&o.inventory_money==money_-cost_,"Smith upgrade original material/money cost");auto expected=values_;auto& target=expected.at(upgrade_sequence_);const auto before=target;
            if(upgrade_mode_==1)target=ExpectedSmithStrengthening(upgrade_,target,o.smith_system);
            else{target.enchantment=upgrade_.words[0x74/4];target.texts[1]=upgrade_.texts[0];target.texts[2]=upgrade_.texts[1];if(target.type<3)target.texts[3]=upgrade_.texts[2+target.type];}
            Check(target!=before,"Smith upgrade must change target values");Check(o.smith_equipment_values==expected,"Smith upgrade scalar/text result or unrelated instance differs");
            std::ofstream proof(out_/("smith-upgrade-effect-"+std::to_string(upgrade_mode_)+".json"));proof<<"{\"mode\":"<<upgrade_mode_<<",\"recipe\":"<<upgrade_.key<<",\"sequence\":"<<upgrade_sequence_<<",\"potential_before\":"<<before.potential<<",\"potential_after\":"<<target.potential<<",\"enchantment_before\":"<<before.enchantment<<",\"enchantment_after\":"<<target.enchantment<<",\"attribute_changes\":[";bool comma{};for(unsigned i=0;i<before.attributes.size();++i)if(before.attributes[i]!=target.attributes[i]){if(comma)proof<<',';comma=true;proof<<"{\"offset\":"<<i*4<<",\"before\":"<<before.attributes[i]<<",\"after\":"<<target.attributes[i]<<'}';}proof<<"],\"materials\":[";comma=false;for(const auto& [id,count]:upgrade_.materials){if(comma)proof<<',';comma=true;proof<<"{\"id\":"<<id<<",\"cost\":"<<count<<",\"before\":"<<items_.at(id)<<",\"after\":"<<(expected_items.contains(id)?expected_items.at(id):0)<<'}';}proof<<"],\"money_before\":"<<money_<<",\"money_after\":"<<o.inventory_money<<",\"all_other_instances_unchanged\":true}";Check(bool(proof),"Smith upgrade effect receipt");
            upgrade_keys_[upgrade_mode_-1]=upgrade_.key;upgrade_sequences_[upgrade_mode_-1]=upgrade_sequence_;items_=o.smith_items;equipment_=o.smith_equipment;values_=o.smith_equipment_values;money_=o.inventory_money;capture(out_/("smith-upgrade-after-"+std::to_string(upgrade_mode_)+".rgba"));key(VK_RETURN,28);stage_=207;}
        else if(stage_==207&&!prompt){verify();unchanged();if(upgrade_mode_==1){Check(values_.at(upgrade_sequence_).potential==0,"Smith depletion fixture must naturally exhaust potential");category_tries_=0;key(VK_RETURN,28);stage_=208;}else stage_=13;}
        else if(stage_==208&&o.smith_selection){verify();unchanged();const auto s=view->ListSnapshot("ListEquipment");int row=-1;for(unsigned i=0;i<s.rows.size();++i)if(s.rows[i].key==upgrade_sequence_)row=int(i);
            if(row<0){Check(++category_tries_<=7,"Smith depleted target absent from category pages");click(view->Rectangle("ButtonRight"));return false;}
            if(s.hover!=row){key(s.hover<row?VK_DOWN:VK_UP,s.hover<row?208:200);return false;}Check(s.rows[row].dimmed,"depleted Smith target must have original unavailable appearance");key(VK_RETURN,28);stage_=209;}
        else if(stage_==209&&prompt){unchanged();capture(out_/"smith-depleted-potential.rgba");key(VK_RETURN,28);stage_=210;}
        else if(stage_==210&&!prompt){unchanged();exhausted_checked_=true;key(VK_ESCAPE,1);stage_=211;}
        else if(stage_==211&&!o.smith_selection){verify();unchanged();upgrade_mode_=2;click(view->Rectangle("ButtonAddMagic"));stage_=200;}
        else if(stage_==13){unchanged();if(o.smith_visible||o.game_state!=1){key(VK_ESCAPE,1);return false;}Check(!view||!view->Snapshot().document_open,"Smith close retained document");Check(!o.smith_preview&&!o.smith_effect,"Smith close retained preview/effect");key(VK_F5,63);stage_=14;}
        else if(stage_==14&&o.smith_visible){verify();unchanged();Check(o.smith_mode==0&&o.smith_recipes.size()==rows_,"Smith reopen policy or learned recipes changed");capture(out_/"smith-reopened.rgba");stage_=15;}
        else if(stage_==15){unchanged();if(o.smith_visible||o.game_state!=1){key(VK_ESCAPE,1);return false;}if(++scene_frames_<30)return false;Check(!view||!view->Snapshot().document_open,"Smith final document retained");Check(!o.smith_preview&&!o.smith_effect,"Smith final preview/effect retained");capture(out_/"smith-scene.rgba");
            std::ofstream f(out_/"gameplay.json");f<<"{\"status\":\"passed\",\"scope\":\"actual Smith foundry crafting and page lifecycle\",\"menu_backend\":\"rmlui\",\"load_backend\":\"rmlui\",\"loading_backend\":\"rmlui\",\"smith_backend\":\"rmlui\",\"ordinary_input\":true,\"source_geometry\":true,\"actual_rows_and_details\":true,\"legacy_layout_absent\":true,\"cancelled_release_navigation\":true,\"three_modes\":true,\"selection_modes_cancel\":true,\"cancel_preserves_inventory\":true,\"actual_foundry_craft\":true,\"actual_strengthening\":true,\"depleted_potential_preserves_state\":"<<(exhausted_checked_?"true":"false")<<",\"actual_enchantment\":true,\"recipe\":"<<recipe_.key<<",\"product\":"<<recipe_.product<<",\"created_sequence\":"<<crafted_<<",\"money_cost\":"<<cost_<<",\"opened_from_system\":true,\"source_material_costs\":true,\"preview_and_effect\":true,\"document_release\":true,\"reopen\":true,\"post_action_scene_frames\":"<<scene_frames_<<",\"frames\":"<<frame<<",\"all_ui_migrated\":false,\"full_game_teardown\":false}";Check(bool(f),"Smith receipt");return true;}
        return false;
    }
};
NativeSmithSmoke::NativeSmithSmoke(std::filesystem::path out):impl_(std::make_unique<Impl>(std::move(out))){}
NativeSmithSmoke::~NativeSmithSmoke()=default;
bool NativeSmithSmoke::Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){return impl_->Observe(o,frame,capture);}
}
