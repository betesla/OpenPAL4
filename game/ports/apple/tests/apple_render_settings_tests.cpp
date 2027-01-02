#include "../apple_render_settings.h"
#include <cassert>

namespace pal4::apple {
AppleGameSettings appleSettings;
int saves{};
void SaveRenderSettings() { ++saves; }
}

int main() {
    using namespace pal4::apple;
    using pal4::vulkan::RenderPreferences;
    const RenderPreferences old{30, 4, 3, 67}, requested{90, 16, 8, 85};
    SetRendering(appleSettings, old);
    assert(LoadRendering({}) == RenderPreferences{}); // CLI ignores launcher state
    appleSettings.active = true;
    assert(LoadRendering({}) == old);
    SaveRendering({}, requested);
    assert(LoadRendering({}) == requested && saves == 1);
    SaveRendering({}, {55, 3, 10});
    assert(LoadRendering({}) == RenderPreferences{} && saves == 2);
    appleSettings.fpsLimit = -30;
    appleSettings.anisotropy = 0;
    appleSettings.renderDistance = -1;
    appleSettings.renderScalePercent = -1;
    assert(LoadRendering({}) == RenderPreferences{});
}
