#pragma once
#include <array>
#include <span>
#include <cstdint>

// Exact draw-local source for pose-dependent consumers. No stashing live
// skeletons or copying the whole hierarchy into each atomic's sparse palette.
namespace pal4::actorpose {
using Frame=std::array<float,16>;
struct Source {
    inline static thread_local const Source* current{};
    const Source* previous;
    const void* renderer;
    std::span<const Frame> frames;
    Source(const void* owner,std::span<const Frame> data) noexcept:
        previous(current),renderer(owner),frames(data){current=this;}
    ~Source(){current=previous;}
    Source(const Source&)=delete;
    Source& operator=(const Source&)=delete;
};
struct Binding {
    inline static thread_local const Binding* current{};
    const Binding* previous;
    const void* atomic;
    std::span<const Frame> frames;
    std::span<const std::uint32_t> mapping;
    Binding(const void* owner,const void* target,std::span<const std::uint32_t> mapping_) noexcept:
        previous(current),atomic(target),mapping(mapping_){
        if(Source::current && Source::current->renderer==owner)
            frames=Source::current->frames;
        current=this;
    }
    ~Binding(){current=previous;}
    Binding(const Binding&)=delete;
    Binding& operator=(const Binding&)=delete;
    static const Binding* forAtomic(const void* target) noexcept {
        return current && current->atomic==target && !current->frames.empty()?current:nullptr;
    }
    bool covers(std::size_t n)const noexcept{
        if(mapping.size()<n)return false;
        for(std::size_t i=0;i<n;++i)if(mapping[i]>=frames.size())return false;
        return true;
    }
    const Frame& at(std::size_t i)const noexcept{return frames[mapping[i]];}
};
}
