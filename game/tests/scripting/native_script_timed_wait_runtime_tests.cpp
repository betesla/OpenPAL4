#include "core/scripting/native_angelscript_engine.h"
#include "core/scripting/native_game_script_callbacks.h"
#include "core/scripting/native_script_frame_runner.h"
#include "core/scripting/native_script_timed_wait_runtime.h"

#include <iostream>
#include <stdexcept>
#include <float.h>

namespace {

void Check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

// Original5DFAD0: FLD remaining, FSUB delta, FSTP remaining. The live game
// thread's control word is007F (PC24); retain double storage/exponent range.
double OriginalWaitSubtract(double remaining,double elapsed) {
    double result{};
    __asm {
        fld qword ptr remaining
        fsub qword ptr elapsed
        fstp qword ptr result
    }
    return result;
}

void VerifyOriginalWaitPrecision() {
    unsigned int saved{},ignored{};
    _controlfp_s(&saved,0,0);
    struct Restore {unsigned int saved;~Restore(){unsigned int ignored;_controlfp_s(&ignored,saved,_MCW_PC);}} restore{saved};
    _controlfp_s(&ignored,_PC_24,_MCW_PC);
    pal4::NativeAngelScriptEngine engine;
    constexpr char source[]="void Wait170(){giWait(1.7);} void Large(){giWait(1.0e100);}";
    Check(engine.Raw()->AddScriptSection("precision","wait.cs",source,sizeof(source)-1u)>=0 &&
        engine.Raw()->Build("precision")>=0,"compile actual double-duration wait signatures");
    pal4::NativeScriptFrameRunner runner(engine);
    pal4::NativeScriptTimedWaitRuntime wait(runner.Context());
    pal4::NativeGameScriptServices services{};services.wait=&wait;
    pal4::NativeGameScriptCallbacks callbacks(services);engine.SetCallbacks(&callbacks);
    runner.Queue("precision","Wait170");
    Check(runner.Tick(0.f,&wait)==pal4::NativeScriptFrameStatus::suspended && wait.Remaining()==1.7,
        "actual SDK preserves double1.7 on registration");
    double expected=wait.Remaining();
    for(unsigned frame=1;frame<=101u;++frame){
        expected=OriginalWaitSubtract(expected,static_cast<double>(.017f));
        const bool closed=wait.Tick(.017f);
        Check(closed==(frame==101u) && wait.Waiting()==(frame<101u),
            "PC24 giWait1.7 remains open at100 frames and closes at101");
        Check(wait.Remaining()==(frame==101u?0.:expected),"native wait matches original FSUB at every frame");
    }
    runner.ClearExecution();wait.ClearHandlers();
    _controlfp_s(&ignored,_PC_53,_MCW_PC);
    runner.Queue("precision","Wait170");
    Check(runner.Tick(0.f,&wait)==pal4::NativeScriptFrameStatus::suspended,"register caller PC53 wait");
    for(unsigned frame=1;frame<=100u;++frame){
        const bool closed=wait.Tick(.017f);
        Check(closed==(frame==100u),"native wait honors caller PC53 instead of forcing a global PC24 mode");
    }
    _controlfp_s(&ignored,0,0);
    Check((ignored&_MCW_PC)==_PC_53,"wait leaves caller floating-point precision unchanged");
    runner.ClearExecution();wait.ClearHandlers();
    _controlfp_s(&ignored,_PC_24,_MCW_PC);
    runner.Queue("precision","Large");
    Check(runner.Tick(0.f,&wait)==pal4::NativeScriptFrameStatus::suspended,"register large double wait");
    const auto large=wait.Remaining();expected=OriginalWaitSubtract(large,static_cast<double>(.017f));
    Check(!wait.Tick(.017f) && wait.Waiting() && wait.Remaining()==expected,
        "PC24 wait retains double exponent range instead of narrowing to float");
    runner.ClearExecution();wait.ClearHandlers();
}

}  // namespace

