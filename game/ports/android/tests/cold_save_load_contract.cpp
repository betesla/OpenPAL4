#include "android_cold_save_load.h"
#include "rendered_scene_checkpoint_hold.h"
#include "core/base/diagnostic_snapshots.h"
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F> void Fails(F&& call,std::string_view expected){
    try{call();}catch(const std::exception& error){Check(error.what()==expected,"failure boundary changed");return;}
    throw std::runtime_error("expected failure was accepted");
}
}
int main()try{
    using pal4::android::ColdSaveLoadQueue;
    for(const auto slot:{0,7,95,99})
        Check(ColdSaveLoadQueue::ParseSlot(std::to_string(slot))==slot,"numbered save slot changed");
    for(const auto text:{"","-1","+95","100","95x"," 95","95 ","2147483648"})
        Fails([&]{(void)ColdSaveLoadQueue::ParseSlot(text);},"save slot must be an integer in 0..99");
    ColdSaveLoadQueue queue;
    Fails([&]{queue.Queue(95,"",false,false);},"save load requires the cold main menu");
    Fails([&]{queue.Queue(95,"",true,true);},"save load requires an unpaused cold main menu");
    Check(!queue.Pending(),"rejected callbacks queued a load");
    queue.Queue(95,"@41 LOAD_SLOT 95",true,false);
    Fails([&]{queue.Queue(7,"",true,false);},"a cold save load is already queued");
    unsigned calls{};
    const auto loader=[&](std::int32_t slot){++calls;Check(slot==95,"queued slot was replaced");};
    Check(!queue.Consume(true,false,loader)&&calls==0&&queue.Pending(),"load ran before a current render context");
    const auto done=queue.Consume(true,true,loader);
    Check(done&&done->slot==95&&done->command=="@41 LOAD_SLOT 95"&&calls==1&&!queue.Pending(),"render load lost slot/correlation or did not consume once");
    Check(!queue.Consume(true,true,loader)&&calls==1,"load repeated on the next render frame");
    queue.Queue(95,"",true,false);
    Fails([&]{queue.Consume(false,true,loader);},"queued save load lost its cold main menu");
    Check(calls==1&&!queue.Pending(),"lost-menu request loaded or remained armed");
    queue.Queue(95,"",true,false);
    Fails([&]{queue.Consume(true,true,[&](auto){++calls;throw std::runtime_error("saved monster cache restoration is not bound");});},
          "saved monster cache restoration is not bound");
    Check(!queue.Pending()&&!queue.Consume(true,true,loader)&&calls==2,"real restore error was swallowed or automatically retried");
    queue.Queue(95,"@42 LOAD_SLOT_HOLD 95",true,false,true);
    Check(queue.Consume(true,true,loader)->hold_when_ready,"combined load lost its opt-in hold");
    using pal4::android::RenderedSceneCheckpoint;
    using pal4::android::RenderedSceneCheckpointHold;
    const RenderedSceneCheckpoint ready{7,true,true,true,true,true,true,true,false,false};
    bool RenderedSceneCheckpoint::* const required[]={
        &RenderedSceneCheckpoint::rendered,&RenderedSceneCheckpoint::scene_active,
        &RenderedSceneCheckpoint::arena_ready,&RenderedSceneCheckpoint::control_initialized,
        &RenderedSceneCheckpoint::control_enabled,&RenderedSceneCheckpoint::hud_bound,
        &RenderedSceneCheckpoint::wait_owners_bound};
    for(const auto member:required){
        RenderedSceneCheckpointHold hold;hold.Arm(7);auto missing=ready;missing.*member=false;
        Check(!hold.Observe(missing)&&hold.Armed(),"checkpoint held before a real owner was ready");
        Check(hold.Observe(ready)&&hold.CapturePending()&&!hold.Armed(),"first complete ready frame was not selected");
        Check(!hold.Observe(ready),"checkpoint requested another simulation frame");
        hold.CompleteCapture(true,23);
        Check(hold.Status().find("\"capture_valid\":true")!=std::string::npos,"capture acceptance lost");
        Check(hold.Status().find("\"boundary\":23")!=std::string::npos,"capture boundary changed");
    }
    RenderedSceneCheckpointHold hold;hold.Arm(7);
    Fails([&]{hold.Arm(7);},"invalid scene checkpoint arm");
    auto loading=ready;loading.load_pending=true;
    Check(!hold.Observe(loading)&&hold.Armed(),"loading frame accepted as checkpoint");
    auto changed=ready;changed.generation=8;
    Check(!hold.Observe(changed)&&hold.Cancelled()&&!hold.Armed(),"another scene accepted after the load");
    hold.Arm(7);auto failed=ready;failed.error=true;
    Check(!hold.Observe(failed)&&hold.Cancelled(),"host failure was hidden");
    hold.Arm(7);Check(hold.Observe(ready),"ready hold was lost");hold.CompleteCapture(false,23);
    Check(hold.Status().find("\"capture_valid\":false")!=std::string::npos,"failed GPU capture was accepted");
    Check(hold.CaptureFailed(),"failed capture did not expose its failure");
    hold.Arm(7);hold.Cancel();Check(hold.Cancelled()&&!hold.Observe(ready),"cancelled hold recaptured");
    pal4::portable::DiagnosticSnapshots snapshots;
    Check(snapshots.Publish("save_load_hold",hold.Status()),"ready hold channel was silently dropped");
    Check(snapshots.Request("DIAG OPEN save_load_hold").find("\"available\":true")!=std::string::npos,"ready hold snapshot was not readable");
    std::cout<<"{\"ok\":true,\"slot95\":true,\"cold_menu_only\":true,\"context_gate\":true,\"once_only\":true,\"restore_errors_preserved\":true,\"rendered_ready_hold\":true,\"each_owner_gate\":true,\"scene_change_cancel\":true,\"failed_capture_rejected\":true}\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
