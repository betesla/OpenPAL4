package org.pal4.port;

import android.content.Context;
import android.content.SharedPreferences;

/** Android game settings shared by the launcher and the in-game controls. */
final class AndroidGameSettings {
    static final String SHOW_FPS = "show_fps";
    static final String MOBILE_UI = "mobile_ui";
    static final String FORCE_VIRTUAL_PAD = "force_virtual_pad";
    static final String COMBAT_TILT = "combat_tilt";
    static final String COMBAT_TILT_DEGREES = "combat_tilt_degrees";
    static final String COMBAT_TILT_REVERSED = "combat_tilt_reversed";
    static final String SHOW_FPS_GRAPH = "show_fps_graph";
    static final String DEBUG_MENU = "debug_menu";
    static final String HIDE_DEBUG_ARROW = "hide_debug_arrow";
    static final String SCENE_SAMPLES = "scene_samples";
    static final String SAMPLE_MASK = "scene_sample_mask";
    static final String FPS_LIMIT = "fps_limit";
    static final String ANISOTROPY = "anisotropy";
    static final String RENDER_SCALE_PERCENT = "render_scale_percent";
    static final String RENDER_DISTANCE = "render_distance";

    private AndroidGameSettings() {}

    static SharedPreferences displaySettings(Context context) {
        return context.getSharedPreferences("pal4_display_settings", Context.MODE_PRIVATE);
    }

    static boolean showFps(Context context) {
        return displaySettings(context).getBoolean(SHOW_FPS, false);
    }

    static final class Tilt {
        final boolean enabled, reversed;
        final int degrees;

        Tilt(boolean enabled, int degrees, boolean reversed) {
            this.enabled = enabled;
            this.degrees = CombatTiltGesture.degrees(degrees);
            this.reversed = reversed;
        }

        static Tilt read(SharedPreferences prefs) {
            return new Tilt(prefs.getBoolean(COMBAT_TILT, true),
                prefs.getInt(COMBAT_TILT_DEGREES, CombatTiltGesture.DEFAULT_DEGREES),
                prefs.getBoolean(COMBAT_TILT_REVERSED, false));
        }

        SharedPreferences.Editor writeTo(SharedPreferences.Editor editor) {
            return editor.putBoolean(COMBAT_TILT, enabled).putInt(COMBAT_TILT_DEGREES, degrees)
                .putBoolean(COMBAT_TILT_REVERSED, reversed);
        }
    }

    static boolean forceVirtualPad(Context context) {
        return displaySettings(context).getBoolean(FORCE_VIRTUAL_PAD, false);
    }

    static boolean debugMenuEnabled(Context context) {
        return displaySettings(context).getBoolean(DEBUG_MENU, false);
    }

    static boolean hideDebugArrow(Context context) {
        return displaySettings(context).getBoolean(HIDE_DEBUG_ARROW, false);
    }

    static int sceneSamples(Context context) {
        SharedPreferences prefs = displaySettings(context);
        return SceneSamples.selected(prefs.getInt(SAMPLE_MASK, SceneSamples.UNKNOWN),
            prefs.getInt(SCENE_SAMPLES, 0));
    }

    static int fpsLimit(Context context) {
        return RenderSettings.fpsLimit(displaySettings(context).getInt(FPS_LIMIT, 0));
    }

    static int anisotropy(Context context) {
        return RenderSettings.anisotropy(displaySettings(context).getInt(ANISOTROPY, 1));
    }

    static int renderDistance(Context context) {
        return RenderSettings.renderDistance(displaySettings(context).getInt(RENDER_DISTANCE, 1));
    }

    static int renderScalePercent(Context context) {
        return RenderSettings.renderScalePercent(displaySettings(context).getInt(RENDER_SCALE_PERCENT, 100));
    }

    static void reportSceneSampleMask(Context context, int mask) {
        displaySettings(context).edit().putInt(SAMPLE_MASK, mask & SceneSamples.MASK).apply();
    }
}
