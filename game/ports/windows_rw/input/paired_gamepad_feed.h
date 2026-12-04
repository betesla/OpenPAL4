#pragma once
// Shared Windows input transport. This header is also vendored by pal4_inject.
// The publisher owns sampling; readers never fall back to physical input.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <xinput.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>
namespace pal4::paired {
inline constexpr const char* kEnvironment="PAL4_PAIRED_GAMEPAD_FEED";
inline constexpr DWORD kMagic=0x34475050u,kVersion=1u,kTimeoutMs=500u;
enum class Consumer { none, original, rebuilt };
struct Payload {
    DWORD magic{kMagic},version{kVersion},publisher{},tick{},packet{};
    DWORD original_pid{},rebuilt_pid{},connected{},enabled{};
    XINPUT_GAMEPAD pad{};
};
struct alignas(4) Shared {
    volatile LONG guard{},original_seen{},rebuilt_seen{};
    Payload payload{};
};
inline bool Configured(){const auto* name=std::getenv(kEnvironment);return name && *name;}
inline void Publish(Shared& shared,const Payload& payload){
    InterlockedIncrement(&shared.guard);MemoryBarrier();
    shared.payload=payload;
    MemoryBarrier();InterlockedIncrement(&shared.guard);
}
class Reader final {
    HANDLE mapping_{};Shared* shared_{};Consumer consumer_;
public:
    explicit Reader(Consumer consumer=Consumer::none):consumer_(consumer){}
    ~Reader(){if(shared_)UnmapViewOfFile(shared_);if(mapping_)CloseHandle(mapping_);}
    Reader(const Reader&)=delete;Reader& operator=(const Reader&)=delete;
    bool Read(Payload& out){
        out={};
        if(!shared_){
            const auto* name=std::getenv(kEnvironment);if(!name || !*name)return false;
            mapping_=OpenFileMappingA(FILE_MAP_ALL_ACCESS,FALSE,name);
            if(!mapping_)return false;
            shared_=static_cast<Shared*>(MapViewOfFile(mapping_,FILE_MAP_ALL_ACCESS,0,0,sizeof(Shared)));
            if(!shared_){CloseHandle(mapping_);mapping_=nullptr;return false;}
        }
        bool copied=false;
        for(unsigned attempt=0;attempt<8u;++attempt){
            const auto before=InterlockedCompareExchange(&shared_->guard,0,0);
            if(before&1)continue;
            std::memcpy(&out,&shared_->payload,sizeof(out));MemoryBarrier();
            if(before==InterlockedCompareExchange(&shared_->guard,0,0)){copied=true;break;}
        }
        if(!copied || out.magic!=kMagic || out.version!=kVersion ||
           static_cast<DWORD>(GetTickCount()-out.tick)>kTimeoutMs){out={};return false;}
        if(consumer_==Consumer::original)InterlockedExchange(&shared_->original_seen,out.packet);
        if(consumer_==Consumer::rebuilt)InterlockedExchange(&shared_->rebuilt_seen,out.packet);
        return true;
    }
    DWORD GetState(XINPUT_STATE* state){
        if(!state)return ERROR_BAD_ARGUMENTS;
        *state={};Payload value;
        if(!Read(value) || !value.enabled || !value.connected)return ERROR_DEVICE_NOT_CONNECTED;
        state->dwPacketNumber=value.packet;state->Gamepad=value.pad;return ERROR_SUCCESS;
    }
};
inline bool Active(){static Reader reader;Payload value;return reader.Read(value) && value.enabled!=0u;}
} // namespace pal4::paired
