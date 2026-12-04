#include "ui/game/native_ui_frame_document.h"
#include "core/objects/native_base_object_memory.h"
#include <array>
#include <cstdio>
#include <new>
#include <stdexcept>

namespace {
void Check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
class Storage final : public pal4::IStringBufferStorageRuntime {
public:
    pal4::NativeBaseObjectMemory memory;
    unsigned calls{},fail_at{};
    std::uint32_t Allocate(std::uint32_t n) override {
        if(++calls==fail_at)throw std::bad_alloc{};
        return memory.Allocate(n);
    }
    std::uint32_t Free(std::uint32_t p) override{return memory.Free(p);}
    std::uint32_t ReadDword(std::uint32_t p) override{return memory.ReadDword(p);}
    void WriteDword(std::uint32_t p,std::uint32_t v) override{memory.WriteDword(p,v);}
    void WriteByte(std::uint32_t p,std::uint8_t v) override{memory.WriteByte(p,v);}
};
}
int main() try {
    bool completed{};
    for(unsigned failure=1;failure<100u;++failure) {
        Storage memory;memory.fail_at=failure;
        std::array<std::uint32_t,0x224u/4u> manager{};
        manager[0x148u/4u]=0x12345678u;manager[0x188u/4u]=0x87654321u;
        bool failed{};
        try {
            const auto address=reinterpret_cast<std::uint32_t>(manager.data());
            pal4::NativeUiFrameDocument member(memory,address);
            Check(member.Address()==address+0x14cu && member.Documents().DocumentCount()==1u &&
                memory.ReadDword(member.Address()+24u)!=0u,"construct actual inline UI XML member");
            bool duplicate{};
            try{pal4::NativeUiFrameDocument other(memory,address);}
            catch(const std::invalid_argument&){duplicate=true;}
            Check(duplicate && member.Documents().DocumentCount()==1u,"duplicate owner cannot replace live UI member");
            member.Documents().WriteIntAttribute(member.Address(),"probe",17);
            Check(member.Documents().AttributeToInt(member.Documents().FindNumericAttribute(member.Address(),"probe"),0)==17,
                "UI inline XML uses existing native attribute storage");
            member.Reset();member.Reset();
            Check(!member.Address() && !member.Documents().DocumentCount(),"UI reset releases exactly its member reference");
        } catch(const std::bad_alloc&){failed=true;}
        Check(memory.memory.OutstandingAllocations()==0u && manager[(0x14cu+24u)/4u]==0u,
            "all UI construction/attribute failures release allocations without freeing borrowed manager storage");
        Check(manager[0x148u/4u]==0x12345678u && manager[0x188u/4u]==0x87654321u,
            "inline XML lifecycle preserves adjacent UI fields");
        if(!failed){completed=true;break;}
    }
    Check(completed,"bounded inline UI XML failure sweep reaches success");
    std::puts("Native UI manager inline XML lifetime and rollback PASS");return 0;
}catch(const std::exception& e){std::fprintf(stderr,"FAIL: %s\n",e.what());return 1;}
