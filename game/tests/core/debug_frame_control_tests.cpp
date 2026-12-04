#include "core/session/debug_frame_control.h"
#include "core/base/debug_playback.h"
#include "core/session/gameplay_crt_random.h"
#include "core/base/diagnostic_snapshots.h"
#include "core/tasks/wobble_task.h"
#include <bit>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;
namespace {
void Check(bool value){if(!value)throw std::runtime_error("debug frame control contract failed");}
bool Ok(const std::string& reply){return reply.find("\"ok\":true")!=reply.npos;}
struct WobbleRuntime final:pal4::IWobbleTaskRuntime {
    EffectTaskClock clock;unsigned updates{};float y{};
    explicit WobbleRuntime(EffectTaskClock value):clock(std::move(value)){}
    void ConstructBase(pal4::WobbleTaskState&)override{}
    void DestroyBase(pal4::WobbleTaskState&)override{}
    unsigned ResolvePositionFacet(unsigned owner,std::string_view name)override{Check(owner==17&&name=="PositionTask");return 49;}
    unsigned TickCountMilliseconds()override{return (*clock)();}
    void MovePosition(unsigned facet,float x,float value,float z,bool relative)override{
        Check(facet==49&&x==0&&z==0&&relative);y+=value;++updates;
    }
};
}
int main()try{
    unsigned platform=72;DebugFrameControl control([&]{return platform;});
    auto reader=control.Reader();Check((*reader)()==72);platform=83;Check((*reader)()==83);
    Check(!Ok(control.SetEffectTick("@1 EFFECT_TICK 250",1,false)));
    Check(!control.Controlled());
    Check(!Ok(control.SetEffectTick("EFFECT_TICK 250",1,true)));
    Check(!Ok(control.SetEffectTick("@1 EFFECT_TICK 4294967296",1,true)));
    const auto receipt=control.SetEffectTick("@1 EFFECT_TICK 250",1,true);Check(Ok(receipt));
    Check(control.SetEffectTick("@1 EFFECT_TICK 250",1,true)==receipt);
    Check(!Ok(control.SetEffectTick("@1 EFFECT_TICK 251",1,true)));
    Check(!Ok(control.SetEffectTick("@2 EFFECT_TICK 251",1,true)));
    Check(control.Controlled()&&control.TickArmed()&&(*reader)()==250&&(*reader)()==250);
    Check(!control.StepIssue("STEP 2",0).empty()&&!control.StepIssue("ADVANCE 17",0).empty());
    Check(!control.StepIssue("PAUSE 0",0).empty()&&!control.StepIssue("STEP 1",1).empty());
    Check(control.StepIssue("STEP 1",0).empty()&&control.BeginFrame());
    WobbleRuntime runtime(reader);pal4::WobbleTaskState task{};pal4::WobbleTask::Construct(task,runtime);
    task.words[16]=17;task.words[18]=std::bit_cast<unsigned>(2.f);task.words[19]=std::bit_cast<unsigned>(3.f);
    Check(pal4::WobbleTask::Start(task,runtime)==1);Check(pal4::WobbleTask::Update(task,runtime)==1);
    Check(runtime.updates==1&&runtime.y==static_cast<float>(std::sin(.5)*3.0));
    Check((*reader)()==250&&!control.BeginFrame()&&!control.StepIssue("STEP 1",0).empty());
    Check(Ok(control.SetEffectTick("@2 EFFECT_TICK 500",2,true))&&control.BeginFrame());
    const auto before=runtime.y;Check(pal4::WobbleTask::Update(task,runtime)==1);
    Check(runtime.y==before+static_cast<float>(std::sin(1.0)*3.0));
    Check(pal4::WobbleTask::Stop(task)==1);pal4::WobbleTask::Destroy(task,runtime);
    Check(!Ok(control.SetEffectTick("@3 EFFECT_TICK OFF",3,false)));
    Check(Ok(control.SetEffectTick("@3 EFFECT_TICK OFF",3,true))&&!control.Controlled());
    platform=99;Check((*reader)()==99&&control.StepIssue("PAUSE 0",0).empty());
    EffectTaskClock retained;
    {DebugFrameControl temporary([]{return 123u;});retained=temporary.Reader();}
    Check((*retained)()==123u);
    DebugFrameControl epoch([]{return 777u;});Check(!epoch.SeedReader());
    epoch.ConfigureSeedEpoch(1700000000u);auto epoch_reader=epoch.SeedReader();
    GameplayCrtRandom original_time_consumer(epoch_reader);
    Check(original_time_consumer.Time()==1700000000u&&original_time_consumer.Time()==1700000000u);
    // Waiting completed=0 freezes particle time, but never overrides Wobble.
    Check((*epoch.Reader())()==777u&&epoch.StepIssue("STEP 1",0).empty());
    epoch.LatchCompletedFrames(58);Check(original_time_consumer.Time()==1700000000u);
    epoch.LatchCompletedFrames(59);Check(original_time_consumer.Time()==1700000001u);
    const auto rng=original_time_consumer.Snapshot();Check(rng.time_reads==4&&rng.seeds==0&&rng.draws==0);
    Check(!epoch.StepIssue("STEP_MS 18",0).empty()&&epoch.StepIssue("STEP 2",0).empty());
    Check(epoch.StepIssue("ADVANCE 34",0).empty());
    Check(epoch.StepIssue("STEP_MS 17",0).empty());
    DebugPlayback batch;batch.Request("STEP_MS 17");batch.Request("STEP 60");
    for(unsigned frame=0;frame<60;++frame){
        const auto plan=batch.Next(0.f,false,false);Check(plan.queued&&plan.frames>0);
        epoch.LatchCompletedFrames(batch.CompletedFrames());Check(epoch.BeginFrame());
        Check(original_time_consumer.Time()==1700000000u+(frame*17u)/1000u);
        batch.CompleteFrame(plan.queued);
    }
    Check(batch.CompletedFrames()==60u&&batch.PendingFrames()==0u);
    Check(Ok(epoch.ArmDialogueHold("@9 HOLD_DIALOG1",true))&&epoch.ObserveRenderedDialogue(true,true));
    epoch.CompleteDialogueCapture(true,1);Check(!epoch.StepIssue("PAUSE 0",0).empty());
    std::function<unsigned()> retained_seed;
    {DebugFrameControl temporary;temporary.ConfigureSeedEpoch(1700000000u);retained_seed=temporary.SeedReader();}
    Check(retained_seed()==1700000000u);
    DebugPlayback playback;const auto input_before=playback.Status();
    DebugFrameControl hold;
    Check(!Ok(hold.ArmDialogueHold("@7 HOLD_DIALOG1",false)));
    const auto armed=hold.ArmDialogueHold("@7 HOLD_DIALOG1",true);Check(Ok(armed));
    Check(!hold.StepIssue("STEP 1",0).empty()&&!hold.StepIssue("ADVANCE 17",0).empty());
    Check(hold.ArmDialogueHold("@7 HOLD_DIALOG1",false)==armed);
    Check(playback.Status()==input_before&&!playback.TakeInput().held);
    Check(!hold.ObserveRenderedDialogue(false,true)&&!hold.ObserveRenderedDialogue(true,false));
    Check(hold.ObserveRenderedDialogue(true,true)&&!hold.ObserveRenderedDialogue(true,true));
    playback.Request("PAUSE 1");hold.CompleteDialogueCapture(true,15);
    Check(playback.Paused()&&!playback.TakeInput().held);
    Check(hold.DialogueStatus().find("\"capture_valid\":true")!=std::string::npos);
    Check(hold.DialogueStatus().find("\"boundary\":15")!=std::string::npos);
    Check(Ok(hold.ArmDialogueHold("@8 HOLD_DIALOG1",true))&&hold.ObserveRenderedDialogue(true,true));
    hold.CompleteDialogueCapture(false,15);Check(hold.DialogueStatus().find("\"capture_valid\":false")!=std::string::npos);
    DiagnosticSnapshots snapshots;
    Check(snapshots.Publish("effect_clock",control.Status())&&snapshots.Publish("dialog_hold",hold.DialogueStatus()));
    Check(snapshots.Request("DIAG OPEN effect_clock").find("\"available\":true")!=std::string::npos);
    Check(snapshots.Request("DIAG OPEN dialog_hold").find("\"available\":true")!=std::string::npos);
    for(const auto* channel:{"gpu_presentation","gpu_presentation_trace","crt_seed"}){
        Check(snapshots.Publish(channel,"{\"ok\":true}"));
        Check(snapshots.Request(std::string("DIAG OPEN ")+channel).find("\"available\":true")!=std::string::npos);
    }
    std::cout<<"default/shared tick, real Wobble/CRT time consumers, epoch second boundary, guarded idempotence, one-frame latch, no-key dialogue hold and capture failure passed\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
