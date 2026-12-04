#pragma once
#include <cstdint>

namespace pal4::graphics {
// The caller owns the context and source texture. Draw after the world and
// before UI; the source must not be attached to the current draw framebuffer.
class LibrwOldTvPass {
public:
    LibrwOldTvPass() = default;
    ~LibrwOldTvPass() = default;
    LibrwOldTvPass(const LibrwOldTvPass&) = delete;
    LibrwOldTvPass& operator=(const LibrwOldTvPass&) = delete;
    void Initialize();
    void Draw(std::uint32_t sourceTexture);
    void Release();
    void Abandon() noexcept;
private:
    std::uint32_t program_{}, vao_{};
    int source_{};
};
}
