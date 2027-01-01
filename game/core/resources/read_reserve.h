#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
#include <new>
#include <utility>
#include <vector>

namespace pal4::portable::reserve {
using Bytes=std::vector<std::uint8_t>;
enum Lane : unsigned { packed,decoded,whole };
struct Limits { std::array<std::size_t,3> bytes{}; };
// The normal allocator always wins. A returned vector transfers its backing
// memory to the caller (never a pointer into a mutable pool). Only a failed
// allocation on this thread can consume the standby area.
struct Bank {
    static inline thread_local Bank* current{};
    std::array<Bytes,3> spare;
    std::array<std::size_t,3> capacities{};
    std::uint64_t borrowed{},restored{},missed{},donated{};
    Bank()=default;
    Bank(const Bank&)=delete;
    Bank& operator=(const Bank&)=delete;
    ~Bank(){clear();}
    void clear()noexcept{
        if(current==this)current=nullptr;
        for(auto& v:spare)Bytes{}.swap(v);
    }
    void enable(const Limits& limits){
        clear();
        std::array<Bytes,3> candidate;
        for(unsigned i=0;i<3;++i)candidate[i].reserve(limits.bytes[i]);
        spare.swap(candidate);current=this;
        for(unsigned i=0;i<3;++i)capacities[i]=spare[i].capacity();
    }
    void recycle(Bytes& retired) noexcept {
        // Never take a vector that is still owned by a decoder. This method
        // is called only by retiring owners after all readers were closed.
        if(current!=this || !retired.capacity())return;
        for(auto lane:{whole,decoded})if(!spare[lane].capacity() && retired.capacity()==capacities[lane]){
            retired.clear();spare[lane].swap(retired);++restored;return;
        }
    }
};
struct Buffer {
    Bytes bytes;
    Bank* bank{};
    Lane lane;
    Buffer(const Buffer&)=delete;
    Buffer& operator=(const Buffer&)=delete;
    template<class Allocate>
    Buffer(Lane use,std::size_t size,Allocate allocate):lane(use){
        try{allocate(bytes,size);}
        catch(const std::bad_alloc&){
            bank=Bank::current;
            if(!bank)throw;
            auto& spare=bank->spare[use];
            if(!size || size>spare.capacity()){++bank->missed;throw;}
            bytes.swap(spare);
            bytes.resize(size);
            ++bank->borrowed;
        }
    }
    Buffer(Lane use,std::size_t size):Buffer(use,size,[](Bytes& b,std::size_t n){b.resize(n);}){}
    ~Buffer(){
        if(bank && Bank::current==bank && bytes.capacity()){
            bytes.clear();bytes.swap(bank->spare[lane]);++bank->restored;
        }
    }
    Bytes take(){
        if(bank){++bank->donated;bank=nullptr;}
        return std::move(bytes);
    }
};
}
