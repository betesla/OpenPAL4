#pragma once
#include <chrono>
#include <cstdint>
#include <cstdio>
#ifdef __ANDROID__
#include <android/log.h>
#endif

namespace pal4::actorcost {
template<class ...Args> inline void line(const char* format,Args... args) noexcept {
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO,"PAL4",format,args...);
#else
    std::fprintf(stderr,format,args...);
#endif
}

// Render-thread wall time. Includes any driver stalls at the call site.
// Never issues GPU queries, synchronizes, alters command ordering or forces a readback.
struct Window {
    using Count=unsigned long long;
    Count frame{},count{},draws{},fullPoses{},vertices{},triangles{},packed{},shaded{},submitNs{},skinNs{},poseNs{},recordNs{};
    bool enabled{};
    void begin(Count next) noexcept {
        if(next==frame)return;
        if(enabled && draws)
            line("actor-vk frame=%llu draws=%llu fullPoses=%llu vertices=%llu triangles=%llu packed=%llu shaded=%llu submitNs=%llu skinNs=%llu poseNs=%llu recordNs=%llu\n",
                 frame,draws,fullPoses,vertices,triangles,packed,shaded,submitNs,skinNs,poseNs,recordNs);
        frame=next;
        enabled=(count++%8)==0;
        draws=fullPoses=vertices=triangles=packed=shaded=submitNs=skinNs=poseNs=recordNs=0;
    }
};
inline thread_local Window sample;
inline thread_local bool active{};
class Timer {
    using Clock=std::chrono::steady_clock;
    Window::Count* dst;
    Clock::time_point start;
public:
    Timer(bool active,Window::Count& total) noexcept:
        dst(active?&total:nullptr),start(active?Clock::now():Clock::time_point{}){}
    Timer(const Timer&)=delete;
    void stop() noexcept {
        if(dst){
            *dst+=static_cast<Window::Count>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count());
            dst=nullptr;
        }
    }
    ~Timer(){stop();}
};
struct SurfaceWindow {
    using Count=Window::Count;
    Count sequence{},slotNs{},acquireNs{},submitNs{},pacingNs{},presentNs{};
    bool enabled{};
    void start() noexcept {
        enabled=active && (sequence++%8)==0;
        slotNs=acquireNs=submitNs=pacingNs=presentNs=0;
    }
    void report(Count retired,bool valid,double gpuMs) const noexcept {
        if(enabled)line("actor-surface sequence=%llu slotNs=%llu acquireNs=%llu submitNs=%llu pacingNs=%llu presentNs=%llu retired=%llu gpuMs=%.6f\n",
            sequence,slotNs,acquireNs,submitNs,pacingNs,presentNs,retired,valid?gpuMs:-1.0);
    }
};
inline thread_local SurfaceWindow present;
}
