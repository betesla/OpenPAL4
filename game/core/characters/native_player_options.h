#pragma once
#include "core/characters/player_display_settings.h"
#include <functional>
namespace pal4 {
class NativeDialogSettingsSnapshot;class IDialogManagerSettingsWriteRuntime;
class NativeBackgroundMusicRuntime;class IGlobalDataScaleRuntime;
class NativeMilesSound2dRuntime;class NativeModernGamepad;
struct NativePlayerOptionsServices {
    NativeDialogSettingsSnapshot& settings;
    IDialogManagerSettingsWriteRuntime& writer;
    NativeBackgroundMusicRuntime& music;
    IGlobalDataScaleRuntime& rendering;
    std::function<std::vector<NativeMilesSound2dRuntime*>()> samples;
    NativeModernGamepad* controller{};
    std::function<void()> toggle_controller;
};
std::vector<portable::PlayerSettingOption> ReadNativePlayerOptions(const NativePlayerOptionsServices&);
void ApplyNativePlayerOptions(const NativePlayerOptionsServices&,const std::vector<portable::PlayerSettingOption>&);
}
