package org.pal4.probe.post;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Context;
import android.os.Bundle;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;

/** Runs only in the self-targeted test package, never in the game. */
public final class Probe extends Instrumentation {
    private static native void runProbe(String directory);

    @Override public void onCreate(Bundle args) {
        super.onCreate(args);
        start();
    }

    private static void extract(Context context, Path root, String group, String file) throws Exception {
        try (InputStream in = context.getAssets().open(group + "-" + file)) {
            Files.copy(in, root.resolve(file));
        }
    }

    @Override public void onStart() {
        Bundle data = new Bundle();
        try {
            Context app = getTargetContext();
            if (!app.getPackageName().equals(getContext().getPackageName()) ||
                    !app.getPackageName().matches("org\\.pal4\\.probe\\.post\\.t[0-9a-f]{32}"))
                throw new IllegalStateException("not a self-targeted test package");
            Path root = Files.createDirectory(app.getCacheDir().toPath().resolve("post"));
            for (String group : new String[]{"bloom", "halation"}) {
                Path dir = Files.createDirectory(root.resolve(group));
                Path lib = Files.createDirectory(dir.resolve("library"));
                extract(app, dir, group, "trust.json");
                extract(app, dir, group, "profile.lock");
                extract(app, lib, group, "pal4.base.p4mod");
                extract(app, lib, group, "demo.bloom.p4mod");
                if (group.equals("halation")) extract(app, lib, group, "demo.halation.p4mod");
            }
            System.loadLibrary("post_probe");
            runProbe(root.toString());
            data.putString("post", "PASS");
            finish(Activity.RESULT_OK, data);
        } catch (Throwable failure) {
            data.putString("error", android.util.Log.getStackTraceString(failure));
            finish(Activity.RESULT_CANCELED, data);
        }
    }
}
