#pragma once
#include <cstddef>

// UTF-8 JSON. One caller per session, initially null; "exit" frees it.
// 0: ok, 1: error envelope, 2: invalid pointers or buffer (no execution).
extern "C" int pal4_world_v1(void** session, const char* request, char* response,
                             std::size_t capacity) noexcept;
