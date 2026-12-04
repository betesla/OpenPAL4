#pragma once
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <deque>
#include <sstream>
#include <string>
#include <string_view>

namespace pal4::portable {
// Main-thread-only development controls. No game globals or script PCs are
// written here: input reaches the usual handlers; time advances complete frames.
class DebugPlayback {
public:
    static constexpr std::uint64_t button_x=1u<<2;
    struct Input {std::uint64_t held{},down{};bool stick{},look{};float x{},y{},rx{},ry{};};
    struct Plan {unsigned frames{};float step{};bool queued{};float Elapsed()const{return frames*step;}};
    Input TakeInput(){
        const auto combined=held_|pulse_;Input input{combined,(combined & ~previous_)|pulse_,stick_,look_,x_,y_,rx_,ry_};
        previous_=combined;pulse_=0;return input;
    }
    Plan Next(float elapsed,bool x_held,bool movie){
        if(!std::isfinite(elapsed) || elapsed<0 || elapsed>.05f)return {};
        if(pending_){effective_=0;const auto n=std::min(pending_,8u);
            const auto step=step_ms_?MillisecondsToSeconds(step_ms_):1.f/60;
            return {n,step,true};}
        if(paused_){effective_=0;return {};}
        effective_=movie?1u:(x_held?rate_:1u);
        return {effective_,FrameStep({},elapsed)};
    }
    float FrameStep(const Plan& plan,float real_elapsed)const{
        return plan.queued?plan.step:(fixed_step_ms_?MillisecondsToSeconds(fixed_step_ms_):real_elapsed);
    }
    unsigned Rate()const{return rate_;}
    unsigned EffectiveRate()const{return effective_;}
    std::uint64_t Target()const{return target_;}
    bool StopAtDialog(bool visible,std::uint64_t id,unsigned shown,unsigned characters){
        if(target_ && visible && id>=target_ && shown==characters){
            reached_=id;target_=0;held_&=~button_x;pulse_&=~button_x;effective_=1;return true;
        }
        return false;
    }
    unsigned TakeSignals(){const auto value=signals_;signals_=0;return value;}
    void CompleteFrame(bool queued){if(queued && pending_){--pending_;++completed_;}}
    bool Paused()const{return paused_;}
    unsigned PendingFrames()const noexcept{return pending_;}
    std::uint64_t CompletedFrames()const noexcept{return completed_;}
    std::string Status()const{
        std::ostringstream out;out<<"{\"ok\":true,\"rate\":"<<effective_<<",\"fast_rate\":"<<rate_<<",\"paused\":"<<(paused_?"true":"false")
            <<",\"pending_frames\":"<<pending_<<",\"completed_frames\":"<<completed_<<",\"held\":"<<held_<<",\"step_ms\":"<<step_ms_
            <<",\"fixed_step_ms\":"<<fixed_step_ms_
            <<",\"target_dialog\":"<<target_<<",\"reached_dialog\":"<<reached_<<'}';return out.str();
    }
    // Transport preflight failures use the same correlation as executed commands.
    static std::string CorrelateReply(std::string_view text,std::string reply){
        if(!text.starts_with('@'))return reply;
        const auto split=text.find(' ');
        if(split==text.npos || split<=1 || text.substr(1,split-1).find_first_not_of("0123456789")!=text.npos)return reply;
        std::istringstream number(std::string(text.substr(1,split-1)));std::uint64_t id{};char extra{};
        if(!(number>>id) || number>>extra || !id)return reply;
        reply.insert(1,"\"request_id\":"+std::to_string(id)+",");return reply;
    }
    std::string Request(std::string_view text){return CorrelateReply(text,RequestUncorrelated(text));}
private:
    std::string RequestUncorrelated(std::string_view text){
        // Optional @request-id makes retries idempotent. Reusing an ID for a
        // different command is rejected; keep a bounded receipt history.
        std::uint64_t id{};bool identified=false;std::string command(text);
        if(text.starts_with('@')){
            const auto split=text.find(' ');if(split==text.npos)return Error("missing command");
            if(split<=1 || text.substr(1,split-1).find_first_not_of("0123456789")!=text.npos)return Error("invalid request ID");
            std::istringstream number(std::string(text.substr(1,split-1)));char extra{};
            if(!(number>>id) || number>>extra || !id)return Error("invalid request ID");
            identified=true;command=text.substr(split+1);
            for(const auto& receipt:receipts_)if(receipt.id==id)return receipt.command==command?receipt.reply:Error("request ID reused with different command");
            if(id<=last_id_)return Error("expired request ID");
        }
        auto reply=Execute(command);
        if(identified){last_id_=id;receipts_.push_back({id,command,reply});if(receipts_.size()>64)receipts_.pop_front();}
        return reply;
    }
private:
    struct Receipt{std::uint64_t id;std::string command,reply;};
    std::deque<Receipt> receipts_;unsigned rate_{8},effective_{1},pending_{},signals_{},step_ms_{},fixed_step_ms_{};std::uint64_t completed_{},last_id_{},target_{},reached_{};
    bool paused_{},stick_{},look_{};std::uint64_t held_{},pulse_{},previous_{};float x_{},y_{},rx_{},ry_{};
    static std::string Error(const char* text){return std::string("{\"ok\":false,\"error\":\"")+text+"\"}";}
    static float MillisecondsToSeconds(unsigned milliseconds){
        return static_cast<float>(static_cast<double>(milliseconds)*
            static_cast<double>(std::bit_cast<float>(0x3a83126fu)));
    }
    static std::uint64_t Button(const std::string& name){
        constexpr const char* names[]={"A","B","X","Y","LSTICK","RSTICK","L","R","ZL","ZR","PLUS","MINUS","LEFT","UP","RIGHT","DOWN"};
        for(unsigned i=0;i<16;++i){if(name==names[i])return std::uint64_t{1}<<i;}
        return 0;
    }
    std::string Execute(const std::string& command){
        std::istringstream in(command);std::string verb,a,b,trailing;in>>verb;
        if(verb=="DEBUG_STATUS")return Status();
        if(verb=="CANCEL_STEP"){pending_=0;return Status();}
        if(verb=="FIXED_STEP_MS"){
            int value{};
            if(!(in>>value) || in>>trailing || (value!=0 && (value<17 || value>50)))
                return Error("fixed step milliseconds must be 0 or 17..50");
            fixed_step_ms_=static_cast<unsigned>(value);return Status();
        }
        if(verb=="CAPTURE" || verb=="SKIP_MOVIE" || verb=="NEW_GAME" || verb=="CONFIRM" || verb=="REPORT_FULL"){
            if(in>>trailing)return Error("trailing arguments");
            signals_|=verb=="CAPTURE"?1u:verb=="SKIP_MOVIE"?2u:verb=="NEW_GAME"?4u:verb=="CONFIRM"?8u:16u;return Status();
        }
        if(verb=="RELEASE_ALL"){held_=pulse_=0;target_=0;stick_=look_=false;return Status();}
        if(verb=="KEY"){
            if(!(in>>a>>b) || in>>trailing)return Error("expected KEY button DOWN|UP|TAP");
            const auto key=Button(a);if(!key)return Error("unknown button");
            if(b=="DOWN")held_|=key;else if(b=="UP"){held_&=~key;if(key==button_x)target_=0;}else if(b=="TAP")pulse_|=key;else return Error("invalid key action");
        }else if(verb=="RATE" || verb=="PAUSE" || verb=="STEP" || verb=="STEP_MS" || verb=="ADVANCE" || verb=="FAST_FORWARD"){
            int value{};if(!(in>>value) || in>>trailing)return Error("expected integer argument");
            if(verb=="FAST_FORWARD"){if(value<1 || value>100000)return Error("invalid target dialogue");target_=static_cast<unsigned>(value);reached_=0;held_|=button_x;paused_=false;}
            else if(verb=="STEP_MS"){if((value!=0 && (value<17 || value>50)) || pending_)return Error("step milliseconds must be 0 or 17..50 with no pending frames");step_ms_=static_cast<unsigned>(value);}
            else if(verb=="RATE"){if(value<1 || value>16)return Error("rate must be 1..16");rate_=static_cast<unsigned>(value);}
            else if(verb=="PAUSE"){if(value<0 || value>1)return Error("pause must be 0 or 1");paused_=value!=0;}
            else{
                if(value<1 || value>(verb=="STEP"?3600:60000))return Error("time advance outside bounded range");
                const auto count=verb=="STEP"?static_cast<unsigned>(value):step_ms_?static_cast<unsigned>((value+step_ms_-1)/step_ms_):static_cast<unsigned>((value*60+999)/1000);
                if(pending_+count>3600)return Error("too many pending frames");
                pending_+=count;paused_=true;
            }
        }else if(verb=="STICK" || verb=="LOOK"){
            if(!(in>>a))return Error("missing stick coordinates");
            if(a=="OFF"){if(in>>trailing)return Error("trailing arguments");if(verb=="STICK")stick_=false;else look_=false;return Status();}
            float x{},y{};std::istringstream first(a);
            if(!(first>>x) || first>>trailing || !(in>>y) || in>>trailing || !std::isfinite(x) || !std::isfinite(y) || std::abs(x)>1 || std::abs(y)>1)return Error("stick range is -1..1");
            if(verb=="STICK"){stick_=true;x_=x;y_=y;}else{look_=true;rx_=x;ry_=y;}
        }else return Error("unknown debug playback command");
        return Status();
    }
};
}
