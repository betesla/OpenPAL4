#include "core/base/debug_playback.h"
#include <bit>
#include <iostream>
#include <stdexcept>
using pal4::portable::DebugPlayback;
void Check(bool valid){if(!valid)throw std::runtime_error("debug playback contract failed");}
int main(){try{
    DebugPlayback control;
    const float elapsed=.0137f;
    auto plan=control.Next(elapsed,false,false);
    Check(plan.step==elapsed && control.FrameStep(plan,elapsed)==elapsed);
    Check(control.Status().find("\"fixed_step_ms\":0")!=std::string::npos);
    Check(control.Next(.02f,false,false).frames==1);
    Check(control.Next(.02f,true,false).frames==8);
    Check(control.Next(.02f,true,true).frames==1);
    control.Request("KEY A TAP");auto input=control.TakeInput();Check(input.down==1 && input.held==1);
    input=control.TakeInput();Check(!input.down && !input.held);
    control.Request("KEY X DOWN");input=control.TakeInput();Check(input.down==4 && input.held==4);
    input=control.TakeInput();Check(input.down==0 && input.held==4);
    control.Request("KEY X UP");Check(!control.TakeInput().held);
    const auto receipt=control.Request("@1 STEP 10");Check(control.Request("@1 STEP 10")==receipt);
    Check(receipt.find("\"request_id\":1,")!=std::string::npos);
    Check(control.Request("DEBUG_STATUS").find("request_id")==std::string::npos);
    Check(DebugPlayback::CorrelateReply("@123 STEP 1","{\"ok\":false}")=="{\"request_id\":123,\"ok\":false}");
    Check(DebugPlayback::CorrelateReply("@-1 STEP 1","{\"ok\":false}")=="{\"ok\":false}");
    Check(control.Request("@1 STEP 11").find("false")!=std::string::npos);
    Check(control.Paused());plan=control.Next(.02f,false,false);Check(plan.frames==8 && plan.queued);
    Check(control.Status().find("\"completed_frames\":0")!=std::string::npos);
    for(unsigned i=0;i<plan.frames;++i)control.CompleteFrame(plan.queued);
    plan=control.Next(.02f,false,false);Check(plan.frames==2 && plan.step==1.f/60);
    control.CompleteFrame(true);control.CompleteFrame(true);Check(!control.Next(.02f,false,false).frames);
    Check(control.Request("STEP_MS 17").find("\"step_ms\":17")!=std::string::npos);
    control.Request("STEP 10");Check(control.Next(.02f,false,false).step==17.f/1000.f);
    Check(control.Request("STEP_MS 0").find("false")!=std::string::npos);
    for(unsigned i=0;i<10;++i){Check(control.Next(.02f,false,false).step==17.f/1000.f);control.CompleteFrame(true);}
    Check(!control.Next(.02f,false,false).frames);
    for(const auto& [milliseconds,bits]:{std::pair{18,0x3c9374bdu},std::pair{20,0x3ca3d70bu},std::pair{50,0x3d4ccccdu}}){
        control.Request("STEP_MS "+std::to_string(milliseconds));control.Request("STEP 1");
        Check(std::bit_cast<unsigned>(control.Next(.02f,false,false).step)==bits);control.CompleteFrame(true);
    }
    DebugPlayback fixed;
    fixed.Request("FIXED_STEP_MS 18");
    Check(fixed.Status().find("\"fixed_step_ms\":18")!=std::string::npos);
    fixed.Request("STEP_MS 20");fixed.Request("STEP 1");
    plan=fixed.Next(.001f,false,false);
    Check(plan.queued && std::bit_cast<unsigned>(plan.step)==0x3ca3d70bu &&
          std::bit_cast<unsigned>(fixed.FrameStep(plan,.05f))==0x3ca3d70bu);
    fixed.CompleteFrame(true);
    fixed.Request("PAUSE 0");
    plan=fixed.Next(.001f,false,false);
    Check(!plan.queued && std::bit_cast<unsigned>(plan.step)==0x3c9374bdu &&
          std::bit_cast<unsigned>(fixed.FrameStep(plan,.001f))==0x3c9374bdu);
    const auto fixed_status=fixed.Status();
    for(const auto* command:{"FIXED_STEP_MS","FIXED_STEP_MS -1","FIXED_STEP_MS 1",
                             "FIXED_STEP_MS 16","FIXED_STEP_MS 51","FIXED_STEP_MS 17 extra"}){
        Check(fixed.Request(command).find("false")!=std::string::npos);
        Check(fixed.Status()==fixed_status);
    }
    fixed.Request("FIXED_STEP_MS 0");
    Check(fixed.Status().find("\"fixed_step_ms\":0")!=std::string::npos);
    plan=fixed.Next(0.f,false,false);
    Check(plan.step==0.f && fixed.FrameStep(plan,.007f)==.007f);
    control.Request("STEP_MS 17");
    control.Request("ADVANCE 35");Check(control.Status().find("\"pending_frames\":3")!=std::string::npos);
    for(unsigned i=0;i<3;++i)control.CompleteFrame(true);
    control.Request("STEP_MS 0");
    control.Request("ADVANCE 1000");unsigned completed{};
    while((plan=control.Next(.01f,false,false)).frames){for(unsigned i=0;i<plan.frames;++i){control.CompleteFrame(plan.queued);++completed;}}
    Check(completed==60);control.Request("PAUSE 0");control.Request("RATE 4");Check(control.Next(.02f,false,false).frames==1 && control.Next(.02f,true,false).frames==4);
    control.Request("FAST_FORWARD 21");Check(control.TakeInput().held & DebugPlayback::button_x);
    Check(!control.StopAtDialog(true,20,10,10));Check(!control.StopAtDialog(true,21,4,10));
    Check(control.StopAtDialog(true,21,10,10));Check(!(control.TakeInput().held & DebugPlayback::button_x));
    Check(control.Next(.02f,false,false).frames==1);
    control.Request("STICK 0.5 -1");input=control.TakeInput();Check(input.stick && input.x==.5f && input.y==-1);
    control.Request("LOOK -1 1");input=control.TakeInput();Check(input.look && input.rx==-1 && input.ry==1);
    control.Request("RELEASE_ALL");input=control.TakeInput();Check(!input.stick && !input.look && !input.held);
    for(const auto* command:{"RATE 17","PAUSE 2","STEP -1","ADVANCE 60001","KEY BAD TAP","STICK 2 0","LOOK nan 1","@-1 STEP 1"})Check(control.Request(command).find("false")!=std::string::npos);
    for(unsigned i=2;i<70;++i)control.Request("@"+std::to_string(i)+" RATE 1");
    Check(control.Request("@1 STEP 10").find("expired")!=std::string::npos);
    Check(control.Request("@1 STEP 10").find("\"request_id\":1,")!=std::string::npos);
    std::cout<<"debug input edges, held X, bounded complete-frame stepping and idempotent receipts passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
