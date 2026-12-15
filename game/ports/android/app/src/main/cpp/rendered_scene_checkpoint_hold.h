#pragma once
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <string>

namespace pal4::android {
// Observations from real owners after one complete rendered frame. An active
// script wait is allowed: the original checkpoint checks the queue's lifetime,
// not whether that queue (or the script stack) is empty.
struct RenderedSceneCheckpoint {
    std::uint64_t generation{};
    bool rendered{},scene_active{},arena_ready{},control_initialized{},control_enabled{};
    bool hud_bound{},wait_owners_bound{},load_pending{},error{};
    bool Ready() const noexcept {
        return rendered && scene_active && arena_ready && control_initialized && control_enabled &&
            hud_bound && wait_owners_bound && !load_pending && !error;
    }
};

// Diagnostic latch only; no gameplay keys, timers, script PCs or RNG are written.
// The host owns pausing and its existing retained-frame capture, at this boundary.
class RenderedSceneCheckpointHold final {
public:
    void Arm(std::uint64_t generation) {
        if(!generation || armed_ || capture_pending_)throw std::logic_error("invalid scene checkpoint arm");
        generation_=generation;boundary_=0;armed_=true;capture_pending_=reached_=valid_=cancelled_=false;
    }
    bool Observe(const RenderedSceneCheckpoint& state) noexcept {
        if(!armed_)return false;
        if(state.error || state.generation!=generation_){armed_=false;cancelled_=true;return false;}
        if(!state.Ready())return false;
        armed_=false;capture_pending_=true;return true;
    }
    void CompleteCapture(bool valid,std::uint64_t boundary) noexcept {
        if(!capture_pending_)return;
        capture_pending_=false;reached_=true;valid_=valid;boundary_=boundary;
    }
    bool Armed()const noexcept{return armed_;}
    bool CapturePending()const noexcept{return capture_pending_;}
    bool CaptureFailed()const noexcept{return reached_ && !valid_;}
    bool Cancelled()const noexcept{return cancelled_;}
    void Cancel()noexcept{if(armed_ || capture_pending_){armed_=capture_pending_=false;cancelled_=true;}}
    std::string Status()const {
        std::ostringstream out;out<<"{\"armed\":"<<(armed_?"true":"false")
            <<",\"capture_pending\":"<<(capture_pending_?"true":"false")
            <<",\"reached\":"<<(reached_?"true":"false")
            <<",\"capture_valid\":"<<(valid_?"true":"false")
            <<",\"cancelled\":"<<(cancelled_?"true":"false")
            <<",\"generation\":"<<generation_<<",\"boundary\":"<<boundary_<<",\"input_sent\":false}";
        return out.str();
    }
private:
    std::uint64_t generation_{},boundary_{};
    bool armed_{},capture_pending_{},reached_{},valid_{},cancelled_{};
};
}
