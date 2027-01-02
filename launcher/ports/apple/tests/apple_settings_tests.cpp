// Standalone C++20 contract; no Apple SDK, Foundation or game library required.
#include "launcher/ports/apple/apple_settings_model.h"
#include <cassert>
#include <set>
#include <string_view>

namespace spec = pal4::launcher::settings;
namespace model = pal4::apple::settings;

int main() {
    pal4::apple::AppleGameSettings game;
    std::set<std::string_view> keys;
    std::set<spec::Id> bindings;
    model::VisitRows(game, [&](spec::Id id, const char* key, int) {
        assert(keys.insert(key).second && bindings.insert(id).second);
    });
    for (int i = 0; i < spec::COUNT; ++i) {
        const auto& row = spec::rows[i];
        assert(row.id == i && row.section >= 0 && row.section < int(std::size(spec::sections)));
        assert(bindings.contains(row.id) == !row.options.empty());
        for (int j = 0; j < int(row.options.size()); ++j)
            assert(row.index(row.options[j].value) == j);
    }
    assert(keys.contains("ForceVirtualPad") && keys.contains("ShowFPSGraph"));
    model::Draft draft;
    game.samples = 4;
    game.renderDistance = -1;
    game.renderScalePercent = -1;
    game.anisotropy = 3;
    game.tiltDegrees = 100;
    draft.load(game, 2);
    assert(draft.values[spec::MSAA] == 2 && draft.values[spec::DISTANCE] == 1);
    assert(draft.values[spec::RENDER_SCALE] == 100);
    draft.step(spec::RENDER_SCALE, 1);
    assert(draft.values[spec::RENDER_SCALE] == 50);
    assert(draft.values[spec::ANISOTROPY] == 1 && draft.values[spec::DEGREES] == 10);
    draft.step(spec::MSAA, 1);
    assert(draft.values[spec::MSAA] == 0);
    draft.step(spec::MSAA, -1);
    assert(draft.values[spec::MSAA] == 2);
    draft.step(spec::DEGREES, 1);
    assert(draft.values[spec::DEGREES] == 10);
    draft.step(spec::TILT, 1);
    draft.step(spec::REVERSE, 1);
    draft.step(spec::DEGREES, 1);
    draft.step(spec::FPS_LIMIT, -1);
    draft.step(spec::ANISOTROPY, -1);
    draft.step(spec::DISTANCE, -1);
    draft.step(spec::FORCE_PAD, 1);
    draft.step(spec::HIDE_ARROW, 1);
    assert(game.samples == 4 && !game.combatTilt && game.fpsLimit == 0); // discardable
    game.position = .25f;
    game.continueBackground = true;
    draft.apply(game);
    assert(game.combatTilt && game.reverseTilt && game.tiltDegrees == 9);
    assert(game.fpsLimit == 120 && game.anisotropy == 16 && game.renderDistance == 8);
    assert(game.renderScalePercent == 50);
    assert(game.samples == 2 && game.hideArrow && game.forceVirtualPad);
    assert(game.position == .25f && game.continueBackground);
    draft.load(game, 4);
    assert(draft.values[spec::MSAA] == 0); // no implicit upgrade
    draft.load(game, 0);
    assert(!draft.enabled(spec::MSAA));
    draft.load(game, -1);
    draft.step(spec::MSAA, 1);
    assert(draft.values[spec::MSAA] == 4);
}
