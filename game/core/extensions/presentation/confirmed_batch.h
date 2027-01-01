#pragma once
#include <algorithm>
#include <cstdint>
namespace pal4::presentation {
// A short-lived permit to run *normal* simulation steps, never a jump into
// bytecode. The owner must re-check permission at every script boundary.
class ConfirmedBatch {
    enum class Mode {idle,prompt,running};
    Mode mode_{Mode::idle};
    const void* script_{};
    const void* level_{};
    std::uint64_t started_{};
    bool available_{};
public:
    void sync(bool enabled,const void* script,const void* level){
        available_=enabled&&script&&level;
        if(!available_||script_!=script||level_!=level)cancel();
        script_=script;level_=level;
    }
    bool available()const{return available_;}
    bool prompt()const{return mode_==Mode::prompt;}
    bool running()const{return mode_==Mode::running;}
    void request(){if(available_&&mode_==Mode::idle)mode_=Mode::prompt;}
    void accept(){if(available_&&prompt())mode_=Mode::running;}
    void cancel(){mode_=Mode::idle;}
    void schedule(unsigned& count,float& seconds,unsigned batch,std::uint64_t now){
        started_=now;
        if(prompt()){count=0;seconds=0;return;}
        if(!running()||!count)return;
        count=std::clamp(batch,2u,48u);
        seconds=1.f/30.f;
    }
    bool step(unsigned index,std::uint64_t now,bool eligible,const void* script,const void* level){
        if(!running())return false;
        sync(eligible,script,level);
        // One expensive update is allowed. Yield to the real UI and renderer
        // before another one rather than locking up on a long scripted wait.
        return running()&&(!index||now-started_<12);
    }
};
}
