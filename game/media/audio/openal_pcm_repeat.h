#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

namespace pal4::portable::detail {
// Accessed only by OpenAL's mixer callback after construction.
class PcmRepeat final {
public:
    PcmRepeat(std::span<const std::uint8_t> samples,std::uint32_t passes,std::size_t frame_bytes)
        :samples_(samples.begin(),samples.end()),remaining_(passes),frame_bytes_(frame_bytes){}
    std::size_t Read(void* output,std::size_t requested) noexcept {
        auto* destination=static_cast<std::uint8_t*>(output);std::size_t written=0;
        requested-=requested%frame_bytes_;
        while(written<requested && remaining_){
            const auto count=std::min(requested-written,samples_.size()-cursor_);
            std::memcpy(destination+written,samples_.data()+cursor_,count);written+=count;cursor_+=count;
            if(cursor_==samples_.size()){cursor_=0;--remaining_;}
        }
        return written;
    }
private:
    std::vector<std::uint8_t> samples_;std::uint32_t remaining_;std::size_t frame_bytes_,cursor_{};
};
}
