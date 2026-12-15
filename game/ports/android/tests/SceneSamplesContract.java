package org.pal4.port;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

public final class SceneSamplesContract {
    private static void selection(int mask, int saved, int expected) {
        int actual = SceneSamples.selected(mask, saved);
        if (actual != expected || !SceneSamples.supported(mask, actual)) {
            throw new AssertionError("mask=" + mask + ", saved=" + saved + ", actual=" + actual);
        }
    }

    private static void launch(int saved, int override, int expected) {
        List<String> args = new ArrayList<>(Arrays.asList("--load-slot", "3"));
        SceneSamples.appendArguments(args, saved, override);
        List<String> wanted = expected == 0 ? Arrays.asList("--load-slot", "3")
            : Arrays.asList("--load-slot", "3", "--scene-samples", Integer.toString(expected));
        if (!args.equals(wanted)) throw new AssertionError(args);
    }

    public static void main(String[] args) {
        for (int mask : new int[]{SceneSamples.UNKNOWN, 0, 2, 4, 6}) {
            selection(mask, 0, 0);
            selection(mask, 3, 0);
            selection(mask, 8, 0);
        }
        selection(SceneSamples.UNKNOWN, 2, 2);
        selection(SceneSamples.UNKNOWN, 4, 4);
        selection(0, 4, 0);
        selection(2, 4, 2);
        selection(4, 2, 0);
        selection(4, 4, 4);
        selection(6, 2, 2);
        selection(6, 4, 4);
        launch(0, SceneSamples.UNKNOWN, 0);
        launch(4, 0, 0);
        launch(4, 2, 2);
        launch(4, SceneSamples.UNKNOWN, 4);
        launch(0, 4, 4);
        launch(2, 3, 2);
        launch(2, 8, 2);
        launch(8, SceneSamples.UNKNOWN, 0);
    }
}
