package org.pal4.port;

import static org.pal4.port.LauncherSettings.*;

/** No Android SDK required: assert the UI-to-player boundary uses persisted values, not indices. */
public final class LauncherSettingsContract {
    private static void require(boolean ok) {
        if (!ok) throw new AssertionError();
    }

    public static void main(String[] args) {
        int section = 0;
        for (LauncherSettings item : ROWS) {
            require(item.section >= section && item.section < SECTIONS.length);
            section = item.section;
            require(!item.title.isEmpty() && item.labels.length == item.values.length);
            require((item == EDIT_PAD) == (item.values.length == 0));
            for (int i = 0; i < item.values.length; i++) {
                int value = item.values[i];
                require(item.index(value) == i && !item.labels[i].isEmpty());
                if (item == MSAA) require(SceneSamples.supported(SceneSamples.MASK, value));
                if (item == FPS_LIMIT) require(value == RenderSettings.fpsAt(i));
                if (item == DISTANCE) require(value == RenderSettings.distanceAt(i));
                if (item == RENDER_SCALE) require(value == RenderSettings.scaleAt(i));
                if (item == ANISOTROPY) require(value == RenderSettings.anisotropyAt(i));
                if (item == DEGREES) require(value == CombatTiltGesture.MAX_DEGREES - i);
            }
        }
        require(section == SECTIONS.length - 1);
        require(DEGREES.values[DEGREES.values.length-1] == CombatTiltGesture.MIN_DEGREES);
        require(ANISOTROPY.values[ANISOTROPY.index(-1)] == 1);
        require(FPS_LIMIT.values[FPS_LIMIT.index(-1)] == 0);
    }
}
