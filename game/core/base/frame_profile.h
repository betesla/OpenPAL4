#pragma once
#include <array>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>

namespace pal4::portable::profile {
// Port-only observation. No game state or rendering decisions depend on this data.
inline double Now() { return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
struct Event { std::array<char,64> name{}; double start_ms{},duration_ms{}; unsigned depth{}; };
struct DrawCall {std::uint32_t vertices{},first{},program{},texture0{},texture1{},kind{};};
struct Frame {
    std::uint64_t id{}; double start_ms{},cpu_ms{},interval_ms{},gpu_ms{-1};
    std::uint64_t draws{},triangles{},upload_bytes{},shader_compiles{},package_bytes{};
    std::uint64_t particle_updates{},particle_tank_packs{},particle_collection_updates{};
    double particle_simulate_ms{},particle_tank_pack_ms{};
    unsigned count{},dropped{}; std::array<Event,512> events{};
    unsigned draw_count{},draw_dropped{};std::array<DrawCall,1024> draw_calls{};
    std::array<char,96> scene{};int width{},height{},samples{};
    unsigned gpu_state{}; // 0 unsupported, 1 pending, 2 valid, 3 disjoint, 4 queue full
    unsigned simulation_frames{1};float simulation_seconds{};bool debug_timing{};
};
class Recorder {
public:
    static constexpr unsigned capacity=120;
    void Publish(const Frame& frame) { std::lock_guard lock(mutex_); frames_[frame.id%capacity]=frame; latest_=frame.id; }
    void Gpu(std::uint64_t id,double ms) { std::lock_guard lock(mutex_); auto& f=frames_[id%capacity]; if(f.id==id){f.gpu_ms=ms;f.gpu_state=ms<0?3:2;} }
    std::string Request(std::string_view command);
    std::atomic<std::uint64_t> next_id{},in_progress{};
    std::atomic<const char*> in_progress_stage{nullptr};
    std::atomic<bool> enabled{true};
private:
    mutable std::mutex mutex_; std::array<Frame,capacity> frames_{}; std::uint64_t latest_{};
};
// A single inline instance is shared across linked port modules.
inline Recorder recorder;
inline thread_local Frame current;
inline thread_local bool active{};
inline thread_local unsigned depth{};

inline thread_local double previous_start{};
class FrameScope {
public:
    FrameScope(const FrameScope&)=delete;FrameScope& operator=(const FrameScope&)=delete;
    FrameScope() {
        if(active || !recorder.enabled.load(std::memory_order_relaxed))return;
        owner_=true;current={};current.id=++recorder.next_id;recorder.in_progress_stage=nullptr;recorder.in_progress=current.id;current.start_ms=Now();
        current.interval_ms=previous_start?current.start_ms-previous_start:0;previous_start=current.start_ms;active=true;depth=0;
    }
    ~FrameScope() { if(owner_){current.cpu_ms=Now()-current.start_ms;active=false;recorder.Publish(current);recorder.in_progress=0;recorder.in_progress_stage=nullptr;} }
private: bool owner_{};
};
class Scope {
public:
    Scope(const Scope&)=delete;Scope& operator=(const Scope&)=delete;
    // Labels must have static storage: the network thread may inspect this
    // pointer while the render thread is stalled, without touching live events.
    explicit Scope(const char* label) {
        if(!active)return;
        const std::string_view name(label);
        previous_stage_=recorder.in_progress_stage.exchange(label,std::memory_order_relaxed);
        entered_=true;const auto level=depth++;
        if(current.count==current.events.size()){++current.dropped;return;}
        index_=current.count++;auto& event=current.events[index_];
        const auto n=name.size()<event.name.size()-1?name.size():event.name.size()-1;
        name.copy(event.name.data(),n);event.name[n]=0;event.start_ms=Now()-current.start_ms;event.depth=level;
    }
    ~Scope(){if(entered_){recorder.in_progress_stage.store(previous_stage_,std::memory_order_relaxed);--depth;if(index_<current.events.size())current.events[index_].duration_ms=Now()-current.start_ms-current.events[index_].start_ms;}}
private: bool entered_{}; unsigned index_{512};const char* previous_stage_{};
};
inline void Context(std::string_view scene,int width,int height,int samples){
    if(!active)return;
    const auto n=std::min(scene.size(),current.scene.size()-1);
    scene.copy(current.scene.data(),n);current.scene[n]=0;
    current.width=width;current.height=height;current.samples=samples;
}
inline void Draw(std::uint32_t vertices,std::uint32_t first=0,std::uint32_t program=0,std::uint32_t texture0=0,std::uint32_t texture1=0,std::uint32_t kind=0){
    if(!active)return;
    ++current.draws;current.triangles+=vertices/3;
    if(current.draw_count<current.draw_calls.size())current.draw_calls[current.draw_count++]={vertices,first,program,texture0,texture1,kind};
    else ++current.draw_dropped;
}
inline void Upload(std::uint64_t bytes){if(active)current.upload_bytes+=bytes;}
inline void Shader(){if(active)++current.shader_compiles;}
inline void Package(std::uint64_t bytes){if(active)current.package_bytes+=bytes;}
}
