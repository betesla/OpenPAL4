#pragma once
#include "core/scripting/native_angelscript_engine.h"
#include "core/scripting/native_game_script_callbacks.h"
#include "core/scripting/native_script_frame_runner.h"
#include "core/scripting/native_script_tutorial_runtime.h"
#include "ui/game/native_poetry_dialog.h"
#include "ui/game/native_ui_frame_update.h"
#include "core/session/native_game_timer_queue.h"
#include "ui/game/poetry_view.h"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <set>
#include <cmath>
#include <bit>
#include <stdexcept>
namespace pal4::rmlui::test {
template<class WaitFactory,class Capture>
void VerifyNativePoetry(std::unique_ptr<NativePoetryDialog>& poetry,NativeUiFrameUpdate& frames,
                        NativeGameTimerQueue& timers,const std::filesystem::path& output,
                        WaitFactory make_wait,Capture capture){
    const auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    check(!poetry,"poetry probe starts without an existing page");
    NativeAngelScriptEngine engine;
    constexpr char source[]=
        "void Wait0(){global_mvar=10;giShowPoetry(0,true);global_mvar=11;}"
        "void Wait1(){global_mvar=20;giShowPoetry(1,true);global_mvar=21;}"
        "void Open0(){giShowPoetry(0,false);global_mvar=30;}"
        "void Open1(){giShowPoetry(1,false);global_mvar=31;}";
    check(engine.Raw()->AddScriptSection("poetry_ui","poetry_ui.cs",source,sizeof(source)-1)>=0&&engine.Raw()->Build("poetry_ui")>=0,"compile actual giShowPoetry test scripts");
    NativeScriptFrameRunner runner(engine);auto wait=make_wait(runner.Context());
    NativeGameScriptServices services{};services.poetry=wait.get();
    NativeGameScriptCallbacks callbacks(services);engine.SetCallbacks(&callbacks);
    std::ofstream trace(output/"poetry-alpha.jsonl");trace<<std::setprecision(9);
    unsigned total_ticks{},captures{};
    const auto take=[&](std::string name){
        const auto view=poetry?poetry->View():nullptr;
        const auto before=view?view->Snapshot():portable::PoetrySnapshot{};
        capture(output/(name+".rgba"));++captures;
        if(view)check(view->Snapshot().alpha==before.alpha&&view->Snapshot().presented==before.presented,"draw-only poetry capture changed game animation");
    };
    for(unsigned index=0;index<2;++index){
        runner.Queue("poetry_ui",index?"Wait1":"Wait0");
        check(runner.Tick(0,wait.get())==NativeScriptFrameStatus::suspended&&wait->BlocksScript()&&poetry&&poetry->Visible(),"giShowPoetry suspends actual SDK context on visible page");
        auto view=poetry->View();check(bool(view),"poetry uses injected ordinary view");
        const auto initial=view->Snapshot();
        check(initial.index==index&&initial.presented&&initial.document_open&&!initial.enabled,"poetry source root is visible and disabled");
        std::ofstream geometry(output/("poetry-geometry-"+std::to_string(index)+".json"));geometry<<std::setprecision(9)<<"{\"index\":"<<index<<",\"letters\":[";
        for(unsigned i=0;i<28;++i){
            check(poetry->CharacterAlpha(i)==0,"original poem starts with transparent glyphs");
            const auto box=view->LetterRectangle(i);geometry<<(i?",":"")<<'['<<box[0]<<','<<box[1]<<','<<box[2]<<','<<box[3]<<']';
        }geometry<<"]}";geometry.close();check(bool(geometry),"poetry geometry evidence");
        take("poetry-"+std::to_string(index)+"-hidden-glyphs");
        (void)frames.Update(.1);
        check(std::abs(poetry->CharacterAlpha(0)-.1f)<.000001f&&poetry->CharacterAlpha(1)==0,"poetry advances once at special-frame boundary");
        take("poetry-"+std::to_string(index)+"-first");
        auto status=runner.Status();unsigned ticks{};std::set<unsigned> pauses;bool fade_captured{};
        while(status==NativeScriptFrameStatus::suspended&&ticks++<2400){
            (void)frames.Update(1.0/60.0);
            if(poetry->Visible()){
                const auto frame=poetry->FrameAddress();
                const auto letter=*reinterpret_cast<const unsigned*>(frame+172u);
                const bool paused=*reinterpret_cast<const unsigned char*>(frame+180u)!=0;
                trace<<"{\"index\":"<<index<<",\"tick\":"<<ticks<<",\"letter\":"<<letter<<",\"paused\":"<<(paused?"true":"false")<<",\"alpha\":[";
                for(unsigned i=0;i<28;++i){const auto alpha=poetry->CharacterAlpha(i);check(std::bit_cast<unsigned>(alpha)==std::bit_cast<unsigned>(view->Snapshot().alpha[i]),"RmlUi opacity retains exact game float");trace<<(i?",":"")<<alpha;}
                trace<<"]}\n";
                if(paused&&pauses.insert(letter).second)take("poetry-"+std::to_string(index)+"-pause-"+std::to_string(letter));
                if(letter==28&&!paused&&!fade_captured&&poetry->CharacterAlpha(0)<.8f){take("poetry-"+std::to_string(index)+"-fade");fade_captured=true;}
            }
            status=runner.Tick(1.f/60,wait.get());
        }
        check(status==NativeScriptFrameStatus::finished&&!wait->BlocksScript()&&!poetry->Visible()&&!view->Snapshot().document_open&&engine.GlobalStoryVariable()==int(index?21:11)&&ticks>1200,"poetry completes original pauses/fade and resumes same script after call");
        check(pauses==std::set<unsigned>{7,14,21,28}&&fade_captured,"poetry four original line pauses and final fade");
        total_ticks+=ticks;take("poetry-"+std::to_string(index)+"-closed");
    }
    const auto events_before=timers.EventCount();
    runner.Queue("poetry_ui","Open0");check(runner.Tick(0,wait.get())==NativeScriptFrameStatus::finished&&!wait->BlocksScript()&&poetry->Visible()&&engine.GlobalStoryVariable()==30,"nonwaiting poem continues immediately");
    auto replaced=poetry->View();unsigned pause_ticks{};
    while(!*reinterpret_cast<const unsigned char*>(poetry->FrameAddress()+180u)&&pause_ticks++<600)(void)frames.Update(1.0/60.0);
    check(pause_ticks<600&&timers.EventCount()==events_before+1,"replacement fixture has real pending PoetryResume event");
    runner.Queue("poetry_ui","Open1");check(runner.Tick(0,wait.get())==NativeScriptFrameStatus::finished&&poetry->Visible()&&engine.GlobalStoryVariable()==31&&!replaced->Snapshot().document_open&&timers.EventCount()==events_before+1,"replacement closes old page and retains cancelled event node until update");
    // ReleaseEventByName releases the callback immediately. The original queue
    // unlinks its empty node on the next nonzero Update, not during cancellation.
    (void)frames.Update(1.0/60.0);
    check(timers.EventCount()==events_before&&poetry->CharacterAlpha(0)>0,"original queue removes cancelled PoetryResume node without invoking it");
    take("poetry-replaced");poetry->Close();check(!poetry->Visible()&&!poetry->View()->Snapshot().document_open,"explicit poem close releases document");
    bool failed{};try{poetry->Show(99);}catch(const std::exception&){failed=true;}
    check(failed&&!poetry->Visible()&&!poetry->View(),"missing poem cleans partial view and remains closed");
    poetry->Show(0);(void)frames.Update(.1);check(poetry->Visible()&&poetry->CharacterAlpha(0)>0,"poetry reopens after resource failure");
    take("poetry-reopened");poetry->Close();poetry.reset();
    check(timers.EventCount()==events_before,"poetry normal owner retirement preserves unrelated events");
    trace.close();check(bool(trace),"poetry alpha trace evidence");engine.SetCallbacks(nullptr);
    std::ofstream report(output/"gameplay.json");
    report<<"{\"status\":\"passed\",\"scope\":\"actual native giShowPoetry with RmlUi\",\"waiting_layouts\":2,\"line_pauses\":8,\"nonwaiting_calls\":2,\"ticks\":"<<total_ticks<<",\"captures\":"<<captures<<",\"exact_opacity_floats\":true,\"replacement_timer_cancelled\":true,\"missing_resource_recovered\":true,\"normal_owner_retired\":true,\"bounded_script_fixture\":true,\"natural_story_entry\":false,\"all_ui_migrated\":false}";
    check(bool(report),"poetry gameplay receipt");
}
}
