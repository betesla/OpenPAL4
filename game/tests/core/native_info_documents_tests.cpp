#include "ui/game/native_info_documents.h"
#include "core/objects/native_base_object_memory.h"
#include <bit>
#include <cstdio>
#include <new>
#include <stdexcept>

namespace {
void Check(bool ok,const char* message) { if(!ok) throw std::runtime_error(message); }
class Storage final : public pal4::IStringBufferStorageRuntime {
public:
    pal4::NativeBaseObjectMemory memory;
    unsigned calls{},fail_at{};
    std::uint32_t Allocate(std::uint32_t bytes) override {
        if(++calls==fail_at) throw std::bad_alloc{};
        return memory.Allocate(bytes);
    }
    std::uint32_t Free(std::uint32_t p) override {return memory.Free(p);}
    std::uint32_t ReadDword(std::uint32_t p) override {return memory.ReadDword(p);}
    void WriteDword(std::uint32_t p,std::uint32_t v) override {memory.WriteDword(p,v);}
    void WriteByte(std::uint32_t p,std::uint8_t v) override {memory.WriteByte(p,v);}
};
}
int main() try {
    const pal4::BinaryXmlNode node{"MSTINFO_Behavior",{
        {"char",0u,std::int8_t{-4}}, {"float",2u,std::bit_cast<float>(0x80000000u)},
        {"int",1u,std::int32_t{-19}}, {"raw",4u,std::vector<std::uint8_t>{0,255,7}},
        {"text",3u,std::string("name")}}, {{"group",{{"value",1u,std::int32_t{3}}},{}}}};
    const auto encoded=pal4::BinaryXmlConfig::Serialize(node);
    pal4::BinaryXmlConfig source;
    Check(encoded && source.Parse(*encoded),"encode source info document");
    bool completed{};
    for(unsigned failure=1;failure<200u;++failure) {
        Storage storage;
        const auto root=storage.Allocate(60u);
        storage.calls=0u;storage.fail_at=failure;
        pal4::NativeInfoDocuments info(storage);
        bool initialized{},failed{};
        try {
            (void)info.Initialize(root,2u);initialized=true;
            info.Load(root,source);
            const auto* snapshot=info.Snapshot(root);
            Check(snapshot && snapshot->Serialize()==encoded,
                "native info snapshot preserves all attribute types and ordered children");
            pal4::NativeEventDocumentRuntime writer(storage);
            const auto group=writer.ChildAt(root,0u);
            writer.WriteIntAttribute(group,"value",17);
            Check(info.Snapshot(root)->Root().children[0].FindAttribute("value")->ToInt(0)==17u &&
                source.Root().children[0].FindAttribute("value")->ToInt(0)==3u,
                "consumers observe native XML mutation independently of catalog source");
        } catch(const std::bad_alloc&) {failed=true;}
        storage.fail_at=0u;
        if(initialized) info.Destroy(root);
        (void)storage.Free(root);
        Check(storage.memory.OutstandingAllocations()==0u,"all native info XML failures release owned storage");
        Check(info.Snapshot(root)==nullptr,"retired info XML cannot produce a stale snapshot");
        if(!failed) {completed=true;break;}
    }
    Check(completed,"bounded info XML allocation fault sweep reaches success");
    std::puts("Native info XML ownership, typed capture, mutation and fault cleanup PASS");
    return 0;
} catch(const std::exception& e) {std::fprintf(stderr,"FAIL: %s\n",e.what());return 1;}
