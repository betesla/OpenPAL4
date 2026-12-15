#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "native_select_script_probe.h"
#include "native_smoke_observation.h"
#include "core/scripting/native_angelscript_engine.h"
#include "core/scripting/native_script_frame_runner.h"
#include "core/scripting/native_script_select_dialog_runtime.h"
#include "core/scripting/native_game_script_callbacks.h"
#include "ui/game/native_select_dialog_layout.h"
#include "ui/game/control_page_view.h"
#include <algorithm>
#include <fstream>
#include <utility>
namespace pal4::rmlui::test {
class NativeSelectScriptProbe::Impl final {
    std::filesystem::path out_;Layout layout_;
    NativeAngelScriptEngine engine_;NativeScriptFrameRunner runner_{engine_};
    std::unique_ptr<NativeScriptSelectDialogRuntime> wait_;
    std::unique_ptr<NativeGameScriptCallbacks> callbacks_;
    unsigned stage_{},choice_{},frames_{},start_{},visible_frames_{},scene_frames_{};
    unsigned story_{};int money_{};std::string world_,area_;
    std::vector<unsigned> actor_;
    std::map<unsigned,NativeSmokeObservation::TradeProperty> items_;
    static void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
    NativeScriptFrameStatus Tick(){const auto status=runner_.Tick(.017f,wait_.get());if(status==NativeScriptFrameStatus::failed)throw std::runtime_error(runner_.Error());return status;}
    void Start(const NativeSmokeObservation& o){actor_=o.select_actor_words;visible_frames_=0;runner_.Queue("rmlui_select_probe","Choose");Check(Tick()==NativeScriptFrameStatus::suspended&&wait_->BlocksScript(),"Select probe callback must suspend invoking SDK");stage_=1;start_=frames_;}
    static void Pointer(HWND window,std::array<float,4> r,bool cancel){RECT client{};Check(GetClientRect(window,&client)!=FALSE,"Select SDK client");const auto scale=std::min(client.right/800.f,client.bottom/600.f);
        const int x=int((client.right-800*scale)/2+(r[0]+r[2]*.5f)*scale),y=int((client.bottom-600*scale)/2+(r[1]+r[3]*.5f)*scale);const auto point=MAKELPARAM(x,y);
        for(unsigned message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP}){if(cancel&&message==WM_LBUTTONUP)Check(PostMessageW(window,WM_CANCELMODE,0,0)!=FALSE,"Select SDK pointer cancellation");Check(PostMessageW(window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,point)!=FALSE,"Select SDK ordinary pointer");}}
public:
    Impl(std::filesystem::path out,WaitFactory factory,Layout layout):out_(std::move(out)),layout_(std::move(layout)){
        constexpr char source[]="void Choose(){global_mvar=-1;giSelectDialogAddItem(\"1.Yes\");giSelectDialogAddItem(\"2.No\");giSelectDialogAddItem(\"3.Third\");giSelectDialogSetDefaultSelect(1);giShowSelectDialog(\"Select SDK probe\");global_mvar=giSelectDialogGetLastSelect();}";
        Check(engine_.Raw()->AddScriptSection("rmlui_select_probe","select.cs",source,sizeof(source)-1)>=0&&engine_.Raw()->Build("rmlui_select_probe")>=0,"Select probe compiles all four real SDK callbacks");
        wait_=factory(runner_.Context());Check(bool(wait_),"Select probe wait factory");NativeGameScriptServices services{};services.select_dialog=wait_.get();callbacks_=std::make_unique<NativeGameScriptCallbacks>(services);engine_.SetCallbacks(callbacks_.get());
    }
    ~Impl(){runner_.ClearExecution();wait_->ClearHandlers();engine_.SetCallbacks(nullptr);}
    bool Observe(const NativeSmokeObservation& o,bool ready,const std::function<void(const std::filesystem::path&)>& capture){
        ++frames_;Check(frames_-start_<900,"Select SDK probe stalled");
        if(stage_==0){if(!ready)return false;story_=o.story;world_=o.world;area_=o.area;money_=o.inventory_money;items_=o.trade_items;Start(o);return false;}
        Check(o.world==world_&&o.area==area_&&o.story==story_&&o.inventory_money==money_&&o.trade_items==items_,"Select SDK probe changed source game state/inventory");
        auto& page=layout_();const auto view=page.Presentation();Check(bool(view),"Select SDK probe requires production modern view");
        if(frames_%30==0){std::ofstream progress(out_/"select-sdk-progress.json");progress<<"{\"stage\":"<<stage_<<",\"choice\":"<<choice_<<",\"frame\":"<<frames_<<",\"state\":"<<o.game_state<<",\"visible\":"<<page.Visible()<<",\"wait\":"<<wait_->BlocksScript()<<"}";}
        const auto visible=[&]{Check(o.game_state==10&&o.select_modal_active&&o.select_modal_frame==page.FrameAddress()&&!o.select_live_documents&&page.Visible()&&view->Presented()&&o.select_legacy_absent,"Select SDK actual ModalFrame10/modern root/XML retirement");Check(actor_==o.select_actor_words,"Select SDK modal frames changed ActorControl");Check(Tick()==NativeScriptFrameStatus::suspended&&wait_->BlocksScript()&&engine_.GlobalStoryVariable()==-1,"visible Select must keep same SDK suspended");};
        const auto answer=[&]{std::string name;for(const auto& [control,state]:view->Snapshot().controls)if(state.text&&*state.text=="2.No"&&view->IsVisible(control,true)){Check(name.empty(),"ambiguous Select SDK row");name=control;}Check(!name.empty(),"Select SDK second row");return view->Rectangle(name);};
        if(stage_==1){visible();if(++visible_frames_<3)return false;capture(out_/("select-sdk-"+std::to_string(choice_)+".rgba"));
            if(choice_==4){runner_.ClearExecution();wait_->ClearHandlers();QueueSmokeKey(o.window,VK_ESCAPE,1);stage_=3;}
            else if(choice_==3){Pointer(o.window,answer(),true);stage_=2;}
            else {if(choice_==0)QueueSmokeKey(o.window,VK_ESCAPE,1);else {if(choice_==2){QueueSmokeKey(o.window,VK_DOWN,208);QueueSmokeKey(o.window,VK_DOWN,208);}QueueSmokeKey(o.window,VK_RETURN,28);}stage_=3;}return false;
        }
        if(stage_==2){visible();Check(page.LastSelection()==-1,"cancelled Select SDK pointer committed result");Pointer(o.window,answer(),false);stage_=3;return false;}
        if(stage_==3){if(page.Visible()){if(choice_!=4)visible();return false;}Check(!view->Snapshot().document_open,"Select SDK closure retains document");if(o.game_state!=1||o.select_modal_active)return false;
            if(choice_==4)Check(!wait_->BlocksScript()&&engine_.GlobalStoryVariable()==-1,"cancelled Select SDK executed continuation");
            else {const int expected=choice_==0?1:choice_==1?0:choice_==2?2:1;Check(Tick()==NativeScriptFrameStatus::finished&&!wait_->BlocksScript()&&engine_.GlobalStoryVariable()==expected&&page.LastSelection()==expected,"Select SDK Scene continuation/result");}
            ++choice_;stage_=choice_==5?5:4;scene_frames_=0;start_=frames_;return false;
        }
        if(stage_==4){if(ready&&++scene_frames_>=3)Start(o);return false;}
        if(stage_==5){Check(o.scene&&o.game_state==1&&!o.select_modal_active&&!page.Visible()&&!view->Snapshot().document_open,"Select SDK final Scene/owner release");if(++scene_frames_<30)return false;page.Close();view->Key(28);capture(out_/"select-sdk-scene.rgba");
            std::ofstream receipt(out_/"gameplay.json");receipt<<"{\"status\":\"passed\",\"scope\":\"synthetic SDK SelectDialog through actual game ModalFrame loop\",\"menu_backend\":\"rmlui\",\"load_backend\":\"rmlui\",\"loading_backend\":\"rmlui\",\"select_backend\":\"rmlui\",\"legacy_layout_absent\":true,\"legacy_dynamic_controls_absent\":true,\"synthetic_script\":true,\"original_npc_interaction\":false,\"ordinary_input\":true,\"modal_state10\":true,\"same_context_wait\":true,\"temporary_xml_retired\":true,\"modal_actor_frozen\":true,\"script_results\":[1,0,2,1],\"cancelled_continuation\":true,\"pointer_cancel\":true,\"document_release\":true,\"inventory_unchanged\":true,\"source_story_unchanged\":true,\"post_action_scene_frames\":"<<scene_frames_<<",\"frames\":"<<frames_<<",\"story\":"<<story_<<",\"area\":\""<<area_<<"\",\"all_ui_migrated\":false,\"full_game_teardown\":false}";Check(bool(receipt),"Select SDK receipt");stage_=6;return true;
        }
        return stage_==6;
    }
};
NativeSelectScriptProbe::NativeSelectScriptProbe(std::filesystem::path out,WaitFactory factory,Layout layout):impl_(std::make_unique<Impl>(std::move(out),std::move(factory),std::move(layout))){}
NativeSelectScriptProbe::~NativeSelectScriptProbe()=default;
bool NativeSelectScriptProbe::Observe(const NativeSmokeObservation& o,bool ready,const std::function<void(const std::filesystem::path&)>& capture){return impl_->Observe(o,ready,capture);}
}
