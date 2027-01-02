#pragma once
#include "settings.h"
#include "../../../game/core/session/party_debug_actions.h"
#include <array>
#include <cstdint>

namespace pal4::switch_game {
class FrameRateHistory {
    std::uint32_t previous{};
    std::uint64_t time{};
    bool started{};
public:
    std::array<float,60> samples{};
    unsigned size{};
    void Reset() { started=false; size=0; }
    bool Sample(std::uint32_t count,std::uint64_t now) {
        if (!started || now<time) {
            previous=count;
            time=now;
            started=true;
            return false;
        }
        if (now-time<500) return false;
        const float fps=float(count-previous)*1000.f/float(now-time);
        if (size==samples.size()) {
            std::move(samples.begin()+1,samples.end(),samples.begin());
            --size;
        }
        samples[size++]=fps;
        time=now;
        previous=count;
        return true;
    }
};

enum class DebugItem { Health, Rage, Mana, Money, Lock, Chase, Lethal, Close, Count };
struct DebugMenu {
    portable::PartyDebugQueue actions;
    bool open{},lock{},chase{},lethal{};
    int cursor{};
    static constexpr int count=static_cast<int>(DebugItem::Count);
    void Move(int dx,int dy) {
        if (dy) cursor=(cursor+2*dy+count)%count;
        else if (dx) cursor^=1;
    }
    void Activate() {
        if (!open) return;
        switch (static_cast<DebugItem>(cursor)) {
        case DebugItem::Health: actions.Submit(1); break;
        case DebugItem::Rage: actions.Submit(2); break;
        case DebugItem::Mana: actions.Submit(3); break;
        case DebugItem::Money: actions.Submit(7); break;
        case DebugItem::Lock: lock=!lock; actions.Submit(lock?4:5); break;
        case DebugItem::Chase: chase=!chase; actions.Submit(chase?8:9); break;
        case DebugItem::Lethal: lethal=!lethal; actions.Submit(lethal?10:11); break;
        case DebugItem::Close: open=false; break;
        case DebugItem::Count: break;
        }
    }
    void Reset() {
        actions.Reset();
        open=lock=chase=lethal=false;
        cursor=0;
    }
};
}
