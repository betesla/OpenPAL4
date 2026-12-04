#include "core/resources/native_name_tree_key.h"
#include "core/objects/native_base_object_memory.h"
#include "core/base/info_name_tree.h"

#include <cstdio>
#include <new>
#include <stdexcept>
#include <vector>

namespace {
void Check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
class Storage final : public pal4::IStringBufferStorageRuntime {
public:
    pal4::NativeBaseObjectMemory memory;
    std::vector<std::uint32_t> requests;
    unsigned fail_at{};
    std::uint32_t Allocate(std::uint32_t bytes) override {
        requests.push_back(bytes);
        if (requests.size() == fail_at) throw std::bad_alloc{};
        return memory.Allocate(bytes);
    }
    std::uint32_t Free(std::uint32_t p) override { return memory.Free(p); }
    std::uint32_t ReadDword(std::uint32_t p) override { return memory.ReadDword(p); }
    void WriteDword(std::uint32_t p, std::uint32_t v) override { memory.WriteDword(p,v); }
    void WriteByte(std::uint32_t p, std::uint8_t v) override { memory.WriteByte(p,v); }
};
class Runtime final : public pal4::NpcInfoRuntimeStub {
public:
    Storage storage;
    std::uint32_t Allocate(std::uint32_t bytes) override { return storage.Allocate(bytes); }
    void Free(std::uint32_t p) override { (void)storage.Free(p); }
    std::uint32_t ReadWord(std::uint32_t p) override { return storage.ReadDword(p); }
    void WriteWord(std::uint32_t p, std::uint32_t v) override { storage.WriteDword(p,v); }
    std::unique_ptr<pal4::IInfoNameKey> PrepareNameKey(std::string_view name) override {
        return std::make_unique<pal4::NativeNameTreeKey>(storage,name,25u);
    }
    std::string ReadNameKey(std::uint32_t p) override { return pal4::NativeNameTreeKey::Read(storage,p); }
    void CleanupNameKey(std::uint32_t p) override { pal4::NativeNameTreeKey::Cleanup(storage,p); }
    // A tree must never dispatch its keys through the raw record-string API.
    void InitializeString(std::uint32_t) override { throw std::logic_error("raw string init"); }
    void AssignString(std::uint32_t,std::string_view) override { throw std::logic_error("raw string assign"); }
    std::string ReadStringValue(std::uint32_t) override { throw std::logic_error("raw string read"); }
    void CleanupString(std::uint32_t) override { throw std::logic_error("raw string cleanup"); }
};
void TreeAndFailures() {
    for (unsigned failure=0; failure<=2u; ++failure) {
        Runtime runtime;
        auto& s=runtime.storage;
        const auto tree=s.Allocate(16u),nil=s.Allocate(36u),head=s.Allocate(36u);
        s.WriteDword(tree+4u,head);s.WriteDword(tree+8u,0u);s.WriteDword(tree+12u,0u);
        s.WriteDword(head,head);s.WriteDword(head+4u,nil);s.WriteDword(head+8u,head);
        s.WriteDword(nil+32u,1u);
        s.requests.clear();s.fail_at=failure;
        bool failed{};
        try {
            const auto result=pal4::InfoNameTree::Insert(tree,"MN001",123u,nil,runtime);
            Check(result.inserted,"publish key");
            const auto data=s.ReadDword(result.node+16u);
            Check(s.requests.size()==2u && s.requests.back()==36u && s.requests.front()!=36u,
                "one COW buffer is allocated before the map node; copies share storage");
            Check(s.ReadDword(result.node+20u)==5u && s.ReadDword(result.node+24u)==31u &&
                  s.memory.ReadByte(result.node+12u)==25u && s.ReadDword(result.node+28u)==123u &&
                  s.memory.ReadByte(data-1u)==0u && runtime.ReadNameKey(result.node+12u)=="MN001",
                "16-byte key has original capacity and sole reference after caller temporaries release");
            const auto baseline=s.memory.OutstandingAllocations();
            const auto duplicate=pal4::InfoNameTree::Insert(tree,"MN001",999u,nil,runtime);
            Check(!duplicate.inserted && duplicate.node==result.node &&
                  s.memory.OutstandingAllocations()==baseline && s.memory.ReadByte(data-1u)==0u,
                "duplicate releases temporary text without modifying retained key or payload");
            Check(pal4::InfoNameTree::Find(tree,"MN001",nil,runtime)==result.node,
                "lookup consumes the key layout");
        } catch (const std::bad_alloc&) { failed=true; }
        Check(failed==(failure!=0u),"both allocation failures are reached");
        if (failed) Check(s.ReadDword(head+4u)==nil && s.ReadDword(tree+12u)==0u,
            "key or node allocation failure leaves an empty unpublished tree");
        s.fail_at=0u;
        pal4::InfoNameTree::ClearNodes(tree,nil,runtime);
        (void)s.Free(head);(void)s.Free(nil);(void)s.Free(tree);
        Check(s.memory.OutstandingAllocations()==0u,"keys and temporaries release on every path");
    }
}
void Boundaries() {
    for (const std::string name : {std::string{},std::string(31u,'a'),std::string(32u,'b'),std::string(90u,'c')}) {
        Storage storage;
        const auto slot=storage.Allocate(20u);
        storage.WriteDword(slot+16u,0xabcdu);
        std::uint32_t data{};
        {
            pal4::NativeNameTreeKey key(storage,name);
            key.CopyTo(slot);
            data=storage.ReadDword(slot+4u);
            Check(pal4::NativeNameTreeKey::Read(storage,slot)==name &&
                  storage.ReadDword(slot+16u)==0xabcdu,"empty and growth boundaries preserve adjacent payload");
            if(data) Check(storage.memory.ReadByte(data-1u)==2u,"name, pair and node share one buffer");
        }
        if(data) Check(storage.memory.ReadByte(data-1u)==0u,"temporary references unwind in reverse order");
        pal4::NativeNameTreeKey::Cleanup(storage,slot);
        (void)storage.Free(slot);
        Check(storage.memory.OutstandingAllocations()==0u,"empty and large key storage releases");
    }
}
void LookupScope() {
    for (unsigned failure=0u; failure<=1u; ++failure) {
        Storage storage;
        storage.fail_at=failure;
        bool failed{};
        try {
            pal4::NativeNameTreeKey lookup(storage,"m15-05-04",0u,
                pal4::NativeNameTreeKey::Purpose::Lookup);
            Check(lookup.Value()=="m15-05-04" && storage.requests.size()==1u &&
                  storage.memory.OutstandingAllocations()==1u,
                "lookup consumes one owned temporary without a pair or node");
        } catch(const std::bad_alloc&) {failed=true;}
        Check(failed==(failure!=0u) && storage.memory.OutstandingAllocations()==0u,
            "lookup temporary releases after use or failed preparation");
    }
}
}
int main() try {
    TreeAndFailures();Boundaries();LookupScope();
    std::puts("Native info map key layout, COW lifetime, ordering, duplicate and fault cleanup PASS");
    return 0;
} catch (const std::exception& e) { std::fprintf(stderr,"FAIL: %s\n",e.what());return 1; }
