#pragma once
#include "apple_launcher.h"
#include "launcher/ui/settings.h"
#include <array>

namespace pal4::apple::settings {
namespace spec = launcher::settings;

// One binding per stored row, for both directions of the defaults <-> game bridge.
// Transient session, panel and background recovery fields never enter the draft.
template<class State, class Visit>
constexpr void VisitRows(State& s, Visit visit) {
    visit(spec::MSAA, "MSAA", s.samples);
    visit(spec::FPS_LIMIT, "FPSLimit", s.fpsLimit);
    visit(spec::ANISOTROPY, "Anisotropy", s.anisotropy);
    visit(spec::DISTANCE, "RenderDistance", s.renderDistance);
    visit(spec::RENDER_SCALE, "RenderScalePercent", s.renderScalePercent);
    visit(spec::MOBILE, "MobileUI", s.mobileUi);
    visit(spec::FORCE_PAD, "ForceVirtualPad", s.forceVirtualPad);
    visit(spec::TILT, "CombatTilt", s.combatTilt);
    visit(spec::DEGREES, "CombatTiltDegrees", s.tiltDegrees);
    visit(spec::REVERSE, "CombatTiltReversed", s.reverseTilt);
    visit(spec::FPS, "ShowFPS", s.fps);
    visit(spec::GRAPH, "ShowFPSGraph", s.graph);
    visit(spec::DEBUG_MENU, "DebugMenu", s.debug);
    visit(spec::HIDE_ARROW, "HideDebugArrow", s.hideArrow);
}

constexpr bool Supported(int mask, int samples) {
    return samples == 0 || ((samples == 2 || samples == 4) && (mask & samples));
}

struct Draft {
    int mask = -1;
    std::array<int, spec::COUNT> values{};

    void load(const AppleGameSettings& state, int supported) {
        mask = supported;
        VisitRows(state, [&](spec::Id id, const char*, int value) {
            const auto& row = spec::rows[id];
            if (id == spec::MSAA && !Supported(mask, value))
                value = value == 4 && Supported(mask, 2) ? 2 : 0;
            if (id == spec::RENDER_SCALE && row.options[row.index(value)].value != value) value = 100;
            if (id == spec::DEGREES && row.options[row.index(value)].value != value) value = 10;
            values[id] = row.options[row.index(value)].value;
        });
    }

    void apply(AppleGameSettings& state) const {
        VisitRows(state, [&](spec::Id id, const char*, auto& value) { value = values[id]; });
    }

    bool enabled(spec::Id id) const {
        if (id == spec::MSAA) return (mask & 6) != 0;
        return (id != spec::DEGREES && id != spec::REVERSE) || values[spec::TILT];
    }

    void step(spec::Id id, int direction) {
        const auto& row = spec::rows[id];
        const int count = int(row.options.size());
        if (!count || !enabled(id)) return;
        int i = row.index(values[id]);
        do {
            i = (i + count + direction) % count;
        } while (id == spec::MSAA && !Supported(mask, row.options[i].value));
        values[id] = row.options[i].value;
    }
};
}
