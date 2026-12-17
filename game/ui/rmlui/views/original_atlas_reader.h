#pragma once
#include "original_image.h"
#include <list>
#include <utility>

namespace pal4::rmlui {
// One cache per immutable UI source. Store decoded source pixels only;
// cropping, mirroring, premultiplication and fading are per-request.
class OriginalAtlasReader {
public:
    explicit OriginalAtlasReader(portable::UiReader reader,std::size_t budget=20u*1024*1024)
        :reader_(std::move(reader)),budget_(budget){}
    OriginalImagePixels Read(std::string_view uri);
private:
    struct Entry {std::string member;OriginalImagePixels pixels;};
    portable::UiReader reader_;
    std::size_t budget_,used_{};
    std::list<Entry> atlases_;
};
}
