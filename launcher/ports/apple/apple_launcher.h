#pragma once
#include "launcher/core/import/data_import.h"

// The launcher does not include the game, SDL or the renderer. The game host
// prepares the previous session report and applies the selected UI settings.
namespace pal4::apple {
struct AppleGameSettings {
    bool active{}, fps{}, graph{}, debug{}, advance{}, speed{};
    bool mobileUi{}, combatTilt{};
    float position{}, height = .35f;
    int samples{}, fpsLimit{}, anisotropy{1}, renderDistance{1}, renderScalePercent{100}, tiltDegrees{10};
    bool reverseTilt{}, hideArrow{}, forceVirtualPad{}, continueBackground{};
    std::string version;
};
extern AppleGameSettings appleSettings;
void SavePanelSettings();
void SaveRenderSettings();
void SaveSceneSampleMask(unsigned mask);
launcher::DataLocations ResourceLocations(const std::filesystem::path& root,
                                          const std::filesystem::path& bundled = {});
bool PresentLauncher(const launcher::DataLocations&, void* scene);
}
