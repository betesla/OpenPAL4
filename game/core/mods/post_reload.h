#pragma once
#include <cstddef>

namespace pal4::mods {
// Host-only ABI. The signed VM lends immutable spans during prepare() only.
// A successful opaque ticket must be finished exactly once by its allocator.
struct PostInputV1 {
    const char *key,*owner,*data;
    std::size_t size;
};
struct PostBindingV1 {
    void* (*prepare)(const PostInputV1*,std::size_t,char*,std::size_t) noexcept{};
    void (*finish)(void*,bool publish) noexcept{};
    explicit operator bool() const noexcept { return prepare && finish; }
};
// A RenderSession installs its compiler on the owning game thread. No JSON
// request can install callbacks. An older or non-rendering host stays cold.
bool BindPostCompiler(PostBindingV1) noexcept;
} // namespace pal4::mods
