#pragma once
#include "core/characters/actor.h"
#include <utility>

namespace pal4::portable {
// A hierarchy replaces the same subset of a DFF's bind pose on every
// update. Restore the complement even when the spare came from another
// consumer (e.g. graphics restoration), not just on the first frame.
class ActorPoseFill {
    std::vector<std::size_t> unmapped_;
    std::size_t count_{};
public:
    ActorPoseFill()=default;
    ActorPoseFill(std::size_t count,std::span<const std::uint32_t> hierarchy):count_(count){
        std::vector<bool> mapped(count);
        for(auto frame:hierarchy)mapped.at(frame)=true;
        for(std::size_t i=0;i<count;++i)if(!mapped[i])unmapped_.push_back(i);
    }
    // A repeated frame is last-writer-wins. Only a one-to-one mapping
    // permits projecting a render palette before all writes have finished.
    bool UniqueMapping(std::size_t nodes)const{return nodes==count_-unmapped_.size();}
    std::vector<Matrix> Prepare(const std::vector<Matrix>& bind,std::vector<Matrix>* spare)const{
        if(!spare || spare->size()!=count_ || bind.size()!=count_)return bind;
        for(auto i:unmapped_)(*spare)[i]=bind[i];
        return std::move(*spare);
    }
};
}
