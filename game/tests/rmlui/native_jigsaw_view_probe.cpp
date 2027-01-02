#include "native_jigsaw_view_probe.h"
#include "core/scripting/native_angelscript_engine.h"
#include "core/scripting/native_script_frame_runner.h"
#include "core/scripting/native_script_puzzle_runtime.h"
#include "core/scripting/native_game_script_callbacks.h"
#include "ports/windows_rw/package/native_arena_load_runtime.h"
#include "ports/windows_rw/ui/native_cegui_ui_session.h"
#include "ui/game/native_puzzle_window.h"
#include "ui/game/native_modern_gamepad_ui.h"
#include "ui/game/native_puzzle_board.h"
#include "core/resources/native_game_database.h"
#include "core/base/game_text_conversion.h"
#include "core/base/game_text_format.h"
#include "ui/game/control_page_view.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <coroutine>
#include <exception>
#include <utility>

namespace pal4::rmlui::test {
namespace {
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Direction {unsigned key;JigsawDirection direction;};
constexpr std::array<Direction,4> kDirections{{{VK_LEFT,JigsawDirection::Left},
    {VK_RIGHT,JigsawDirection::Right},{VK_UP,JigsawDirection::Up},{VK_DOWN,JigsawDirection::Down}}};
struct ProbeTask {
    struct promise_type {
        std::exception_ptr error;
        ProbeTask get_return_object(){return ProbeTask(std::coroutine_handle<promise_type>::from_promise(*this));}
        std::suspend_always initial_suspend()noexcept{return {};}
        std::suspend_always final_suspend()noexcept{return {};}
        void return_void()noexcept{}
        void unhandled_exception()noexcept{error=std::current_exception();}
    };
    std::coroutine_handle<promise_type> handle;
    explicit ProbeTask(std::coroutine_handle<promise_type> h):handle(h){}
    ProbeTask(ProbeTask&& other)noexcept:handle(std::exchange(other.handle,{})){}
    ~ProbeTask(){if(handle)handle.destroy();}
    bool Advance(){
        if(!handle.done())handle.resume();
        if(handle.promise().error){const auto error=handle.promise().error;handle.destroy();handle={};std::rethrow_exception(error);}
        return handle.done();
    }
};
ProbeTask Run(NativeJigsawProbeHost h){
    Check(h.ui.HasUiPresentation(),"Jigsaw view probe requires modern UI");
    Check(h.ui.LoadImageset(h.install,"gamedata\\ui\\imagesets\\youshang_0.imageset")&&
        h.ui.LoadOriginalPuzzleFont(h.install),"Jigsaw independent DLL oracle source resources");
    NativePuzzleBoard oracle(GetModuleHandleW(L"CEGUIBase.dll"),h.database);
    NativeAngelScriptEngine engine;NativeScriptFrameRunner runner(engine);
    auto wait=h.wait(runner.Context());NativeGameScriptServices services{};
    services.puzzle=wait.get();services.puzzle_result=wait.get();
    NativeGameScriptCallbacks callbacks(services);engine.SetCallbacks(&callbacks);
    std::string source;
    for(unsigned type=0;type<12;++type)source+="void Open"+std::to_string(type)+
        "(){global_mvar=-1;giStartJigsawGame("+std::to_string(type)+
        ");global_mvar=giGetPuzzleGameResult();}\n";
    source+="void Ordinary(){global_mvar=-1;giStartPuzzleGame(0);global_mvar=giGetPuzzleGameResult();}\n";
    Check(engine.Raw()->AddScriptSection("jigsaw_probe","jigsaw.cs",source.data(),unsigned(source.size()))>=0&&
        engine.Raw()->Build("jigsaw_probe")>=0,"compile Jigsaw SDK entry/result callbacks");
    const auto tick=[&]{const auto result=runner.Tick(0.f,wait.get());
        if(result==NativeScriptFrameStatus::failed)throw std::runtime_error(runner.Error());return result;};
    std::string operation="initialization";
    const auto key=[&](unsigned vk){
        operation="key "+std::to_string(vk);
        const auto scan=MapVirtualKeyW(vk,MAPVK_VK_TO_VSC);
        Check(PostMessageW(h.window,WM_KEYDOWN,vk,LPARAM(1u|(scan<<16)))&&
            PostMessageW(h.window,WM_KEYUP,vk,LPARAM(0xc0000001u|(scan<<16))),"queue Jigsaw ordinary keyboard messages");
    };
    const auto pointer=[&](float x,float y){
        RECT client{};Check(GetClientRect(h.window,&client)&&client.right==800&&client.bottom==600,
            "Jigsaw probe currently accepts only source 800x600 profile");
        const auto point=MAKELPARAM(short(std::lround(x)),short(std::lround(y)));
        for(unsigned message:{WM_MOUSEMOVE,WM_LBUTTONDOWN,WM_LBUTTONUP})
            Check(PostMessageW(h.window,message,message==WM_LBUTTONDOWN?MK_LBUTTON:0,point)!=FALSE,"queue Jigsaw ordinary pointer messages");
    };
    unsigned element_checks{},directions{},accepted_moves{},success_moves{},exhaustion_moves{};
    std::vector<std::uint32_t> frozen_baseline;
    const auto frozen=[&]{Check(h.frozen_state()==frozen_baseline,"actual Jigsaw frames must freeze source world owner and ActorControl");};
    const auto compare=[&]{
        auto& layout=h.layout();const auto actual=layout.Elements(),expected=oracle.Elements();
        if(layout.Counter()!=oracle.Counter()||layout.HasActiveSelection()!=oracle.HasActiveSelection()||
           layout.CellSize()!=oracle.CellSize()||actual.size()!=expected.size())
            throw std::runtime_error("Jigsaw original board mismatch after "+operation+": budget="+std::to_string(layout.Counter())+"/"+std::to_string(oracle.Counter())+
                " selection="+std::to_string(layout.HasActiveSelection())+"/"+std::to_string(oracle.HasActiveSelection())+" elements="+std::to_string(actual.size())+"/"+std::to_string(expected.size()));
        const auto format=h.database.FindTableTextById("GameString",0xf5u);
        Check(bool(format),"source Jigsaw counter format missing");
        const auto text=ConvertGameTextToUtf8(FormatGameTextInteger(*format,oracle.Counter()));
        Check(text&&h.ui.UiPresentation()->Jigsaw()->Snapshot().controls.at("StaticStep").text==text,
            "Jigsaw page must display source counter text");
        for(std::size_t i=0;i<actual.size();++i){
            Check(actual[i].property==expected[i].property&&actual[i].origin==expected[i].origin&&actual[i].extent==expected[i].extent,
                "Jigsaw original board placement differs");++element_checks;
        }
    };
    const auto enter=[&](unsigned type){
        const auto function="Open"+std::to_string(type);runner.Queue("jigsaw_probe",function.c_str());
        Check(tick()==NativeScriptFrameStatus::suspended&&wait->BlocksScript()&&h.states.PuzzleActive(),
            "SDK enters and waits in actual Jigsaw state8");
        oracle.Initialize(int(type+6));Check(oracle.UsesMoveBudget()&&!oracle.Complete(),"all source Jigsaw layouts must use move budgets and start unsolved");
        auto page=h.ui.UiPresentation()->Jigsaw();
        Check(page&&page->Presented()&&*reinterpret_cast<const unsigned*>(h.layout().FrameAddress()+36u)==0,
            "modern Jigsaw owns its page without DLL layout root");
        frozen_baseline=h.frozen_state();h.render(0);frozen();compare();
        const auto budget=h.layout().Counter();h.render(1.25);frozen();compare();
        Check(h.layout().Counter()==budget,"elapsed seconds must not consume Jigsaw move budget");
    };
    const auto finish=[&](bool success){
        Check(!h.states.PuzzleActive()&&!h.layout().Visible(),"Jigsaw original close returns Scene and hides page");h.returned();
        Check(tick()==NativeScriptFrameStatus::finished&&!wait->BlocksScript()&&engine.GlobalStoryVariable()==int(success),
            "same SDK context resumes with actual Jigsaw result");
    };
    const auto select=[&](unsigned property){
        auto& layout=h.layout();const auto elements=layout.Elements();
        const auto found=std::find_if(elements.begin(),elements.end(),[&](const auto& e){return e.property==property;});
        Check(found!=elements.end(),"source Jigsaw property not found");
        const auto page=h.ui.UiPresentation()->Jigsaw();const auto r=page->Rectangle("StaticBoard");const auto cell=layout.CellSize();
        const auto x=r[0]+(found->origin[0]+.5f)*cell[0],y=r[1]+(found->origin[1]+.5f)*cell[1];
        Check(page->HitControl(x,y)=="StaticBoard","source Jigsaw tile must hit board control");
        pointer(x,y);(void)oracle.Pointer({r[0],r[1]},{x,y});
    };
    const auto move=[&](const Direction& d){
        const auto before=oracle.Counter();(void)oracle.Move(d.direction);key(d.key);
        if(oracle.Counter()<before)++accepted_moves;++directions;
    };
    for(unsigned type=0;type<12;++type){
        enter(type);co_await std::suspend_always{};frozen();compare();h.capture("jigsaw-layout-"+std::to_string(type));
        if(type==0){
            modern::Input input;
            unsigned now{};
            const auto sample=[&](bool a){
                modern::Sample pad;pad.connected=true;pad.buttons[0]=a;
                const auto context=h.gamepad.Query(false,false,false);
                Check(context.puzzle_board,"Jigsaw must own board controls");
                h.gamepad.Dispatch(input.Update(true,true,pad,context,now+=17),[&](unsigned vk,bool down){
                    (void)h.ui.ProcessFrameMessage(h.manager,h.window,down?WM_KEYDOWN:WM_KEYUP,vk,0u);
                });
                h.layout().RethrowEventError();
            };
            sample(false);sample(true);sample(false);
            Check(h.layout().HasActiveSelection()&&!h.layout().CycleFocus(true),"Jigsaw A picks up and locks focus");
            sample(true);sample(false);
            Check(!h.layout().HasActiveSelection()&&h.layout().CycleFocus(true)&&h.layout().CycleFocus(false),
                "Jigsaw A drops and allows shoulder focus cycling");
            compare();frozen();
        }
        key(VK_RETURN);co_await std::suspend_always{};oracle.Confirm();compare();frozen();
        for(unsigned i=0;i<2;++i){move(kDirections[i]);co_await std::suspend_always{};compare();frozen();Check(!oracle.Complete(),"navigation fixture unexpectedly solved Jigsaw");}
        key(VK_ESCAPE);co_await std::suspend_always{};oracle.ResetSelection();compare();frozen();Check(h.layout().Visible(),"first Jigsaw Escape only cancels selection");
        if(type%2){const auto page=h.ui.UiPresentation()->Jigsaw();const auto r=page->Rectangle("BtnClose");pointer(r[0]+r[2]/2,r[1]+r[3]/2);}
        else key(VK_ESCAPE);
        co_await std::suspend_always{};finish(false);
    }
    // Source image layout0: original image links require d at(1,0), a at(2,3), g at(2,2).
    enter(0);co_await std::suspend_always{};
    for(const auto& action:std::array<std::pair<unsigned,Direction>,3>{{{1,{VK_RIGHT,JigsawDirection::Right}},
        {4,{VK_RIGHT,JigsawDirection::Right}},{5,{VK_LEFT,JigsawDirection::Left}}}}){select(action.first);co_await std::suspend_always{};compare();frozen();move(action.second);co_await std::suspend_always{};compare();frozen();++success_moves;}
    Check(oracle.Complete()&&*reinterpret_cast<const std::uint8_t*>(h.manager+0x222u)==1,
        "ordinary Jigsaw moves produce original success result");
    Check(tick()==NativeScriptFrameStatus::suspended&&h.states.PuzzleActive(),"Jigsaw success must wait for delayed close");
    Check(!h.layout().CycleFocus(true),"Jigsaw result locks shoulder focus");
    h.retire_inactive();
    h.render(.5);h.capture("jigsaw-success");
    h.render(3.0);Check(h.layout().Visible()&&h.states.PuzzleActive(),"Jigsaw success stays open before four seconds");
    h.render(.6);finish(true);
    enter(0);co_await std::suspend_always{};select(2);co_await std::suspend_always{};compare();frozen();const auto initial_budget=h.layout().Counter();
    while(oracle.Counter()>0){
        Check(exhaustion_moves<200,"bounded Jigsaw original budget exhaustion");
        move(kDirections[exhaustion_moves%2?3:2]);co_await std::suspend_always{};compare();frozen();++exhaustion_moves;
        Check(!oracle.Complete(),"exhaustion fixture must not solve Jigsaw");
    }
    Check(exhaustion_moves==unsigned(initial_budget)&&h.layout().Counter()==0&&
        *reinterpret_cast<const std::uint8_t*>(h.manager+0x222u)==0&&h.states.PuzzleActive(),
        "actual accepted moves exhaust original budget and produce failure");
    h.render(.5);h.capture("jigsaw-exhausted");h.render(3.0);
    Check(h.layout().Visible()&&tick()==NativeScriptFrameStatus::suspended,"Jigsaw failure waits for original close event");
    h.render(.6);finish(false);
    runner.Queue("jigsaw_probe","Ordinary");
    Check(tick()==NativeScriptFrameStatus::suspended&&h.states.PuzzleActive(),"ordinary Puzzle can reopen after inactive owner retirement");
    frozen_baseline=h.frozen_state();co_await std::suspend_always{};
    {
        const auto ordinary=h.ui.UiPresentation()->Puzzle();Check(ordinary&&ordinary->Presented(),"ordinary view factory recreates retired page");
        h.render(0);frozen();h.capture("ordinary-after-jigsaw");
        const auto r=ordinary->Rectangle("BtnClose");pointer(r[0]+r[2]/2,r[1]+r[3]/2);co_await std::suspend_always{};
        Check(!ordinary->Presented()&&!ordinary->Snapshot().document_open,"recreated ordinary page closes through source button");
    }
    finish(false);
    engine.SetCallbacks(nullptr);h.stop();
    Check(!h.ui.UiPresentation()->Jigsaw()&&!h.ui.UiPresentation()->Puzzle(),"both minigame view owners released");
    std::cout<<"Native Jigsaw view: layouts=12 SDK_fixture=1 actual_state=8 DLL_root=0 window_messages=1 source_move_budget=1 direction_steps="<<directions
        <<" accepted_moves="<<accepted_moves<<" element_checks="<<element_checks<<" pointer_close=6 success_moves="<<success_moves
        <<" exhaustion_moves="<<exhaustion_moves<<" actual_success=1 actual_failure=1 SDK_resume=1 inactive_retirement=1 ordinary_recreated=1 released=1\n";
}
} // namespace
class NativeJigsawViewProbe::Impl {
public:
    ProbeTask task;
    explicit Impl(NativeJigsawProbeHost host):task(Run(std::move(host))){}
};
NativeJigsawViewProbe::NativeJigsawViewProbe(NativeJigsawProbeHost host):impl_(std::make_unique<Impl>(std::move(host))){}
NativeJigsawViewProbe::~NativeJigsawViewProbe()=default;
bool NativeJigsawViewProbe::Observe(){return impl_->task.Advance();}
} // namespace pal4::rmlui::test
