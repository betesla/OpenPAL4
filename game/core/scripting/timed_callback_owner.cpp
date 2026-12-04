#include "core/scripting/timed_callback_owner.h"

#include "core/objects/object_memory.h"
#include "core/scripting/timed_callback_collection.h"

#include <bit>
#include <cmath>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>

namespace pal4::portable {
struct TimedCallbackOwner::Impl final : ITimedCallbackCollectionRuntime {
    ObjectMemory& memory;
    std::uint32_t publication_slot;
    TimedCallbackCollectionState state{};
    std::uint32_t address{};
    std::map<std::uint32_t, Callback> callbacks;
    std::map<std::uint32_t, std::uint32_t> names;
    unsigned depth{};
    bool closed{};

    Impl(ObjectMemory& m, std::uint32_t slot) : memory(m), publication_slot(slot) {
        if (memory.ReadDword(publication_slot))
            throw std::logic_error("timed callback member already bound");
        try {
            address = memory.MapBorrowedBytes(std::as_writable_bytes(std::span{&state, 1u}));
            state.timer_head = memory.Allocate(0x24u);
            state.event_head = memory.Allocate(0x24u);
            LinkHead(state.timer_head); LinkHead(state.event_head);
            memory.WriteDword(publication_slot, address);
        } catch (...) {
            if (state.event_head) (void)memory.Free(state.event_head);
            if (state.timer_head) (void)memory.Free(state.timer_head);
            if (address) memory.UnmapBorrowed(address);
            throw;
        }
    }
    void Live() const { if (closed) throw std::logic_error("Combat timed events closed"); }
    void Idle() const { Live(); if (depth) throw std::logic_error("Combat timed events update in progress"); }
    void LinkHead(std::uint32_t head) { memory.WriteDword(head, head); memory.WriteDword(head + 4u, head); }
    void Add(std::string_view name, float delay, Callback callback, bool timer) {
        Live();
        if (!std::isfinite(delay) || (timer ? delay <= 0.0f : delay < 0.0f) || !callback || name.size() > UINT32_MAX - 1u)
            throw std::invalid_argument("invalid Combat timed callback");
        std::uint32_t node{}, name_address{}, token{};
        try {
            node = memory.Allocate(timer ? 0x28u : 0x24u);
            name_address = memory.Allocate(static_cast<std::uint32_t>(name.size() + 1u));
            for (std::size_t i = 0; i < name.size(); ++i) memory.WriteByte(name_address + static_cast<std::uint32_t>(i), static_cast<std::uint8_t>(name[i]));
            token = memory.Allocate(4u);
            callbacks.emplace(token, std::move(callback));
            names.emplace(node, name_address);
            memory.WriteDword(node + 12u, name_address);
            memory.WriteDword(node + 16u, static_cast<std::uint32_t>(name.size()));
            memory.WriteDword(node + 24u, std::bit_cast<std::uint32_t>(delay));
            if (timer) memory.WriteDword(node + 28u, std::bit_cast<std::uint32_t>(delay));
            const auto slot = node + (timer ? 32u : 28u);
            memory.WriteByte(slot, 1u); memory.WriteDword(slot + 4u, token);
            const auto head = timer ? state.timer_head : state.event_head;
            const auto tail = memory.ReadDword(head + 4u);
            memory.WriteDword(node, head); memory.WriteDword(node + 4u, tail);
            memory.WriteDword(tail, node); memory.WriteDword(head + 4u, node);
            if (timer) ++state.timer_count; else ++state.event_count;
        } catch (...) {
            names.erase(node); callbacks.erase(token);
            if (token) (void)memory.Free(token);
            if (name_address) (void)memory.Free(name_address);
            if (node) (void)memory.Free(node);
            throw;
        }
    }
    std::uint32_t Cancel(std::string_view name, bool timer) {
        Live();
        if (name.size() > UINT32_MAX - 1u) throw std::length_error("Combat timer name too long");
        const auto text = memory.Allocate(static_cast<std::uint32_t>(name.size() + 1u));
        try {
            for (std::size_t i=0;i<name.size();++i) memory.WriteByte(text + static_cast<std::uint32_t>(i),static_cast<std::uint8_t>(name[i]));
            TimedCallbackCollection collection(*this);
            const TimedCallbackName n{0u, text, static_cast<std::uint32_t>(name.size())};
            const auto result = timer ? collection.ReleaseTimerByName(state,n) : collection.ReleaseEventByName(state,n);
            (void)memory.Free(text); return result;
        } catch (...) { (void)memory.Free(text); throw; }
    }
    std::uint32_t ReadWord(std::uint32_t a) override { return memory.ReadDword(a); }
    std::uint8_t ReadByte(std::uint32_t a) override { return memory.ReadByte(a); }
    void WriteWord(std::uint32_t a,std::uint32_t v) override { memory.WriteDword(a,v); }
    void WriteByte(std::uint32_t a,std::uint8_t v) override { memory.WriteByte(a,v); }
    void DeleteOwned(std::uint32_t token,std::uint32_t flags) override {
        if (flags != 1u || callbacks.erase(token) != 1u) throw std::logic_error("foreign Combat timed callback");
        (void)memory.Free(token);
    }
    void Invoke(std::uint32_t token) {
        const auto found=callbacks.find(token);
        if(found==callbacks.end()) throw std::logic_error("missing Combat timed callback");
        auto callback=found->second; callback();
    }
    void InvokeEvent(std::uint32_t token) override { Invoke(token); }
    void InvokeTimer(std::uint32_t token) override { Invoke(token); }
    void CleanupEventData(std::uint32_t payload) override { TimedCallbackCollection(*this).ReleaseEvent(payload); }
    void CleanupTimerData(std::uint32_t payload) override { TimedCallbackCollection(*this).ReleaseTimer(payload); }
    void FreeNode(std::uint32_t node) override {
        const auto i=names.find(node);
        if(i==names.end()) throw std::logic_error("foreign Combat timed node");
        (void)memory.Free(i->second); names.erase(i); (void)memory.Free(node);
    }
    int CompareBytes(std::uint32_t a,std::uint32_t b,std::uint32_t n) override {
        for(std::uint32_t i=0;i<n;++i) {const auto x=memory.ReadByte(a+i),y=memory.ReadByte(b+i); if(x!=y)return x<y?-1:1;}
        return 0;
    }
    void Close() {
        if(closed) return;
        Idle();
        if(memory.ReadDword(publication_slot)!=address) throw std::logic_error("timed callback member ownership changed");
        TimedCallbackCollection collection(*this); collection.ReleaseAll(state); collection.Update(state,1.0f);
        (void)memory.Free(state.timer_head); (void)memory.Free(state.event_head);
        memory.WriteDword(publication_slot,0u); memory.UnmapBorrowed(address);
        address=0; closed=true;
    }
};
TimedCallbackOwner::TimedCallbackOwner(ObjectMemory& memory,std::uint32_t slot):impl_(std::make_unique<Impl>(memory,slot)) {}
TimedCallbackOwner::~TimedCallbackOwner() { try { Close(); } catch (...) { std::terminate(); } }
void TimedCallbackOwner::Schedule(std::string_view n,float d,Callback c){impl_->Add(n,d,std::move(c),false);}
void TimedCallbackOwner::Repeat(std::string_view n,float d,Callback c){impl_->Add(n,d,std::move(c),true);}
std::uint32_t TimedCallbackOwner::CancelEvent(std::string_view n){return impl_->Cancel(n,false);}
std::uint32_t TimedCallbackOwner::CancelTimer(std::string_view n){return impl_->Cancel(n,true);}
void TimedCallbackOwner::Update(float elapsed){
    auto& p=*impl_; p.Idle();
    if(!std::isfinite(elapsed)||elapsed<0.0f)throw std::invalid_argument("invalid Combat timer delta");
    struct Guard {unsigned& depth; explicit Guard(unsigned& d):depth(d){++depth;} ~Guard(){--depth;}} guard(p.depth);
    TimedCallbackCollection(p).Update(p.state,elapsed);
}
void TimedCallbackOwner::ReleaseCallbacks(){auto& p=*impl_;p.Idle();TimedCallbackCollection(p).ReleaseAll(p.state);}
void TimedCallbackOwner::Close(){impl_->Close();}
std::uint32_t TimedCallbackOwner::Address()const noexcept{return impl_->address;}
std::uint32_t TimedCallbackOwner::EventCount()const noexcept{return impl_->state.event_count;}
std::uint32_t TimedCallbackOwner::TimerCount()const noexcept{return impl_->state.timer_count;}
std::size_t TimedCallbackOwner::CallbackCount()const noexcept{return impl_->callbacks.size();}
} // namespace pal4::portable
