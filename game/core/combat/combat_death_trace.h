#pragma once
#include <cstdint>
#include <ostream>
#include <sstream>

namespace pal4::portable::death::trace {
// TestCombatInputs only. Borrow the stream for the SDL session, never a model.
struct Sink {
    std::ostream* stream;
    unsigned emitted{};
    Sink* previous;
    static inline thread_local Sink* active{};
    explicit Sink(std::ostream* out) noexcept:stream(out),previous(active) {
        active=out?this:nullptr;
    }
    Sink(const Sink&)=delete;
    ~Sink(){active=previous;}
};
// A native_death row records the end of the entire transaction. A trigger-1
// skill can legitimately arm a new marker during the final rebuild. Capture
// actual writes separately, not by subtracting counters from two end states.
struct Evidence {
    int clearEdges{}, clearRaw{-1}, afterClear{-1}, afterNotify{-1}, afterBase{-1};
    int rebuilds{}, rises{}, stage{}, writer{}, writerTrigger{}, writerMutex{}, writerLive{};
};
struct Window {
    static inline thread_local Window* current{};
    const void* domain;
    std::uint32_t actor;
    Window* previous;
    Evidence evidence;
    unsigned phase{1};
    std::uint32_t callbackRecord{};
    bool inReplay{};
    Window(const void* owner,std::uint32_t receiver) noexcept
        :domain(owner),actor(receiver),previous(current){current=this;}
    Window(const Window&)=delete;
    ~Window(){current=previous;}
    static Window* find(const void* owner,std::uint32_t receiver) noexcept {
        return current && current->domain==owner && current->actor==receiver?current:nullptr;
    }
    struct Callback {
        Window* w;
        std::uint32_t saved{};
        Callback(const void* owner,std::uint32_t record) noexcept
            :w(current && current->domain==owner?current:nullptr){
            if(w){saved=w->callbackRecord;w->callbackRecord=record;}
        }
        ~Callback(){if(w)w->callbackRecord=saved;}
    };
    struct Replay {
        Window* w;
        bool saved{};
        explicit Replay(Window* observation) noexcept:w(observation){
            if(w){saved=w->inReplay;w->inReplay=true;}
        }
        ~Replay(){if(w)w->inReplay=saved;}
    };
};
struct Row {
    Evidence evidence;
    bool accepted{},player{},notified{};
    std::int32_t hpBefore{},stateBefore{},cap{},written{},eventHp{},stateAfter{},hpAfter{};
    std::uint32_t markerAfter{};
    int ownedBefore{},ownedAfter{};
    void emit(std::uint32_t actor,std::int32_t marker,std::int32_t basis,std::int32_t skill) const noexcept {
        try {
            auto& sink=*Sink::active;
            if(sink.emitted>=4096)return;
            std::ostringstream line;
            line<<"{\"event\":\"native_death\",\"sequence\":"<<++sink.emitted
                <<",\"actor\":"<<actor<<",\"player\":"<<int(player)<<",\"accepted\":"<<int(accepted)
                <<",\"marker\":"<<marker<<",\"markerAfter\":"<<markerAfter
                <<",\"stateBefore\":"<<stateBefore<<",\"stateAfter\":"<<stateAfter
                <<",\"hpBefore\":"<<hpBefore<<",\"hpAfter\":"<<hpAfter
                <<",\"hpBasis\":"<<basis<<",\"cap\":"<<cap<<",\"written\":"<<written
                <<",\"notified\":"<<int(notified)<<",\"eventHp\":"<<eventHp
                <<",\"consumeSkill\":"<<skill<<",\"ownedBefore\":"<<ownedBefore
                <<",\"ownedAfter\":"<<ownedAfter;
            if(basis)line<<",\"clearEdges\":"<<evidence.clearEdges
                <<",\"markerCleared\":"<<evidence.clearRaw<<",\"markerPostClear\":"<<evidence.afterClear
                <<",\"markerPostNotify\":"<<evidence.afterNotify<<",\"markerBase\":"<<evidence.afterBase
                <<",\"rebuilds\":"<<evidence.rebuilds<<",\"markerRises\":"<<evidence.rises
                <<",\"markerStage\":"<<evidence.stage<<",\"markerSkill\":"<<evidence.writer
                <<",\"markerTrigger\":"<<evidence.writerTrigger<<",\"markerMutex\":"<<evidence.writerMutex
                <<",\"markerLive\":"<<evidence.writerLive;
            line<<"}\n";
            *sink.stream<<line.str()<<std::flush;
        }catch(...){}
    }
};
} // namespace pal4::portable::death::trace
