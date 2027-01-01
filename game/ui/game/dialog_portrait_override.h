#pragma once
#include "ui/game/dialog_assets.h"
namespace pal4::portable {
// Scoped to the synchronous SetPortrait call. UI owns only an immutable
// member name and crop, never a borrowed guest pointer.
inline thread_local const UiImage* portraitOverride{};
// A dialog may be drawn again after the active content generation has changed.
// Keep the active page alive until it is superseded, bounded by the PNG limit.
inline thread_local std::pair<std::string,std::vector<std::uint8_t>> portraitPage;
inline std::optional<std::vector<std::uint8_t>> ReadScopedPortrait(std::string_view key){
    if(key==portraitPage.first)return portraitPage.second;
    return {};
}
struct ScopedPortrait {
    const UiImage* prior{};
    explicit ScopedPortrait(const UiImage& image):prior(portraitOverride){portraitOverride=&image;}
    ~ScopedPortrait(){portraitOverride=prior;}
};
}
