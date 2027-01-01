#pragma once
#include <cstddef>
#include <cstdint>

// A response is borrowed until the next request. Only the engine sees native
// pointers. A synchronous guest call can never retain this descriptor.
struct Pal4FrameV2 {
    void* context;
    const char* (*request)(void*,const char*,std::size_t,std::size_t*) noexcept;
};

// Engine-only "mounts.v1" response. Host-owned immutable generation and
// C callbacks, never a guest pointer. Retain until the last decoder closes.
struct Pal4MountV1 {
    void* handle;
    int (*lookup)(void*,const char*,std::uint64_t*) noexcept;
    int (*read)(void*,const char*,std::uint64_t,char*,std::size_t) noexcept;
    void (*release)(void*) noexcept;
};

// Stable engine ABI, never loaded from a MOD package. No CRT-owned object,
// exception or borrowed buffer survives a call across the compiler boundary.
extern "C" int pal4_combat_v1(void** session, const char* operation, const char* payload,
                              float* main_value, float* secondary, char* diagnostic,
                              std::size_t capacity) noexcept;
