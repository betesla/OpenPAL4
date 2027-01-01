#pragma once
#include "media/audio/sound_asset.h"
#include "core/resources/mounted_resource.h"
#include <algorithm>
#include <filesystem>
#include <utility>
namespace pal4::portable {
// A missing signed resource follows exactly the original sound reader. The
// pinned mount supplies immutable verified bytes, not a guest-provided path.
inline SoundReader WithMountedDialogue(SoundReader original,std::filesystem::path gameData) {
    return [original=std::move(original),gameData=std::move(gameData)](std::string_view path) {
        if(path.starts_with(kOriginalSoundPrefix)) {
            auto name=std::string(path.substr(kOriginalSoundPrefix.size()));
            if(name.size()<=132 && name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-. ")==std::string::npos && name.find("..") == std::string::npos) {
                for(char& c:name)if(c>='A'&&c<='Z')c+=char('a'-'A');
                if(name.ends_with(".mp3") || name.ends_with(".wav"))
                    if(auto file=gameResources.open("palsound/"+name))return file.bytes(64u<<20);
            }
        }
        return original ? original(path) : ReadOriginalSound(gameData,path);
    };
}
}
