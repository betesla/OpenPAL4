#include "core/session/debug_frame_control.h"
#include "core/base/debug_playback.h"
#include "diagnostics/comparison_seed_clock.h"
#include <charconv>
#include <sstream>
#include <utility>
namespace pal4::portable {
namespace {
std::string Error(std::string_view request,const char* message){
    return DebugPlayback::CorrelateReply(request,std::string("{\"ok\":false,\"error\":\"")+message+"\"}");
}
bool Request(std::string_view text,std::uint64_t& id,std::string_view& command){
    const auto split=text.find(' ');if(!text.starts_with('@')||split==text.npos||split<=1)return false;
    const auto parsed=std::from_chars(text.data()+1,text.data()+split,id);
    if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+split||!id)return false;
    command=text.substr(split+1);return true;
}
}
struct DebugFrameControl::State {
    std::function<std::uint32_t()> platform;
    pal4::ComparisonSeedClock seed_clock=pal4::ComparisonSeedClock::Parse(nullptr,false,false,0);
    std::uint64_t seed_completed{},seed_reads{};
    bool controlled{},tick_armed{},hold_armed{},hold_capture{},hold_done{},hold_valid{};
    std::uint32_t tick{};std::uint64_t frames{},reads{},tick_request{},tick_boundary{},hold_request{},hold_boundary{};
    std::string tick_command,tick_receipt,hold_command,hold_receipt;
};
DebugFrameControl::DebugFrameControl(std::function<std::uint32_t()> platform):state_(std::make_shared<State>()){
    state_->platform=platform?std::move(platform):EffectPlatformTickMilliseconds;
}
EffectTaskClock DebugFrameControl::Reader()const{
    return std::make_shared<const std::function<std::uint32_t()>>([s=state_]{++s->reads;return s->controlled?s->tick:s->platform();});
}
void DebugFrameControl::ConfigureSeedEpoch(unsigned epoch){
    auto& s=*state_;if(s.frames||s.reads||s.seed_reads||s.seed_clock.Enabled())throw std::logic_error("configure seed epoch once before any frame or clock read");
    const auto text=std::to_string(epoch);s.seed_clock=pal4::ComparisonSeedClock::Parse(text.c_str(),true,true,17u);
}
std::function<std::uint32_t()> DebugFrameControl::SeedReader()const{
    if(!SeedEpochEnabled())return {};
    return [s=state_]{++s->seed_reads;return s->seed_clock.Epoch(0u,s->seed_completed,17u);};
}
void DebugFrameControl::LatchCompletedFrames(std::uint64_t completed){state_->seed_completed=completed;}
bool DebugFrameControl::SeedEpochEnabled()const{return state_->seed_clock.Enabled();}
bool DebugFrameControl::Controlled()const{return state_->controlled;}
bool DebugFrameControl::TickArmed()const{return state_->tick_armed;}
std::string DebugFrameControl::SetEffectTick(std::string_view text,std::uint64_t boundary,bool held){
    auto& s=*state_;if(!held)return Error(text,"effect tick requires a paused valid retained chapter frame with no queued steps and current context");
    std::uint64_t id{};std::string_view command;
    if(!Request(text,id,command))return Error(text,"effect tick requires a valid request ID");
    if(id==s.tick_request)return command==s.tick_command?s.tick_receipt:Error(text,"effect tick request ID reused for different command");
    if(id<s.tick_request)return Error(text,"expired effect tick request ID");
    constexpr std::string_view prefix="EFFECT_TICK ";if(!command.starts_with(prefix))return Error(text,"invalid effect tick command");
    const auto number=command.substr(prefix.size());const bool off=number=="OFF";std::uint32_t tick{};
    if(!off){
        const auto parsed=std::from_chars(number.data(),number.data()+number.size(),tick);
        if(parsed.ec!=std::errc{}||parsed.ptr!=number.data()+number.size())return Error(text,"effect tick must be a complete uint32 decimal value or OFF");
        if(s.tick_request&&s.tick_boundary==boundary)return Error(text,"effect tick already latched at this boundary");
    }
    s.controlled=!off;s.tick_armed=!off;if(!off)s.tick=tick;
    s.tick_request=id;s.tick_boundary=boundary;s.tick_command=command;
    std::ostringstream reply;reply<<"{\"ok\":true,\"controlled_input\":\"EFFECT_TICK\",\"boundary\":"<<boundary<<",\"clock\":"<<Status()<<'}';
    s.tick_receipt=DebugPlayback::CorrelateReply(text,reply.str());return s.tick_receipt;
}
bool DebugFrameControl::BeginFrame(){
    auto& s=*state_;if(s.controlled&&!s.tick_armed)return false;
    if(s.controlled)s.tick_armed=false;
    ++s.frames;return true;
}
std::string DebugFrameControl::StepIssue(std::string_view command,unsigned pending)const{
    if(state_->hold_armed&&(command.starts_with("STEP ")||command.starts_with("ADVANCE ")))
        return "wait for the rendered dialogue hold before granting step frames";
    if(SeedEpochEnabled()&&((command.starts_with("STEP_MS ")&&command!="STEP_MS 17")||
        (command.starts_with("FIXED_STEP_MS ")&&command!="FIXED_STEP_MS 17")))return "seed epoch comparison requires the configured 17ms frame step";
    if(command=="PAUSE 0"&&(Controlled()||(SeedEpochEnabled()&&state_->hold_done)))
        return "controlled comparison requires paused queued-frame stepping";
    // Seed epoch follows DebugPlayback's completed-frame count, including each
    // successfully captured frame of a bounded batch. Explicit task ticks have
    // one external latch and therefore still admit exactly one frame.
    if(!Controlled())return {};
    if(command.starts_with("ADVANCE "))return "controlled effect tick requires STEP 1";
    if(command.starts_with("STEP ")){
        if(command!="STEP 1")return "controlled effect tick requires STEP 1";
        if(pending||(Controlled()&&!TickArmed()))return "latch a new effect tick before each single frame";
    }
    return {};
}
std::string DebugFrameControl::ArmDialogueHold(std::string_view text,bool allowed){
    auto& s=*state_;std::uint64_t id{};std::string_view command;
    if(!Request(text,id,command)||command!="HOLD_DIALOG1")return Error(text,"HOLD_DIALOG1 requires a valid request ID and no arguments");
    if(id==s.hold_request)return command==s.hold_command?s.hold_receipt:Error(text,"dialogue hold request ID reused");
    if(id<s.hold_request)return Error(text,"expired dialogue hold request ID");
    if(!allowed||s.hold_armed||s.hold_capture)return Error(text,"arm dialogue hold before visible text with no paused or queued frames");
    s.hold_armed=true;s.hold_done=s.hold_valid=false;s.hold_request=id;s.hold_command=command;
    s.hold_receipt=DebugPlayback::CorrelateReply(text,"{\"ok\":true,\"hold_dialog1\":\"armed\",\"input_sent\":false}");return s.hold_receipt;
}
bool DebugFrameControl::ObserveRenderedDialogue(bool arena,bool visible){
    auto& s=*state_;if(!s.hold_armed||!arena||!visible)return false;
    s.hold_armed=false;s.hold_capture=true;return true;
}
void DebugFrameControl::CompleteDialogueCapture(bool valid,std::uint64_t boundary){
    auto& s=*state_;if(!s.hold_capture)return;s.hold_capture=false;s.hold_done=true;s.hold_valid=valid;s.hold_boundary=boundary;
}
std::string DebugFrameControl::Status()const{
    const auto& s=*state_;std::ostringstream out;out<<"{\"mode\":\""<<(s.controlled?"controlled":"platform")<<"\",\"tick_ms\":"<<s.tick
        <<",\"armed\":"<<(s.tick_armed?"true":"false")<<",\"frame_serial\":"<<s.frames<<",\"reader_calls\":"<<s.reads
        <<",\"seed_epoch\":{\"enabled\":"<<(s.seed_clock.Enabled()?"true":"false")<<",\"completed_frames\":"<<s.seed_completed
        <<",\"step_ms\":17,\"time_reads\":"<<s.seed_reads<<",\"epoch_now\":"<<s.seed_clock.Epoch(0u,s.seed_completed,17u)<<"}}";return out.str();
}
std::string DebugFrameControl::DialogueStatus()const{
    const auto& s=*state_;std::ostringstream out;out<<"{\"request_id\":"<<s.hold_request<<",\"armed\":"<<(s.hold_armed?"true":"false")
        <<",\"capture_pending\":"<<(s.hold_capture?"true":"false")<<",\"reached\":"<<(s.hold_done?"true":"false")
        <<",\"capture_valid\":"<<(s.hold_valid?"true":"false")<<",\"boundary\":"<<s.hold_boundary<<",\"input_sent\":false}";return out.str();
}
}
