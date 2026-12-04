#pragma once
#include <array>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace pal4::graphics {
// Backend-private query ownership. A full ring skips instrumentation rather
// than waiting or reusing an outstanding query. No graphics types escape.
template<class Api> class AsyncGpuTimer {
    struct Slot {std::uint32_t query{};std::uint64_t order{};bool pending{};};
    static constexpr unsigned capacity=8;
    std::array<Slot,capacity> slots_{};
    Api api_;
    unsigned active_=capacity,next_{};
    std::uint64_t order_{};
public:
    explicit AsyncGpuTimer(Api api={}):api_(api){}
    bool Initialize(){
        for(auto& slot:slots_)slot.query=api_.Create();
        for(const auto& slot:slots_)if(!slot.query){Reset();return false;}
        return true;
    }
    void Reset(bool context_lost=false){
        if(!context_lost){End();for(const auto& slot:slots_)if(slot.query)api_.Delete(slot.query);}
        slots_={};active_=capacity;next_=0;order_=0;
    }
    bool Begin(){
        if(active_!=capacity)throw std::logic_error("GPU timing query already active");
        for(unsigned n=0;n<capacity;++n){const auto i=(next_+n)%capacity;auto& slot=slots_[i];
            if(slot.query&&!slot.pending){api_.Begin(slot.query);slot.order=++order_;active_=i;next_=(i+1)%capacity;return true;}}
        return false;
    }
    void End(){if(active_!=capacity){api_.End();slots_[active_].pending=true;active_=capacity;}}
    template<class Consumer>void Poll(Consumer consume){
        for(unsigned n=0;n<capacity;++n){
            unsigned oldest=capacity;auto order=std::numeric_limits<std::uint64_t>::max();
            for(unsigned i=0;i<capacity;++i)if(slots_[i].pending&&slots_[i].order<order){oldest=i;order=slots_[i].order;}
            if(oldest==capacity||!api_.Available(slots_[oldest].query))return;
            const auto value=api_.Result(slots_[oldest].query);slots_[oldest].pending=false;consume(value);
        }
    }
};
}
