#pragma once

#include "core/session/game_session.h"
#include "core/resources/game_path.h"
#include "core/resources/package.h"
#include "media/media.h"
#include <fstream>
#include <stdexcept>

namespace pal4::portable {
// Normal entry, save restore and return from battle/shop must all run the
// original initializer against the same live globals and music owner.
inline void RestoreChapterSceneMusic(ChapterHost& host,const MusicBookmark& resume={}) {
    if (!host.arena || !host.game_media)
        throw std::logic_error("scene music requires an arena and media owner");
    std::ifstream input(ResolveOriginalPath(host.game_data+"/script.cpk"),std::ios::binary);
    if (!input) throw std::runtime_error("scene music script package is missing");
    PackageReader package(input);
    const auto& scene=host.arena->description;
    host.game_media->RestoreSceneMusic(scene.world,scene.scene,host.game_globals,package.Read("music.csb"),resume);
}
} // namespace pal4::portable
