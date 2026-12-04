#include "core/session/pal_object_owner.h"

#include "core/events/callback_state_initializer.h"
#include "core/objects/pal_object_manager.h"
#include "core/objects/pal_object_manager_traversal.h"
#include "core/objects/object_memory.h"

#include <bit>
#include <cctype>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>

namespace pal4::portable {
namespace {
struct Compare {
    bool operator()(const std::string& a, const std::string& b) const {
        auto x=a.begin(), y=b.begin();
        while (x!=a.end() && y!=b.end()) {
            const auto left=std::tolower(static_cast<unsigned char>(*x++));
            const auto right=std::tolower(static_cast<unsigned char>(*y++));
            if (left!=right) return left<right;
        }
        return x==a.end() && y!=b.end();
    }
};
struct Guard {
    bool& busy;
    explicit Guard(bool& value):busy(value) { if(busy) throw std::logic_error("PalObject owner reentered"); busy=true; }
    ~Guard() { busy=false; }
};
}
struct ChapterPalObjectOwner::Impl final : IPalObjectManagerRuntime {
    struct Entry { std::uint32_t token{}; std::unique_ptr<IChapterPalObject> object; };
    ObjectMemory memory;
    std::uint32_t image{}, name{};
    std::map<std::string,Entry,Compare> entries;
    mutable std::recursive_mutex mutex;
    bool busy{};
    Impl() { image=PalObjectManager::Create(*this); if(!image) throw std::bad_alloc(); }
    ~Impl() override { if(image) { try { Close(); } catch (...) { std::terminate(); } } }
    void Live() const { if(!image) throw std::logic_error("PalObject owner is retired"); }
    void Idle() const { if(busy) throw std::logic_error("PalObject owner is dispatching"); }
    void Match(std::uint32_t id) const { if(!image || image!=id) throw std::invalid_argument("foreign PalObject manager"); }
    void Sync() {
        memory.WriteDword(image+16,entries.empty()?0:image);
        memory.WriteDword(image+20,static_cast<std::uint32_t>(entries.size()));
    }
    std::uint32_t GetSingletonManager() override { throw std::logic_error("singleton registration belongs to application"); }
    std::uint32_t Register(std::uint32_t,const char*,std::uint32_t,std::uint32_t,std::uint32_t) override { throw std::logic_error("singleton registration belongs to application"); }
    std::uint32_t Allocate(std::uint32_t size) override { if(image || size!=PalObjectManager::kSize) throw std::invalid_argument("PalObject allocation"); image=memory.Allocate(size); return image; }
    std::uint32_t Free(std::uint32_t id) override { Match(id); return memory.Free(id); }
    void InitializeBase(std::uint32_t id) override {
        Match(id); const auto state=CallbackState::Initialize();
        for(std::size_t i=0;i<state.size();++i) memory.WriteByte(id+static_cast<std::uint32_t>(i),std::to_integer<std::uint8_t>(state[i]));
    }
    void ConstructLock(std::uint32_t id) override {
        if(id!=image+32) throw std::invalid_argument("foreign PalObject lock");
        memory.WriteDword(id,id);
    }
    void SetReleaseCallback(std::uint32_t id,std::uint32_t value) override { Match(id); if(value!=PalObjectManager::kReleaseCallback) throw std::invalid_argument("PalObject release"); memory.WriteDword(id+4,value); }
    void SetCompareCallback(std::uint32_t id,std::uint32_t value) override { Match(id); if(value!=PalObjectManager::kCompareCallback) throw std::invalid_argument("PalObject compare"); memory.WriteDword(id,value); }
    void SetCopyCallback(std::uint32_t id,std::uint32_t value) override { Match(id); if(value!=PalObjectManager::kCopyCallback) throw std::invalid_argument("PalObject copy"); memory.WriteDword(id+8,value); }
    void SetFreeCallback(std::uint32_t id,std::uint32_t value) override { Match(id); if(value!=PalObjectManager::kFreeCallback) throw std::invalid_argument("PalObject free"); memory.WriteDword(id+12,value); }
    void SetName(std::uint32_t id,const char* value) override {
        Match(id); const std::string_view text(value);
        if(text!="object-manager-binPtrTree") throw std::invalid_argument("PalObject name");
        name=memory.Allocate(static_cast<std::uint32_t>(text.size()+1));
        for(std::size_t i=0;i<text.size();++i) memory.WriteByte(name+static_cast<std::uint32_t>(i),static_cast<std::uint8_t>(text[i]));
        memory.WriteByte(name+static_cast<std::uint32_t>(text.size()),0); memory.WriteDword(id+28,name);
    }
    void DestructorThunk(std::uint32_t id) override {
        Match(id); Idle(); Guard guard(busy);
        for(auto& [key,entry]:entries) { (void)key; (void)memory.Free(entry.token); }
        entries.clear(); Sync(); if(name) { (void)memory.Free(name); name=0; }
    }
    void Close() { std::lock_guard lock(mutex); Idle(); if(image) { (void)PalObjectManager::Destroy(image,*this); image=0; } }
    void Traverse(std::uint32_t argument,bool update) {
        std::lock_guard lock(mutex); Live(); Idle();
        if(!update && !argument) throw std::invalid_argument("PalObject frame requires camera");
        Guard guard(busy);
        struct Traversal final : IPalObjectManagerTraversalRuntime {
            Impl& owner; decltype(entries)::iterator cursor;
            explicit Traversal(Impl& value):owner(value),cursor(value.entries.end()) {}
            void Check(const PalObjectManagerIterator& it) const {
                const auto token=cursor==owner.entries.end()?0:cursor->second.token;
                if(it.first!=owner.image || it.second!=token) throw std::invalid_argument("foreign PalObject iterator");
            }
            std::uint32_t ReadWord(std::uint32_t address) override {
                if(address==owner.image+16) return owner.memory.ReadDword(address);
                if(cursor!=owner.entries.end() && address==cursor->second.token+16) return cursor->second.object->Identity();
                throw std::out_of_range("foreign PalObject traversal address");
            }
            std::uint32_t IsPropertyEmpty(std::uint32_t id) override { owner.Match(id); return owner.entries.empty(); }
            void InitializeIterator(PalObjectManagerIterator& it,std::uint32_t collection) override {
                if(collection!=(owner.entries.empty()?0:owner.image)) throw std::invalid_argument("foreign PalObject collection");
                cursor=owner.entries.begin();it={owner.image,cursor==owner.entries.end()?0:cursor->second.token};
            }
            void WrapIterator(PalObjectManagerIterator& dest,PalObjectManagerIterator& source) override { Check(source);dest=source; }
            std::uint32_t IsEnd(PalObjectManagerIterator& it) override { Check(it);return cursor==owner.entries.end(); }
            std::uint32_t GetInstance(PalObjectManagerIterator& it) override { Check(it);if(cursor==owner.entries.end())throw std::logic_error("PalObject iterator ended");return cursor->second.token; }
            void Invoke(std::uint32_t target,std::uint32_t slot,std::uint32_t value) override {
                if(cursor==owner.entries.end() || !target || target!=cursor->second.object->Identity()) throw std::logic_error("PalObject identity changed");
                if(slot==8) cursor->second.object->Render(value);
                else if(slot==12) cursor->second.object->Update(std::bit_cast<float>(value));
                else throw std::invalid_argument("PalObject virtual slot");
            }
            void Remove(PalObjectManagerIterator& it,std::uint32_t flag) override {
                Check(it);if(flag || cursor==owner.entries.end())throw std::invalid_argument("PalObject iterator advance");
                ++cursor;it.second=cursor==owner.entries.end()?0:cursor->second.token;
            }
        } traversal(*this);
        if(update) (void)PalObjectManagerTraversal::ProcessWhenPresent(image,argument,0,traversal);
        else (void)PalObjectManagerTraversal::Process(image,argument,traversal);
    }
};
ChapterPalObjectOwner::ChapterPalObjectOwner():impl_(std::make_unique<Impl>()) {}
ChapterPalObjectOwner::~ChapterPalObjectOwner()=default;
bool ChapterPalObjectOwner::Register(std::string_view name,std::unique_ptr<IChapterPalObject> object) {
    auto& p=*impl_;std::lock_guard lock(p.mutex);p.Live();p.Idle();
    if(name.empty() || name.find('\0')!=name.npos || !object || !object->Identity()) throw std::invalid_argument("invalid PalObject registration");
    if(p.entries.contains(std::string(name))) return false;
    for(const auto& [key,entry]:p.entries) { (void)key; if(entry.object->Identity()==object->Identity()) throw std::invalid_argument("duplicate PalObject identity"); }
    const auto token=p.memory.Allocate(20);
    try { p.entries.emplace(std::string(name),Impl::Entry{token,std::move(object)}); }
    catch(...) { (void)p.memory.Free(token); throw; }
    p.Sync();return true;
}
bool ChapterPalObjectOwner::Remove(std::string_view name) {
    auto& p=*impl_;std::lock_guard lock(p.mutex);p.Live();p.Idle();Guard guard(p.busy);
    const auto it=p.entries.find(std::string(name));if(it==p.entries.end())return false;
    (void)p.memory.Free(it->second.token);p.entries.erase(it);p.Sync();return true;
}
std::uint32_t ChapterPalObjectOwner::Find(std::string_view name) const { auto& p=*impl_;std::lock_guard lock(p.mutex);p.Live();const auto it=p.entries.find(std::string(name));return it==p.entries.end()?0:it->second.object->Identity(); }
std::size_t ChapterPalObjectOwner::Size() const { auto& p=*impl_;std::lock_guard lock(p.mutex);p.Live();return p.entries.size(); }
std::uint32_t ChapterPalObjectOwner::Identity() const { auto& p=*impl_;std::lock_guard lock(p.mutex);p.Live();return p.image; }
void ChapterPalObjectOwner::Render(std::uint32_t camera) { impl_->Traverse(camera,false); }
void ChapterPalObjectOwner::Update(float elapsed) { impl_->Traverse(std::bit_cast<std::uint32_t>(elapsed),true); }
void ChapterPalObjectOwner::Close() { impl_->Close(); }
} // namespace pal4::portable
