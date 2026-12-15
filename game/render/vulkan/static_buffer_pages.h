#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
#include <optional>
#include <stdexcept>
namespace pal4::vulkan {
// Fixed-capacity bitmap; Free does not allocate and may run during retirement.
class StaticPageBlocks {
public:
 explicit StaticPageBlocks(std::size_t blocks):used_((blocks+63)/64),count_(blocks){}
 std::optional<std::size_t> Allocate(std::size_t n){
    if(!n || n>count_-live_)return {};
    const auto search=[&](std::size_t begin,std::size_t end)->std::optional<std::size_t>{
        std::size_t run=0;
        for(std::size_t i=begin;i<end;++i){if(used_[i/64]&(std::uint64_t{1}<<(i%64)))run=0;else if(++run==n){
            const auto first=i+1-n;for(auto j=first;j<=i;++j)used_[j/64]|=std::uint64_t{1}<<(j%64);
            live_+=n;cursor_=i+1==count_?0:i+1;return first;}}
        return {};
    };
    if(auto first=search(cursor_,count_))return first;
    // A released span can straddle the search cursor without wrapping around
    // the actual buffer. Retry the full page to admit that contiguous span.
    return search(0,count_);
 }
 void Free(std::size_t first,std::size_t n) noexcept {
    for(std::size_t i=first;i<first+n;++i)used_[i/64]&=~(std::uint64_t{1}<<(i%64));live_-=n;cursor_=first;
 }
 bool Empty()const noexcept{return live_==0;}
private:std::vector<std::uint64_t> used_;std::size_t count_{},live_{},cursor_{};
};
}
