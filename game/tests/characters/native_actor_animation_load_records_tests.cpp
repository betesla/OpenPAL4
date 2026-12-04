#include "core/characters/native_actor_animation_load_records.h"
#include "core/objects/native_game_object_animation_lifecycle.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <new>
#include <stdexcept>

namespace {
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
class Storage final : public pal4::IStringBufferStorageRuntime {
public:
    pal4::NativeBaseObjectMemory memory;
    unsigned calls{},fail_at{};
    std::uint32_t Allocate(std::uint32_t n)override{if(++calls==fail_at)throw std::bad_alloc{};return memory.Allocate(n);}
    std::uint32_t Free(std::uint32_t p)override{return memory.Free(p);}
    std::uint32_t ReadDword(std::uint32_t p)override{return memory.ReadDword(p);}
    void WriteDword(std::uint32_t p,std::uint32_t v)override{memory.WriteDword(p,v);}
    void WriteByte(std::uint32_t p,std::uint8_t v)override{memory.WriteByte(p,v);}
};
class Lifecycle final : public pal4::NativeGameObjectAnimationLifecycle {
public:
    using NativeGameObjectAnimationLifecycle::NativeGameObjectAnimationLifecycle;
    std::uint32_t FindHierarchy(std::uint32_t)override{throw std::logic_error("unused hierarchy");}
    void ProcessAnimationData(pal4::GameObjectEmbeddedAnimationState&,std::uint32_t,std::int32_t)override{throw std::logic_error("unused frame");}
};
std::string_view Text(Storage& m,std::uint32_t field){return {reinterpret_cast<const char*>(m.ReadDword(field+4u)),m.ReadDword(field+8u)};}
}
int main()try{
    bool completed{};
    unsigned failed_points{};
    for(unsigned failure=1u;failure<100u;++failure){
        Storage m;m.fail_at=failure;
        std::array<std::uint32_t,160> object{};
        const auto address=reinterpret_cast<std::uint32_t>(object.data());
        m.WriteDword(address+0x174u,0x1234u);
        bool failed{},adopted{};
        try{
            pal4::NativeActorAnimationLoadRecords records(m,"gamedata\\PALActor\\472\\","472");
            Check(records.TablePath()=="gamedata\\PALActor\\472\\472.tab","real TAB path retained for catalog consumption");
            records.AppendAction("Z01","Z01.anm");records.AppendAction("C01","C01.anm");
            records.AllocateClips();
            const auto first=records.Records();
            for(unsigned i=0;i<2u;++i){
                auto clip=records.BeginClip(i);
                Check(clip->Path()==(i?"gamedata\\PALActor\\472\\C01.anm":"gamedata\\PALActor\\472\\Z01.anm"),
                    "SDK reader consumes real per-clip path");
                const auto record=first+i*68u;
                Check(Text(m,record)=="gamedata\\PALActor\\472\\" && Text(m,record+16u)==(i?"C01":"Z01") &&
                    m.ReadDword(record+12u)==31u && m.ReadDword(record+28u)==31u && !m.ReadDword(record+32u),
                    "actual clip record names/path are installed before the SDK read");
                records.SetAnimation(i,0x2000u+i);
            }
            records.Finish();
            Check(records.TablePath().empty(),"TAB text retires after clip and hierarchy preparation");
            Storage foreign;bool rejected{};
            try{records.AdoptInto(foreign,address);}catch(const std::logic_error&){rejected=true;}
            Check(rejected && !m.ReadDword(address+0x178u),"foreign adoption cannot publish records");
            records.AdoptInto(m,address);adopted=true;
            Check(!records.Records() && m.ReadDword(address+0x178u)==first &&
                m.ReadDword(first+32u)==0x2000u && m.ReadDword(first+68u+32u)==0x2001u,
                "object adopts the exact array used during loading with SDK pointers intact");
        }catch(const std::bad_alloc&){failed=true;++failed_points;}
        m.fail_at=0u;
        if(adopted){
            auto& state=*reinterpret_cast<pal4::GameObjectEmbeddedAnimationState*>(address+0x170u);
            Check(Text(m,state.words[21u])=="Z01" && Text(m,state.words[21u]+16u)=="Z01.anm" &&
                (state.words[22u]-state.words[21u])==64u,"native TAB records survive load service destruction");
            const auto first=state.words[2u];
            for(unsigned i=0;i<2u;++i)m.WriteDword(first+i*68u+32u,0u);
            Lifecycle lifecycle(m);lifecycle.DestructAnimationArray(first,68u,2u);(void)m.Free(first-4u);
            lifecycle.CleanupAnimationData(state);
        }
        Check(m.memory.OutstandingAllocations()==0u,"every load fault or adopted teardown releases all actual storage");
        if(!failed){completed=true;break;}
    }
    Check(completed && failed_points>10u,"bounded load fault sweep reaches success after all earlier failures");
    std::puts("Native animation records: TAB/COW/clip lifetime, SDK-read order, exact adoption and fault cleanup PASS");
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"FAIL: %s\n",e.what());return 1;}
