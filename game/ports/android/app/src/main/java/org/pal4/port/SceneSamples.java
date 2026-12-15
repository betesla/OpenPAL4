package org.pal4.port;

import java.util.List;

/** Launcher policy only. Vulkan validates the request against the live render targets. */
final class SceneSamples {
    static final int UNKNOWN = -1;
    static final int MASK = 2 | 4;

    private SceneSamples() {}

    static boolean supported(int mask, int count) {
        return count == 0 || ((count == 2 || count == 4) && (mask & count) != 0);
    }

    // Before the first Vulkan launch both options are provisional. Never raise
    // a 2x request to 4x on a device that supports only the costlier mode.
    static int selected(int mask, int saved) {
        if (supported(mask, saved)) return saved;
        return saved == 4 && supported(mask, 2) ? 2 : 0;
    }

    static void appendArguments(List<String> args, int saved, int override) {
        // An explicit launch request is not a preference or a cached capability.
        int samples = supported(MASK, override) ? override : selected(MASK, saved);
        if (samples != 0) {
            args.add("--scene-samples");
            args.add(Integer.toString(samples));
        }
    }
}
