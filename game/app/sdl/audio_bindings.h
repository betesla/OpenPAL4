#pragma once
#include "media/audio/audio.h"
#include "core/session/game_session.h"
#include "core/saves/native_dialog_settings_snapshot.h"

namespace pal4::sdl_game {
// The host owns these services and must outlive the returned audio owner.
inline AudioBindings MakeAudioBindings(portable::ChapterHost& host) {
    AudioBindings result;
    if(host.global_snapshot)
        result.levels=std::array<float,2>{host.global_snapshot->AudioLevel(0),host.global_snapshot->AudioLevel(1)};
    result.trace=&host.trace;
    result.sound_owner=[&host]{return host.sound_services.get();};
    result.sound_generation=[&host]{return host.media_generation;};
    result.music_generation=[&host]{return host.game_media?host.game_media->Generation():0u;};
    result.music_finished=[&host](std::uint64_t generation,std::uint64_t operation){
        if(host.game_media)host.game_media->MusicTrackFinished(generation,operation);
    };
    return result;
}
}
