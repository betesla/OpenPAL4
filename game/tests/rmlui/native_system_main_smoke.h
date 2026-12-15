#pragma once
#include "native_smoke_observation.h"
#include "native_system_save_smoke.h"
#include "native_hud_pointer_smoke.h"
#include "native_hud_help_smoke.h"
#include "native_minimap_pointer_smoke.h"
#include "native_minimap_hover_smoke.h"
#include "native_scene_skill_smoke.h"
#include "native_scene_team_smoke.h"
#include "ui/game/system_menu_view.h"
#include "ui/game/slot_list_view.h"
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <cmath>
#include <algorithm>
namespace pal4::rmlui::test {
class NativeSystemMainSmoke final {
    std::filesystem::path output_;unsigned stage_{},due_{},scene_frames_{},last_stage_=~0u,stage_frame_{},option_index_{};
    float slider_before_{},drag_value_{},drag_start_x_{},drag_start_left_{},drag_expected_{};
    std::string source_world_,source_area_;unsigned source_story_{};
    unsigned help_before_{};
    bool loading_seen_{};std::uint64_t loading_start_{};
    bool hud_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_HUD",nullptr,0)>0;
    bool save_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_SYSTEM_SAVE",nullptr,0)>0;
    NativeSystemSaveSmoke save_smoke_;
    NativeHudPointerSmoke hud_smoke_;
    NativeHudHelpSmoke help_smoke_;
    NativeMinimapPointerSmoke minimap_smoke_;
    NativeMinimapHoverSmoke hover_smoke_;
    NativeSceneSkillSmoke skill_smoke_;
    NativeSceneTeamSmoke team_smoke_;
    bool team_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_TEAM",nullptr,0)>0;
    bool skill_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_SCENE_SKILL",nullptr,0)>0;
    bool hover_mode_=GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_MINIMAP_HOVER",nullptr,0)>0;
public:
    explicit NativeSystemMainSmoke(std::filesystem::path output):output_(std::move(output)){}
    bool Observe(const NativeSmokeObservation& o,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture){
        if(!o.presentation)throw std::runtime_error("system smoke presentation missing");
        if(hud_mode_&&!hud_smoke_.Observe(o,frame,output_,capture))return false;
        if(hud_mode_&&!minimap_smoke_.Observe(o,frame,output_,capture))return false;
        if(team_mode_&&!team_smoke_.Observe(o,frame,output_,capture))return false;
        if(skill_mode_&&!skill_smoke_.Observe(o,frame,output_,capture))return false;
        if(hover_mode_&&!hover_smoke_.Observe(o,frame,output_,capture))return false;
        if(hud_mode_&&!help_smoke_.Observe(o,frame,output_,capture))return false;
        if(hud_mode_&&stage_==900&&scene_frames_>=30){
            if(!help_smoke_.AfterArchive(o,frame,output_,capture))return false;
            minimap_smoke_.AfterArchive(o,output_);
            if(hover_mode_)hover_smoke_.AfterArchive(o,output_);
            if(skill_mode_)skill_smoke_.AfterArchive(o,output_);
            if(team_mode_)team_smoke_.AfterArchive(o,output_);
        }
        if(stage_!=last_stage_){last_stage_=stage_;stage_frame_=frame;}
        if(frame>stage_frame_+(save_mode_&&stage_==14?360u:120u))throw std::runtime_error("system smoke stalled at stage "+std::to_string(stage_));
        if(frame%60==0){std::ofstream progress(output_/"system-progress.json");progress<<"{\"stage\":"<<stage_<<",\"frame\":"<<frame<<",\"state\":"<<o.game_state<<",\"main_visible\":"<<o.presentation->SystemMenuVisible()<<",\"prompt\":"<<o.presentation->ActivePromptOrder()<<",\"storage\":"<<(o.presentation->SystemMenu()?o.presentation->SystemMenu()->Snapshot().storage:99u)<<",\"options\":"<<(o.presentation->SystemMenu()&&o.presentation->SystemMenu()->Snapshot().options)<<"}";}
        if(frame<due_)return false;const auto& ui=*o.presentation;const auto view=ui.SystemMenu();
        const auto key=[&](unsigned value,unsigned scan){QueueSmokeKey(o.window,value,scan);due_=frame+2;};
        const auto click_box=[&](const std::array<float,4>& box,bool cancel=false){RECT client{};if(!GetClientRect(o.window,&client)||client.right<=0||client.bottom<=0)throw std::runtime_error("system pointer client");
            const auto scale=std::min(client.right/800.f,client.bottom/600.f);
            const auto x=int((client.right-800*scale)/2+(box[0]+box[2]/2)*scale),y=int((client.bottom-600*scale)/2+(box[1]+box[3]/2)*scale);const auto point=unsigned((y<<16)|x);
            for(auto message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){
                if(cancel&&message==WM_LBUTTONUP&&!PostMessageW(o.window,WM_CANCELMODE,0,0))throw std::runtime_error("system smoke cancel input");
                if(!PostMessageW(o.window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,point))throw std::runtime_error("system smoke mouse input");}
            due_=frame+2;};
        const auto pointer=[&](unsigned message,float x,float y){RECT client{};if(!GetClientRect(o.window,&client))throw std::runtime_error("slider client");const float scale=std::min(client.right/800.f,client.bottom/600.f);
            const auto px=int((client.right-800*scale)/2+x*scale),py=int((client.bottom-600*scale)/2+y*scale);
            if(!PostMessageW(o.window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,unsigned((py<<16)|px)))throw std::runtime_error("slider pointer");due_=frame+2;
            return std::array<float,2>{(px-(client.right-800*scale)/2)/scale,(py-(client.bottom-600*scale)/2)/scale};};
        const auto check_audio=[&](unsigned index){const auto value=view->Snapshot().slider_values[index];const auto volume=1-value;
            if(std::abs(o.system_audio_levels[index?1:0]-volume)>.0001f)throw std::runtime_error("slider audio owner mismatch");
            if(index){if(std::abs(o.system_audio_levels[2]-volume)>.0001f||std::abs(o.system_sample_volume-volume)>.0001f)throw std::runtime_error("slider real sample owner mismatch");}
            else {if(std::abs(o.system_music_volume-volume)>.0001f||o.system_music_stream_volumes.empty())throw std::runtime_error("slider real music owner missing");
                for(const auto& levels:o.system_music_stream_volumes)for(auto level:levels)if(std::abs(level-volume)>.0001f)throw std::runtime_error("slider actual Miles stream mismatch");}};
        const auto click=[&](unsigned index,bool cancel=false){click_box(view->ButtonRectangle(index),cancel);};
        if(stage_==0&&o.scene&&o.game_state==1){source_world_=o.world;source_area_=o.area;source_story_=o.story;if(hud_mode_)click_box(ui.SceneHud()->Rectangle("BtnSystem"));else key(VK_F7,65);stage_=1;}
        else if(stage_==1&&o.game_state==2){
            if(hud_mode_&&ui.TutorialVisible()){key(VK_ESCAPE,1);return false;}
            if(hud_mode_){const auto hud=ui.SceneHud();using A=NativeSceneHudPointerAction;const auto& trace=o.hud_pointer_trace;
                if(!hud||hud->Presented()||hud->Snapshot().document_open||o.hud_pressed||!o.hud_legacy_hidden||trace.size()<3||std::vector<unsigned>(trace.end()-3,trace.end())!=std::vector<unsigned>{unsigned(A::press),unsigned(A::system),unsigned(A::release)})throw std::runtime_error("HUD System pointer did not synchronously release/close source HUD");}if(ui.SystemMenuVisible()&&!view->Snapshot().storage){stage_=2;return false;}if(hud_mode_){capture(output_/"hud-system-entry.rgba");
                const auto box=const_cast<INativeUiPresentation&>(ui).SystemOverlay().Rectangle(portable::SystemOverlayPanel::frame);
                if(box[2]<=0||box[3]<=0)throw std::runtime_error("HUD System close source geometry absent");click_box(box);}
else key(VK_ESCAPE,1);stage_=hud_mode_?18:2;}
        else if(stage_==18&&o.scene&&o.game_state==1){
            if(!ui.SceneHud()||!ui.SceneHud()->Presented()||o.hud_pressed||!o.hud_legacy_hidden)throw std::runtime_error("HUD System close failed to restore selected view");
            capture(output_/"hud-system-return.rgba");key(VK_F7,65);stage_=19;
        }else if(stage_==19&&ui.SystemMenuVisible()&&view->Snapshot().storage!=0){key(VK_ESCAPE,1);stage_=2;}
        else if(stage_==2&&ui.SystemMenuVisible()&&!view->Snapshot().storage){
            if(!o.hud_legacy_layouts_absent)throw std::runtime_error("HUD source DLL controls still exist");
            if(!o.system_legacy_layout_absent||o.system_legacy_root_visible||!view)throw std::runtime_error("legacy System root still visible on RmlUi main");
            if(!o.system_toolbar_legacy_absent)throw std::runtime_error("system toolbar created old source controls");
            if(!o.system_decorations_legacy_absent)throw std::runtime_error("system decorations created source DLL controls");
            if(!o.system_overlay_geometry)throw std::runtime_error("system overlay native geometry absent");
            for(unsigned panel=0;panel<4;++panel)if(!o.system_overlay.presented[panel]||o.system_overlay_legacy_visible[panel])throw std::runtime_error("system overlay old root visible or new panel missing");
            RECT client{};if(!GetClientRect(o.window,&client))throw std::runtime_error("system overlay viewport client");
            const auto screen_end=UiViewport(client.right,client.bottom).ToSource(float(client.right),float(client.bottom));
            // Historical rules anchor info to the right and Close to the
            // bottom-right. The seven toolbar buttons stay on the source canvas.
            for(unsigned i=0;i<9;++i)for(unsigned j=0;j<4;++j){
                auto expected=o.system_original_overlay_buttons[i][j];
                if(i<2&&j==0)expected+=screen_end[0]-800;
                if(i==1&&j==1)expected+=screen_end[1]-600;
                if(std::abs(o.system_overlay_buttons[i][j]-expected)>.02f)throw std::runtime_error("system overlay historical viewport geometry mismatch");
            }
            if(o.system_overlay.text[0]!=std::to_string(o.inventory_money)||o.system_overlay.text[2].empty()||o.system_overlay.text[4].empty())throw std::runtime_error("system overlay live money/time missing");
            if(!o.system_geometry_valid)throw std::runtime_error("System main independent XML geometry missing");
            for(unsigned i=0;i<4;++i){const auto modern=view->ButtonRectangle(i);for(unsigned j=0;j<4;++j){
                const auto expected=o.system_original_buttons[i][j]+(j==0?screen_end[0]-800:0);
                if(std::abs(modern[j]-expected)>0.02f)throw std::runtime_error("System main historical right-anchor/source button dimensions differ");
            }}
            capture(output_/"system-main.rgba");click_box(o.system_overlay_buttons[5],true);stage_=201;
        }else if(stage_==201&&ui.SystemMenuVisible()&&!view->Snapshot().storage){
            if(o.game_state!=2||o.system_toolbar_navigation!=2)throw std::runtime_error("cancelled Equipment must track navigation without changing game state: state="+std::to_string(o.game_state)+", navigation="+std::to_string(o.system_toolbar_navigation)+", enabled="+std::to_string(o.system_overlay.enabled[3]));click_box(o.system_overlay_buttons[7]);stage_=2012;
        }else if(stage_==2012&&ui.SystemMenuVisible()&&view->Snapshot().storage!=0){
            if(o.system_toolbar_navigation!=6)throw std::runtime_error("ordinary System click did not track source release");
            if(!o.system_overlay.selected[5])throw std::runtime_error("actual toolbar System selection absent");key(VK_ESCAPE,1);stage_=2013;
        }else if(stage_==2013&&ui.SystemMenuVisible()&&!view->Snapshot().storage){stage_=202;
        }else if(stage_==202&&ui.SystemMenuVisible()){
            const auto state=view->Snapshot();int current=-1;for(unsigned i=0;i<4;++i)if(state.highlighted[i])current=int(i);
            if(current<0)throw std::runtime_error("system native navigation highlight missing");
            if(current==2){key(VK_RETURN,28);stage_=3;}else key(VK_RIGHT,205);
        }else if(stage_==3&&o.game_state==2&&ui.SystemMenuVisible()&&view->Snapshot().options&&!ui.ActivePromptOrder()){
            if(o.system_legacy_root_visible)throw std::runtime_error("legacy root visible on modern options");
            const auto snapshot=view->Snapshot();for(unsigned i=0;i<12;++i)if(snapshot.stats[i].empty())throw std::runtime_error("system statistic missing");
            for(unsigned i=0;i<10;++i){const auto box=view->OptionRectangle(i);for(unsigned j=0;j<4;++j)if(std::abs(box[j]-o.system_original_options[i][j])>.02f)throw std::runtime_error("system original option geometry mismatch");}
            for(unsigned i=0;i<2;++i){const auto box=view->SliderRectangle(i),thumb=view->ThumbRectangle(i);for(unsigned j=0;j<4;++j)if(std::abs(box[j]-o.system_original_sliders[i][j])>.02f)throw std::runtime_error("system original slider geometry mismatch");
                if(std::abs(thumb[0]-box[0])>.02f||std::abs(thumb[2]-25)>.02f||std::abs(thumb[3]-38)>.02f)throw std::runtime_error("system original thumb at value1 mismatch");}
            capture(output_/"system-options.rgba");click_box(view->OptionRectangle(0));stage_=301;
        }else if(stage_==301&&ui.SystemMenuVisible()&&view->Snapshot().options){
            const auto snapshot=view->Snapshot();const unsigned word=option_index_<3?1:option_index_<5?3:option_index_<8?0:2;
            const unsigned expected=option_index_<3?option_index_:option_index_<5?option_index_-3:option_index_<8?std::array<unsigned,3>{1,0,2}[option_index_-5]:9-option_index_;
            if(o.system_option_words[word]!=expected||!snapshot.option_selected[option_index_])throw std::runtime_error("system actual option callback mismatch at "+std::to_string(option_index_));
            if(++option_index_<10){click_box(view->OptionRectangle(option_index_));}else{
                // Original reverse slider: initial private audio zero means thumb at the left.
                slider_before_=snapshot.slider_values[0];auto box=view->SliderRectangle(0);box[0]+=box[2]-2;box[2]=1;click_box(box);stage_=302;
            }
        }else if(stage_==302&&view->Snapshot().options){
            const auto value=view->Snapshot().slider_values[0];
            if(std::abs(value-(slider_before_-.01f))>.0001f||std::abs(o.system_audio_levels[0]-(1-value))>.0001f||std::abs(o.system_music_volume-(1-value))>.0001f)throw std::runtime_error("system real BGM track callback mismatch");
            check_audio(0);slider_before_=value;key(VK_RIGHT,205);stage_=303;
        }else if(stage_==303&&view->Snapshot().options){
            if(std::abs(view->Snapshot().slider_values[0]-(slider_before_-.1f))>.0001f)throw std::runtime_error("system keyboard BGM step");check_audio(0);
            key(VK_LEFT,203);stage_=304;
        }else if(stage_==304&&view->Snapshot().options){
            if(std::abs(view->Snapshot().slider_values[0]-slider_before_)>.0001f)throw std::runtime_error("system reverse keyboard BGM step");check_audio(0);key(VK_DOWN,208);stage_=305;
        }else if(stage_==305&&view->Snapshot().options){
            if(!view->Snapshot().slider_highlighted[1])throw std::runtime_error("system keyboard SFX focus");key(VK_RIGHT,205);stage_=306;
        }else if(stage_==306&&view->Snapshot().options){
            if(std::abs(view->Snapshot().slider_values[1]-.9f)>.0001f)throw std::runtime_error("system keyboard SFX step");check_audio(1);
            const auto thumb=view->ThumbRectangle(1),box=view->SliderRectangle(1);drag_start_left_=thumb[0]-box[0];
            drag_start_x_=pointer(WM_MOUSEMOVE,thumb[0]+12,thumb[1]+19)[0];pointer(WM_LBUTTONDOWN,thumb[0]+12,thumb[1]+19);stage_=307;
        }else if(stage_==307&&view->Snapshot().options){
            const auto box=view->SliderRectangle(1);const auto point=pointer(WM_MOUSEMOVE,box[0]+149+12,box[1]+19);
            // Window messages carry integer client pixels. Preserve the original
            // 298-unit range while predicting the actual quantized displacement.
            drag_expected_=1-(drag_start_left_+point[0]-drag_start_x_)/298.f;stage_=308;
        }else if(stage_==308&&view->Snapshot().options){
            const auto box=view->SliderRectangle(1),thumb=view->ThumbRectangle(1);drag_value_=view->Snapshot().slider_values[1];
            const auto expected_left=std::floor((1-drag_expected_)*298+.5f);
            std::ofstream drag(output_/"system-drag.json");drag<<std::setprecision(9)<<"{\"expected_value\":"<<drag_expected_<<",\"actual_value\":"<<drag_value_<<",\"expected_left\":"<<expected_left<<",\"actual_left\":"<<thumb[0]-box[0]<<'}';drag.close();
            if(!drag||std::abs(thumb[0]-box[0]-expected_left)>.02f||std::abs(drag_value_-drag_expected_)>.0001f)throw std::runtime_error("system real thumb drag geometry");check_audio(1);
            pointer(WM_LBUTTONUP,thumb[0]+12,thumb[1]+19);stage_=309;
        }else if(stage_==309&&view->Snapshot().options){
            const auto thumb=view->ThumbRectangle(1);pointer(WM_MOUSEMOVE,thumb[0]+12,thumb[1]+19);pointer(WM_LBUTTONDOWN,thumb[0]+12,thumb[1]+19);
            if(!PostMessageW(o.window,WM_CANCELMODE,0,0))throw std::runtime_error("slider cancel");stage_=310;
        }else if(stage_==310&&view->Snapshot().options){
            const auto box=view->SliderRectangle(1);pointer(WM_MOUSEMOVE,box[0]+12,box[1]+19);pointer(WM_LBUTTONUP,box[0]+12,box[1]+19);stage_=311;
        }else if(stage_==311&&view->Snapshot().options){
            if(std::abs(view->Snapshot().slider_values[1]-drag_value_)>.0001f)throw std::runtime_error("cancelled slider drag still active");check_audio(1);
            const auto thumb=view->ThumbRectangle(1);pointer(WM_MOUSEMOVE,thumb[0]+12,thumb[1]+19);pointer(WM_LBUTTONDOWN,thumb[0]+12,thumb[1]+19);
            if(!PostMessageW(o.window,WM_KILLFOCUS,0,0))throw std::runtime_error("slider focus loss input");stage_=312;
        }else if(stage_==312&&view->Snapshot().options){
            const auto box=view->SliderRectangle(1);pointer(WM_MOUSEMOVE,box[0]+12,box[1]+19);pointer(WM_LBUTTONUP,box[0]+12,box[1]+19);stage_=313;
        }else if(stage_==313&&view->Snapshot().options){
            if(std::abs(view->Snapshot().slider_values[1]-drag_value_)>.0001f)throw std::runtime_error("focus loss left slider drag active");check_audio(1);
            capture(output_/"system-options-changed.rgba");key(VK_ESCAPE,1);stage_=4;
        }else if(stage_==4&&ui.SystemMenuVisible()&&!view->Snapshot().options){
            if(o.system_legacy_root_visible)throw std::runtime_error("legacy system root not retired after options");click(3,true);stage_=204;
        }else if(stage_==204&&ui.SystemMenuVisible()){
            if(ui.ActivePromptOrder()||o.game_state!=2)throw std::runtime_error("cancelled system pointer activated quit");click(3);stage_=5;
        }else if(stage_==5&&ui.ActivePromptOrder()){
            capture(output_/"system-quit-confirm.rgba");key(VK_ESCAPE,1);stage_=6;
        }else if(stage_==6&&ui.SystemMenuVisible()&&!ui.ActivePromptOrder()){
            if(o.game_state!=2)throw std::runtime_error("cancelled system quit left original state");click(1);stage_=7;
        }else if(stage_==7&&o.game_state==2&&ui.SystemMenuVisible()&&view->Snapshot().storage==2&&!ui.ActivePromptOrder()){
            if(o.system_legacy_root_visible)throw std::runtime_error("legacy system list still presented");
            const auto state=view->StorageList()->Snapshot();if(state.rows!=10||state.page!=0||state.hover!=0)throw std::runtime_error("system semantic list initial rows");
            std::ofstream geometry(output_/"system-list-geometry.json");geometry<<"{\"area\":["<<state.area[0]<<','<<state.area[1]<<','<<state.area[2]<<','<<state.area[3]<<"],\"page_size\":"<<state.page_size<<",\"row_height\":"<<state.row_height<<"}";geometry.close();if(!geometry)throw std::runtime_error("system list geometry receipt");
            capture(output_/"system-load.rgba");key(VK_RIGHT,205);stage_=701;
        }else if(stage_==701&&view->Snapshot().storage==2){
            if(view->StorageList()->Snapshot().page!=1)throw std::runtime_error("system list keyboard page");key(VK_RETURN,28);stage_=702;
        }else if(stage_==702&&view->Snapshot().storage==2){
            if(ui.ActivePromptOrder())throw std::runtime_error("empty system Load row opened prompt");click_box(o.system_original_pages[0]);stage_=703;
        }else if(stage_==703&&view->Snapshot().storage==2){
            if(view->StorageList()->Snapshot().page!=0)throw std::runtime_error("system list mouse page");key(VK_DOWN,208);stage_=704;
        }else if(stage_==704&&view->Snapshot().storage==2){
            if(view->StorageList()->Snapshot().hover!=1)throw std::runtime_error("system list keyboard row");key(VK_UP,200);stage_=705;
        }else if(stage_==705&&view->Snapshot().storage==2){
            const auto state=view->StorageList()->Snapshot();if(state.hover!=0)throw std::runtime_error("system list reverse row");
            click_box({o.system_list_box[0]+state.area[2]+10,o.system_list_box[1]+state.area[0]+10,1,1},true);stage_=706;
        }else if(stage_==706&&view->Snapshot().storage==2){
            if(ui.ActivePromptOrder())throw std::runtime_error("cancelled system row activated prompt");const auto state=view->StorageList()->Snapshot();
            click_box({o.system_list_box[0]+state.area[2]+10,o.system_list_box[1]+state.area[0]+10,1,1});stage_=707;
        }else if(stage_==707&&ui.ActivePromptOrder()){
            capture(output_/"system-load-confirm.rgba");key(VK_ESCAPE,1);stage_=708;
        }else if(stage_==708&&view->Snapshot().storage==2&&!ui.ActivePromptOrder()){
            key(VK_ESCAPE,1);stage_=8;
        }else if(stage_==8&&ui.SystemMenuVisible()&&!view->Snapshot().storage){
            capture(output_/"system-main-return.rgba");help_before_=o.system_help_requests;click_box(o.system_overlay_buttons[0],true);stage_=820;
        }else if(stage_==820&&ui.SystemMenuVisible()){
            if(o.system_help_requests!=help_before_)throw std::runtime_error("cancelled help dispatched request");click_box(o.system_overlay_buttons[0]);stage_=821;
        }else if(stage_==821&&ui.SystemMenuVisible()){
            if(o.system_help_requests!=help_before_+1||o.system_help_id!=13)throw std::runtime_error("system overlay actual Help event");
            // The prior options test switched automatic tutorials off. Explicit
            // Help must still open, and the same topic can be opened again.
            if(!ui.TutorialVisible())throw std::runtime_error("manual System help did not open with automatic tutorials off");
            capture(output_/"system-help-manual.rgba");key(VK_ESCAPE,1);stage_=823;
        }else if(stage_==823&&ui.SystemMenuVisible()&&!ui.TutorialVisible()){
            click_box(o.system_overlay_buttons[0]);stage_=824;
        }else if(stage_==824&&ui.SystemMenuVisible()){
            if(o.system_help_requests!=help_before_+2||!ui.TutorialVisible())throw std::runtime_error("manual System help did not reopen");
            key(VK_ESCAPE,1);stage_=825;
        }else if(stage_==825&&ui.SystemMenuVisible()&&!ui.TutorialVisible()){
            click_box(o.system_overlay_buttons[1],true);stage_=822;
        }else if(stage_==822&&ui.SystemMenuVisible()){
            if(o.game_state!=2)throw std::runtime_error("cancelled overlay Close exited System");click_box(o.system_overlay_buttons[1]);stage_=9;
        }else if(stage_==9&&!ui.SystemMenuVisible()){
            if(view&&view->Snapshot().document_open)throw std::runtime_error("system main close document leak");
            if(o.game_state==2)key(VK_ESCAPE,1);stage_=10;
        }else if(stage_==10&&o.scene&&o.game_state==1){key(VK_F7,65);stage_=11;}
        else if(stage_==11&&o.game_state==2){if(ui.SystemMenuVisible()&&!view->Snapshot().storage){stage_=12;return false;}key(VK_ESCAPE,1);stage_=12;}
        else if(stage_==12&&ui.SystemMenuVisible()&&!view->Snapshot().storage){
            if(o.system_legacy_root_visible)throw std::runtime_error("reopened System still renders legacy root");capture(output_/"system-main-reopened.rgba");click(2);stage_=120;
        }else if(stage_==120&&ui.SystemMenuVisible()&&view->Snapshot().options){
            const auto state=view->Snapshot();
            if(o.system_legacy_root_visible||!state.option_selected[2]||!state.option_selected[4]||!state.option_selected[7]||!state.option_selected[9]||std::abs(state.slider_values[0]-slider_before_)>.0001f||std::abs(state.slider_values[1]-drag_value_)>.0001f)throw std::runtime_error("system option reopen state mismatch");
            for(unsigned i=0;i<12;++i)if(state.stats[i].empty())throw std::runtime_error("system reopen statistic missing");
            capture(output_/"system-options-reopened.rgba");key(VK_ESCAPE,1);stage_=121;
        }else if(stage_==121&&ui.SystemMenuVisible()&&!view->Snapshot().options){key(VK_ESCAPE,1);stage_=13;
        }else if(stage_==13&&!ui.SystemMenuVisible()){
            if(o.game_state==2)key(VK_ESCAPE,1);stage_=14;
        }else if(stage_==14&&((o.scene&&o.game_state==1)||(save_mode_&&scene_frames_>=30))){
            if(scene_frames_<30){
                if(ui.SystemMenuVisible()||(view&&view->Snapshot().document_open))throw std::runtime_error("System return left UI active");
                if(++scene_frames_<30)return false;
            }
            // The nested observer must also receive modal/System frames after
            // entering from Scene; it owns its own bounded input stages.
            if(save_mode_&&!save_smoke_.Observe(o,frame,output_,capture))return false;
            loading_start_=o.loading_frames;key(VK_F7,65);stage_=800;
        }else if(stage_==800&&ui.SystemMenuVisible()&&view->Snapshot().storage==1){
            // Original visibility selects Save when the scene permits it. Use the
            // real Load button; do not change permissions or presentation mode.
            if(!view->Snapshot().enabled[0]||!view->Snapshot().enabled[1])throw std::runtime_error("system source Save/Load availability");
            click(1);
        }else if(stage_==800&&ui.SystemMenuVisible()&&view->Snapshot().storage==2){
            if(view->StorageList()->Snapshot().page!=0||view->StorageList()->Snapshot().hover!=0)throw std::runtime_error("system reopened list selection");key(VK_RETURN,28);stage_=801;
        }else if(stage_==801&&ui.ActivePromptOrder()){
            key(VK_RETURN,28);stage_=802;
        }else if(stage_==802){
            loading_seen_=loading_seen_||o.loading_frames>loading_start_;
            if(loading_seen_&&o.scene&&o.game_state==1&&o.player_scene_ready){
                if(o.system_archive_loads!=1||o.loading_frames<=loading_start_||ui.SystemMenuVisible()||o.world!=source_world_||o.area!=source_area_||o.story!=source_story_)throw std::runtime_error("system actual restore boundary");scene_frames_=0;stage_=900;}
        }else if(stage_==900&&o.scene&&o.game_state==1){
            if(hud_mode_&&(!ui.SceneHud()||!ui.SceneHud()->Presented()||!o.hud_legacy_hidden||o.hud_pressed))throw std::runtime_error("HUD did not restore after actual System archive loading");
            for(unsigned panel=0;panel<4;++panel)if(o.system_overlay.presented[panel]||o.system_overlay.document_open[panel])throw std::runtime_error("system overlay document remained in Scene");
            if(++scene_frames_<30)return false;
            if(hud_mode_&&!help_smoke_.AfterArchive(o,frame,output_,capture))return false;
            capture(output_/"after-system.rgba");std::ofstream report(output_/"gameplay.json");report<<"{\"hud_system_pointer\":"<<(hud_mode_?"true":"false")<<",\"status\":\"passed\",\"scope\":\"actual native System main/options/embedded Load\",\"menu_backend\":\"rmlui\",\"load_backend\":\"rmlui\",\"loading_backend\":\"rmlui\",\"system_main_backend\":\"rmlui\",\"system_legacy_layout_absent\":true,\"hud_legacy_layouts_absent\":true,\"system_overlay_backend\":\"rmlui\",\"toolbar_pointer_release_navigation\":true,\"toolbar_legacy_layout_absent\":true,\"decoration_legacy_layouts_absent\":true,\"overlay_geometry_match\":true,\"overlay_legacy_hidden\":true,\"overlay_actual_help_close\":true,\"overlay_actual_toolbar_system\":true,"
                "\"ordinary_keyboard_and_mouse\":true,\"pointer_cancel_preserved\":true,\"options_return\":true,\"load_return\":true,\"quit_cancel\":true,\"close_reopen\":true,\"legacy_main_hidden\":true,\"original_button_geometry_match\":true,\"options_backend\":\"rmlui\",\"embedded_storage_backend\":\"rmlui\",\"embedded_load_actual_restore\":true,\"embedded_list_geometry_observed\":true,\"embedded_page_row_cancel\":true,\"ten_option_callbacks\":true,\"bgm_track_callback\":true,\"keyboard_audio_steps\":true,\"actual_miles_stream_volume\":true,\"sfx_drag_cancel\":true,\"options_close_reopen\":true,\"original_options_geometry_match\":true,\"populated_statistics\":12,\"post_system_scene_frames\":"<<scene_frames_
                <<",\"world\":\""<<o.world<<"\",\"area\":\""<<o.area<<"\",\"story\":"<<o.story<<",\"frames\":"<<frame<<",\"full_game_teardown\":false,\"all_ui_migrated\":false}";
            report.close();if(!report)throw std::runtime_error("system main receipt write");return true;
        }
        return false;
    }
};
}
