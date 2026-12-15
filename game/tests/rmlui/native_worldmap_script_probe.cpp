#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "native_worldmap_script_probe.h"
#include "native_smoke_observation.h"
#include "core/scripting/native_angelscript_engine.h"
#include "core/scripting/native_script_frame_runner.h"
#include "core/scripting/native_script_world_map_runtime.h"
#include "core/scripting/native_game_script_callbacks.h"
#include "core/scene/native_world_map_window.h"
#include "ui/game/control_page_view.h"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <utility>
namespace pal4::rmlui::test {
class NativeWorldMapScriptProbe::Impl final {
    std::filesystem::path out_;Layout layout_;
    NativeAngelScriptEngine engine_;NativeScriptFrameRunner runner_{engine_};
    std::unique_ptr<NativeScriptWorldMapRuntime> wait_;
    std::unique_ptr<NativeGameScriptCallbacks> callbacks_;
    unsigned stage_{},frames_{},start_{},shown_{},flight_frames_{},scene_frames_{},story_{};
    unsigned target_{~0u},leg_{},total_flight_frames_{},cached_frame_{};std::uint64_t loading_before_{},total_loading_frames_{};std::string destination_{"Q06"};bool moved_{},resumed_{};
    unsigned initial_x_{},initial_y_{};int money_{};std::string source_world_,source_area_;
    std::vector<unsigned> actor_;
    std::map<unsigned,NativeSmokeObservation::TradeProperty> items_;
    static void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
    NativeScriptFrameStatus Tick(){const auto status=runner_.Tick(.017f,wait_.get());if(status==NativeScriptFrameStatus::failed)throw std::runtime_error(runner_.Error());return status;}
    static void Pointer(HWND window,std::array<float,4> r,bool cancel){RECT client{};Check(GetClientRect(window,&client)!=FALSE,"WorldMap SDK client");const auto scale=std::min(client.right/800.f,client.bottom/600.f);
        const int x=int((client.right-800*scale)/2+(r[0]+r[2]*.5f)*scale),y=int((client.bottom-600*scale)/2+(r[1]+r[3]*.5f)*scale);const auto point=MAKELPARAM(x,y);
        for(unsigned message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&message==WM_LBUTTONUP)Check(PostMessageW(window,WM_CANCELMODE,0,0)!=FALSE,"WorldMap SDK pointer cancellation");Check(PostMessageW(window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,point)!=FALSE,"WorldMap SDK ordinary pointer");}}
public:
    Impl(std::filesystem::path out,WaitFactory factory,Layout layout):out_(std::move(out)),layout_(std::move(layout)){
        constexpr char source[]="void Open(){global_mvar=-1;giShowWorldMap();global_mvar=7;}";
        Check(engine_.Raw()->AddScriptSection("rmlui_worldmap_probe","worldmap.cs",source,sizeof(source)-1)>=0&&engine_.Raw()->Build("rmlui_worldmap_probe")>=0,"WorldMap probe compiles real SDK show callback");
        wait_=factory(runner_.Context());Check(bool(wait_),"WorldMap probe wait factory");NativeGameScriptServices services{};services.world_map=wait_.get();callbacks_=std::make_unique<NativeGameScriptCallbacks>(services);engine_.SetCallbacks(callbacks_.get());
    }
    ~Impl(){runner_.ClearExecution();wait_->ClearHandlers();engine_.SetCallbacks(nullptr);}
    bool Observe(const NativeSmokeObservation& o,bool ready,const std::function<void(const std::filesystem::path&)>& capture){
        ++frames_;Check(frames_-start_<2400,"WorldMap SDK probe stalled");
        if(stage_==0){if(!ready)return false;Check(o.story==70700&&((leg_==0&&o.world=="M11"&&o.area=="1")||(leg_==1&&o.world=="Q06"&&o.area=="Q06Q")),"WorldMap source/return leg must follow actual70700 scenes");shown_=flight_frames_=scene_frames_=0;target_=~0u;moved_=resumed_=false;
            source_world_=o.world;source_area_=o.area;story_=o.story;money_=o.inventory_money;items_=o.trade_items;actor_=o.worldmap_actor_words;loading_before_=o.loading_frames;
            runner_.Queue("rmlui_worldmap_probe","Open");Check(Tick()==NativeScriptFrameStatus::suspended&&wait_->BlocksScript(),"WorldMap real show callback suspends invoking SDK");const auto frame=layout_().FrameAddress();if(!cached_frame_)cached_frame_=frame;Check(cached_frame_==frame,"WorldMap cached controller changed across actual scene load");stage_=1;start_=frames_;return false;}
        auto& page=layout_();const auto view=page.Presentation();Check(bool(view),"WorldMap probe requires production modern view");
        if(frames_%30==0){std::ofstream progress(out_/"worldmap-sdk-progress.json");progress<<"{\"leg\":"<<leg_<<",\"stage\":"<<stage_<<",\"frame\":"<<frames_<<",\"state\":"<<o.game_state<<",\"world\":"<<std::quoted(o.world)<<",\"area\":"<<std::quoted(o.area)<<",\"story\":"<<o.story<<",\"visible\":"<<page.Visible()<<",\"target\":"<<target_<<",\"wait\":"<<wait_->BlocksScript()<<",\"timed\":"<<o.worldmap_timed_scripts<<",\"loading_frames\":"<<o.loading_frames<<"}";}
        const auto map=[&]{Check(o.game_state==11&&o.worldmap_active&&page.Visible()&&view->Presented()&&o.worldmap_legacy_absent&&!o.worldmap_live_documents,"WorldMap actual state11/modern root/XML retirement");
            Check(o.world==source_world_&&o.area==source_area_&&o.story==story_&&o.inventory_money==money_&&o.trade_items==items_,"WorldMap changed source state before destination");
            Check(actor_==o.worldmap_actor_words,"WorldMap state11 changed ActorControl");Check(Tick()==NativeScriptFrameStatus::suspended&&wait_->BlocksScript()&&engine_.GlobalStoryVariable()==-1,"visible WorldMap must keep same SDK suspended");};
        const auto click=[&](bool cancel){Check(target_<21,"WorldMap original Q06 destination available");Pointer(o.window,view->Rectangle("Btn"+std::to_string(target_+1)),cancel);};
        if(stage_==1){map();if(++shown_<3)return false;std::ofstream destinations(out_/("worldmap-original-destinations-"+std::to_string(leg_)+".json"));destinations<<"[";
            for(unsigned n=0;n<21;++n){const auto name=std::string(reinterpret_cast<const char*>(page.Word(0x98+n*16)));const auto control="Btn"+std::to_string(n+1);const auto state=page.Word(0x1e4+n*4);if(n)destinations<<',';destinations<<"{\"name\":"<<std::quoted(name)<<",\"state\":"<<state<<",\"visible\":"<<view->IsVisible(control)<<"}";
                if(name==destination_&&state==1&&view->IsVisible(control)&&view->IsEnabled(control))target_=n;}
            destinations<<"]";destinations.close();Check(bool(destinations)&&target_<21,"real worldMap.csb must enable requested destination at70700");capture(out_/("worldmap-sdk-open-"+std::to_string(leg_)+".rgba"));QueueSmokeKey(o.window,VK_ESCAPE,1);stage_=2;return false;
        }
        if(stage_==2){map();Check(!o.presentation->ActivePromptOrder(),"WorldMap Esc must not open prompt");click(true);stage_=3;return false;}
        if(stage_==3){map();Check(page.Word(0x270)==~0u&&!o.presentation->ActivePromptOrder(),"cancelled WorldMap click committed target");click(false);stage_=4;return false;}
        if(stage_==4){map();if(!o.presentation->ActivePromptOrder())return false;Check(page.Word(0x270)==target_,"WorldMap source target confirmation");capture(out_/("worldmap-sdk-confirm-"+std::to_string(leg_)+".rgba"));QueueSmokeKey(o.window,VK_ESCAPE,1);stage_=5;return false;}
        if(stage_==5){map();if(o.presentation->ActivePromptOrder())return false;Check(page.Word(0x270)==~0u,"WorldMap cancellation did not clear pending destination");click(false);stage_=6;return false;}
        if(stage_==6){map();if(!o.presentation->ActivePromptOrder())return false;initial_x_=page.Word(0x248);initial_y_=page.Word(0x24c);QueueSmokeKey(o.window,VK_RETURN,28);stage_=7;return false;}
        if(stage_==7){if(page.Visible()){map();if(o.presentation->ActivePromptOrder())return false;Check(page.Word(0x270)==target_&&o.worldmap_timer_count,"WorldMap actual timer owns selected flight");
                for(unsigned n=0;n<21;++n){const auto control="Btn"+std::to_string(n+1);if(view->IsVisible(control))Check(!view->IsEnabled(control),"WorldMap flight must disable visible locations");}
                if(!flight_frames_){initial_x_=page.Word(0x248);initial_y_=page.Word(0x24c);}else moved_|=page.Word(0x248)!=initial_x_||page.Word(0x24c)!=initial_y_;if(++flight_frames_==30)capture(out_/("worldmap-sdk-flight-"+std::to_string(leg_)+".rgba"));return false;}
            Check(moved_&&flight_frames_>=30&&!view->Snapshot().document_open,"WorldMap source flight/document retirement");stage_=8;start_=frames_;
        }
        if(stage_==8){if(o.loading||!o.scene||o.game_state!=1)return false;Check(o.world==destination_&&o.loading_frames>loading_before_,"WorldMap original destination must load requested world through Loading");
            if(!resumed_){Check(Tick()==NativeScriptFrameStatus::finished&&!wait_->BlocksScript()&&engine_.GlobalStoryVariable()==7,"WorldMap SDK wait resumes after actual destination Scene");resumed_=true;capture(out_/("worldmap-sdk-arrival-"+std::to_string(leg_)+".rgba"));}
            if(o.dialogue){QueueSmokeKey(o.window,VK_RETURN,28);return false;}if(!ready||o.worldmap_timed_scripts)return false;
            Check(page.Word(0x270)==~0u,"WorldMap arrival retains pending UI target");Check(o.inventory_money==money_&&o.trade_items==items_&&!page.Visible()&&!view->Snapshot().document_open,"WorldMap destination inventory/document lifecycle");if(++scene_frames_<30)return false;capture(out_/("worldmap-sdk-scene-"+std::to_string(leg_)+".rgba"));
            total_flight_frames_+=flight_frames_;total_loading_frames_+=o.loading_frames-loading_before_;
            if(leg_==0){leg_=1;destination_="M11";stage_=0;start_=frames_;return false;}
            std::ofstream receipt(out_/"gameplay.json");receipt<<"{\"status\":\"passed\",\"scope\":\"synthetic SDK map entry with real worldMap.csb flight and destination\",\"menu_backend\":\"rmlui\",\"load_backend\":\"rmlui\",\"loading_backend\":\"rmlui\",\"worldmap_backend\":\"rmlui\",\"legacy_layout_absent\":true,\"synthetic_entry\":true,\"original_npc_interaction\":false,\"actual_sdk_initializer\":true,\"actual_destination_loading\":true,\"actual_scene_round_trip\":true,\"cached_controller_reused\":true,\"destination_scripts_retired\":true,\"legs\":2,\"ordinary_input\":true,\"state11\":true,\"same_context_wait\":true,\"temporary_xml_retired\":true,\"actor_frozen\":true,\"pointer_cancel\":true,\"confirmation_cancel\":true,\"original_flight_timer\":true,\"document_release\":true,\"inventory_unchanged\":true,\"source_world\":\"M11\",\"source_area\":\"1\",\"source_story\":70700,\"world\":\""<<o.world<<"\",\"area\":\""<<o.area<<"\",\"story\":"<<o.story<<",\"flight_frames\":"<<total_flight_frames_<<",\"destination_loading_frames\":"<<total_loading_frames_<<",\"post_action_scene_frames\":"<<scene_frames_<<",\"probe_frames\":"<<frames_<<",\"full_game_teardown\":false,\"all_ui_migrated\":false}";Check(bool(receipt),"WorldMap SDK receipt");stage_=9;return true;
        }
        return stage_==9;
    }
};
NativeWorldMapScriptProbe::NativeWorldMapScriptProbe(std::filesystem::path out,WaitFactory factory,Layout layout):impl_(std::make_unique<Impl>(std::move(out),std::move(factory),std::move(layout))){}
NativeWorldMapScriptProbe::~NativeWorldMapScriptProbe()=default;
bool NativeWorldMapScriptProbe::Observe(const NativeSmokeObservation& o,bool ready,const std::function<void(const std::filesystem::path&)>& capture){return impl_->Observe(o,ready,capture);}
}
