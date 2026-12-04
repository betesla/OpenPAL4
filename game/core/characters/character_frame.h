#pragma once
#include <cstdint>
#include <functional>

namespace pal4::portable {
// Synchronous borrowed services for the original contiguous character phase.
// Closures consume the actual host-owned collections; no default empty service.
struct ChapterCharacterFrame {
    std::function<void(std::uint32_t camera)> players,npcs,monsters;
};
void RenderChapterCharacters(std::uint32_t camera,const ChapterCharacterFrame&);
}
