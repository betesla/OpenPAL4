#include "core/characters/native_animation_event_storage.h"
#include "core/characters/native_actor_animation_load_records.h"
#include "core/objects/native_game_object_animation_lifecycle.h"
#include "core/objects/game_object_animation_record.h"
#include "core/objects/game_object_animation_event_loader.h"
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
void Word(std::vector<std::uint8_t>& out,std::uint32_t value){const auto* p=reinterpret_cast<const std::uint8_t*>(&value);out.insert(out.end(),p,p+4u);}
void Text(std::vector<std::uint8_t>& out,std::string_view value){Word(out,static_cast<std::uint32_t>(value.size()+1u));out.insert(out.end(),value.begin(),value.end());out.push_back(0u);}
std::vector<std::uint8_t> Amf(){
    std::vector<std::uint8_t> out;
    const auto signature=pal4::GameObjectAnimationEventLoader::kSignature;
    Word(out,static_cast<std::uint32_t>(signature.size()));out.insert(out.end(),signature.begin(),signature.end());Word(out,3u);
    for(unsigned i=0;i<3u;++i){
        pal4::AnimationEventData event{};
        std::memcpy(event.data(),"actor",6u);std::memcpy(event.data()+64u,"Z01",4u);std::memcpy(event.data()+128u,"hold",5u);
        const auto trigger=0x3e800000u+i*0x800000u;
        std::memcpy(event.data()+192u,&trigger,4u);
        const std::uint32_t stale=0xdeadbeefu;std::memcpy(event.data()+196u,&stale,4u);std::memcpy(event.data()+200u,&stale,4u);
        event[300u]=static_cast<std::byte>(17u+i);
        const auto* p=reinterpret_cast<const std::uint8_t*>(event.data());out.insert(out.end(),p,p+event.size());
    }
    return out;
}
std::vector<std::uint8_t> Amd(){
    std::vector<std::uint8_t> out;Word(out,20070323u);Word(out,2u);
    Text(out,"alpha");Word(out,2u);Text(out,"speed");Text(out,"3.5");Text(out,"long");Text(out,std::string(80u,'x'));
    Text(out,"empty");Word(out,0u);return out;
}
std::uint32_t Construct(Storage& m){
    const auto p=m.Allocate(72u);std::memset(reinterpret_cast<void*>(p),0,72u);m.WriteDword(p,1u);
    pal4::GameObjectAnimationRecord::Construct(*reinterpret_cast<pal4::GameObjectAnimationRecordState*>(p+4u),p+4u,0u);
    pal4::NativeActorAnimationLoadRecords::AssignText(m,p+4u,"gamedata\\PALActor\\472\\");
    pal4::NativeActorAnimationLoadRecords::AssignText(m,p+20u,"Z01");return p+4u;
}
void Destroy(Storage& m,std::uint32_t record){Lifecycle runtime(m);runtime.DestructAnimationArray(record,68u,1u);(void)m.Free(record-4u);}
void CheckLoaded(Storage& m,std::uint32_t record){
    const auto first=m.ReadDword(record+40u),end=m.ReadDword(record+44u),cap=m.ReadDword(record+48u);
    Check(end-first==3u*332u && cap-first==4u*332u,"native AMF vector retains original growth capacity");
    for(unsigned i=0;i<3u;++i){const auto p=first+i*332u;Check(m.ReadDword(p+196u)==0u && m.ReadDword(p+200u)==m.ReadDword(p+192u) &&
        *reinterpret_cast<const std::uint8_t*>(p+300u)==17u+i,"real event payload normalization preserves raw tail");}
    const auto view=pal4::NativeAnimationEventStorage::SnapshotSidecar(m,record+52u);
    Check(view.size()==2u && view[0].name=="alpha" && view[0].entries.size()==2u && view[0].entries[0]==std::pair<std::string,std::string>{"speed","3.5"} &&
        view[0].entries[1].second==std::string(80u,'x') && view[1].name=="empty" && view[1].entries.empty(),"consumers derive AMD views from actual native tables");
}
}
int main()try{
    const auto amf=Amf(),amd=Amd();
    bool completed{};unsigned failure_points{};
    for(unsigned failure=1u;failure<150u;++failure){
        Storage m;const auto record=Construct(m);m.calls=0u;m.fail_at=failure;
        std::vector<std::string> paths;
        const pal4::NativeAnimationEventStorage::Reader reader=[&](std::string_view path)->std::optional<std::vector<std::uint8_t>>{
            bool native{};for(const auto p:m.memory.AllocationAddresses())if(p+1u==reinterpret_cast<std::uint32_t>(path.data()))native=true;
            Check(native,"resource reader consumes real owned native COW paths");paths.emplace_back(path);
            if(path.ends_with(".amf"))return amf;if(path.ends_with(".amd"))return amd;return std::nullopt;
        };
        bool failed{};
        try{
            Check(pal4::NativeAnimationEventStorage::Load(m,record,reader),"native event load succeeds");CheckLoaded(m,record);
            Check(paths==std::vector<std::string>{"gamedata\\PALActor\\472\\Z01.amf","gamedata\\PALActor\\472\\Z01.amd"},"AMF precedes delayed AMD consumption");
            const auto pointer=m.ReadDword(m.ReadDword(record+56u));
            pal4::NativeActorAnimationLoadRecords::AssignText(m,m.ReadDword(pointer+20u)+16u,"4.25");
            Check(pal4::NativeAnimationEventStorage::SnapshotSidecar(m,record+52u)[0].entries[0].second=="4.25","native table mutation reaches consumer views");
        }catch(const std::bad_alloc&){failed=true;++failure_points;}
        m.fail_at=0u;Destroy(m,record);
        Check(m.memory.OutstandingAllocations()==0u,"all AMF/AMD path, temporary, event, table and record failures clean up");
        if(!failed){completed=true;break;}
    }
    Check(completed && failure_points>0u,"bounded native animation event allocation sweep reaches success");
    {
        Storage m;const auto record=Construct(m);
        const pal4::NativeAnimationEventStorage::Reader reader=[&](std::string_view p)->std::optional<std::vector<std::uint8_t>>{return p.ends_with(".amf")?amf:amd;};
        Check(pal4::NativeAnimationEventStorage::Load(m,record,reader),"populate before missing/reload cases");
        unsigned reads{};
        const pal4::NativeAnimationEventStorage::Reader missing=[&](std::string_view)->std::optional<std::vector<std::uint8_t>>{++reads;return std::nullopt;};
        Check(!pal4::NativeAnimationEventStorage::Load(m,record,missing) && reads==1u,"missing AMF does not request AMD");CheckLoaded(m,record);
        Check(pal4::NativeAnimationEventStorage::Load(m,record,reader),"reloading replaces actual content without duplicating tables");CheckLoaded(m,record);
        auto broken=amf;broken.resize(7u);bool rejected{};
        const pal4::NativeAnimationEventStorage::Reader truncated=[&](std::string_view)->std::optional<std::vector<std::uint8_t>>{return broken;};
        try{(void)pal4::NativeAnimationEventStorage::Load(m,record,truncated);}catch(const std::runtime_error&){rejected=true;}
        Check(rejected,"truncated AMF fails without leaking temporary paths or record ownership");Destroy(m,record);
        Check(m.memory.OutstandingAllocations()==0u,"missing, reload and truncated cases release all owners");
    }
    std::puts("Native AMF/AMD ownership, COW paths, actual mutation, growth, reload and allocation-fault cleanup PASS");return 0;
}catch(const std::exception& e){std::fprintf(stderr,"FAIL: %s\n",e.what());return 1;}
