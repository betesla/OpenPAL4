#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
// Port-owned buffers addressed by 32-bit tokens, never truncated host pointers.
// Each allocation already reserves one 64 KiB token page. Index that page
// directly instead of searching a tree for every simulated scalar access.
class ParticleBufferHeap {
public:
    static constexpr std::uint32_t base=0x10000000, page_size=0x10000;
    std::uint32_t Allocate(unsigned bytes) {
        if(!bytes || bytes>page_size || bytes_+bytes>4u*1024*1024 ||
           pages_.size()>=(0xf0000000u-base)/page_size)
            throw std::logic_error("particle memory budget");
        const auto address=base+static_cast<std::uint32_t>(pages_.size())*page_size;
        pages_.emplace_back(bytes);bytes_+=bytes;return address;
    }
    void Free(std::uint32_t address) {
        if(!address)return;
        if(address<base || (address-base)%page_size!=0)
            throw std::logic_error("invalid particle buffer free");
        const auto index=(address-base)/page_size;
        if(index>=pages_.size() || pages_[index].empty())
            throw std::logic_error("invalid particle buffer free");
        bytes_-=pages_[index].size();
        std::vector<std::byte>().swap(pages_[index]);
    }
    std::span<std::byte> Allocation(std::uint32_t address) {
        if(address<base || (address-base)%page_size!=0)
            throw std::logic_error("invalid particle allocation token");
        const auto index=(address-base)/page_size;
        if(index>=pages_.size() || pages_[index].empty())
            throw std::logic_error("unknown particle allocation token");
        return pages_[index];
    }
    std::span<std::byte> Memory(std::uint32_t address,std::size_t bytes) {
        if(address<base)throw std::logic_error("unknown particle buffer");
        const auto index=(address-base)/page_size,offset=(address-base)%page_size;
        if(index>=pages_.size() || pages_[index].empty())
            throw std::logic_error("unknown particle buffer");
        auto& page=pages_[index];
        if(offset>page.size() || bytes>page.size()-offset)
            throw std::logic_error("particle buffer bounds");
        return std::span(page).subspan(offset,bytes);
    }
    std::size_t Bytes() const{return bytes_;}
private:
    // Freed token pages remain vacant: stale tokens must never alias new data.
    std::vector<std::vector<std::byte>> pages_;
    std::size_t bytes_{};
};
}