int main() {
    try {
        pal4::NativeAngelScriptEngine engine;
        constexpr char source[] =
            "void Wait() { giWait(1.5); }";
        Check(engine.Raw()->AddScriptSection(
                  "timed_wait", "timed_wait.cs", source,
                  sizeof(source) - 1u) >= 0 &&
                  engine.Raw()->Build("timed_wait") >= 0,
              "compile original giWait callback signature");
        pal4::NativeScriptFrameRunner runner(engine);
        pal4::NativeScriptTimedWaitRuntime wait(runner.Context());
        pal4::NativeGameScriptServices services{};
        services.wait = &wait;
        pal4::NativeGameScriptCallbacks callbacks(services);
        engine.SetCallbacks(&callbacks);
        runner.Queue("timed_wait", "Wait");
        Check(runner.Tick(0.0f, &wait) ==
                  pal4::NativeScriptFrameStatus::suspended &&
                  wait.Waiting() && wait.Remaining() == 1.5,
              "giWait registers and suspends its original 1.5-second handler");
        Check(runner.Tick(1.0f, &wait) ==
                  pal4::NativeScriptFrameStatus::suspended &&
                  wait.Waiting() && wait.Remaining() == 0.5,
              "giWait stays suspended before its countdown ends");
        Check(runner.Tick(0.5f, &wait) ==
                  pal4::NativeScriptFrameStatus::finished &&
                  !wait.Waiting() && wait.Remaining() == 0.0,
              "giWait closes and resumes the same script context");
        auto* original_context = &runner.Context();
        runner.Queue("timed_wait", "Wait");
        Check(runner.Tick(0.0f, &wait) == pal4::NativeScriptFrameStatus::suspended &&
                  wait.Waiting(), "prepare a live wait for load cleanup");
        runner.ClearExecution();
        wait.ClearHandlers();
        Check(&runner.Context() == original_context &&
                  runner.Status() == pal4::NativeScriptFrameStatus::idle &&
                  runner.Error().empty() && !wait.Waiting() &&
                  wait.Remaining() == 0.0 && !wait.Tick(10.0f) &&
                  runner.Tick(0.0f) == pal4::NativeScriptFrameStatus::idle,
              "cleanup retains the borrowed context and removes the old countdown");
        runner.Queue("timed_wait", "Wait");
        Check(runner.Tick(0.0f, &wait) == pal4::NativeScriptFrameStatus::suspended &&
                  wait.Remaining() == 1.5 &&
                  runner.Tick(1.5f, &wait) == pal4::NativeScriptFrameStatus::finished,
              "same loaded module and wait service execute afresh after cleanup");
        runner.ClearExecution();
        wait.ClearHandlers();
        runner.ClearExecution();
        Check(runner.Status() == pal4::NativeScriptFrameStatus::idle,
              "repeated cleanup also accepts finished and idle contexts");
        runner.Queue("timed_wait", "Wait");
        for (unsigned step = 0; step < 64u && !wait.Waiting(); ++step)
            (void)runner.TickOriginal(0.0f, &wait);
        Check(wait.BlocksScript() && wait.Remaining() == 1.5,
              "original single-step runner reaches blocking timed wait");
        for (unsigned step = 0; step < 64u; ++step)
            Check(runner.TickOriginal(0.0f, &wait) == pal4::NativeScriptFrameStatus::suspended &&
                      wait.Remaining() == 1.5, "single-step VM must not bypass an unexpired wait");
        (void)runner.TickOriginal(1.5f, &wait);
        for (unsigned step = 0; step < 64u &&
                runner.Status() != pal4::NativeScriptFrameStatus::finished; ++step)
            (void)runner.TickOriginal(0.0f, &wait);
        Check(!wait.BlocksScript() && runner.Status() == pal4::NativeScriptFrameStatus::finished,
              "original runner resumes only after timed wait expires");
        VerifyOriginalWaitPrecision();
        std::cout << "PASS: native giWait frame runtime\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
