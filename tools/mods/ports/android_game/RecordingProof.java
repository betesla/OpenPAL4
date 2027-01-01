package org.pal4.port;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Context;
import android.content.pm.ApplicationInfo;
import android.os.Bundle;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import org.json.JSONObject;

/** Separate test-only shell. Read a finished silent capture through its owner's app context.
 * No player data, arbitrary paths, permission changes or overwriting previous evidence. */
public final class RecordingProof extends Instrumentation {
    private Bundle args;
    private static final int LIMIT = 128 << 20;

    @Override public void onCreate(Bundle input) {
        super.onCreate(input);
        args = input;
        start();
    }

    private static void require(boolean ok, String reason) throws IOException {
        if (!ok) throw new IOException(reason);
    }

    @Override public void onStart() {
        Bundle result = new Bundle();
        try {
            Context app = getTargetContext();
            String name = args.getString("clip", "");
            String deployment = args.getString("deployment", "");
            String ticket = args.getString("ticket", "");
            require("org.pal4.port.vkmods.library".equals(app.getPackageName())
                    && (app.getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0
                    && name.matches("clip-[0-9]{13}-[0-9]{1,2}")
                    && deployment.matches("[a-f0-9]{32}") && ticket.matches("[a-f0-9]{32}"),
                    "Expected isolated lab recording identity");
            Path external = app.getExternalFilesDir(null).toPath();
            JSONObject marker = AndroidModFiles.readJson(external.resolve("pal4-replay-marker.json"));
            require(marker.getInt("schema") == 1 && deployment.equals(marker.getString("deployment"))
                    && app.getPackageName().equals(marker.getString("package"))
                    && "vklibrary".equals(marker.getString("avd")), "Wrong lab deployment");
            Path dir = external;
            for (String part : new String[]{"PAL4", "recordings", name}) {
                dir = dir.resolve(part);
                require(Files.isDirectory(dir, LinkOption.NOFOLLOW_LINKS), "Missing capture directory");
            }
            Path source = dir.resolve("silent.mp4");
            AndroidModFiles.regular(source);
            long size = Files.size(source);
            require(size >= 128 && size <= LIMIT && Long.toString(size).equals(args.getString("bytes"))
                    && Files.notExists(dir.resolve("pending.mp4"), LinkOption.NOFOLLOW_LINKS),
                    "Expected final recording of observed size");
            Path output = AndroidModFiles.directory(app.getCacheDir().toPath(), "recording-proof");
            Path copy = Files.createFile(output.resolve(ticket + ".mp4"));
            String digest;
            try (InputStream in = Files.newInputStream(source)) {
                digest = AndroidModFiles.copy(in, copy, LIMIT);
            }
            try (InputStream in = Files.newInputStream(source)) {
                require(Files.size(copy) == size && digest.equals(AndroidModFiles.copy(in, null, LIMIT)),
                        "Capture changed during readback");
            }
            result.putString("ticket", ticket);
            result.putString("clip", name);
            result.putString("sha256", digest);
            finish(Activity.RESULT_OK, result);
        } catch (Exception e) {
            result.putString("failure", android.util.Log.getStackTraceString(e));
            finish(Activity.RESULT_CANCELED, result);
        }
    }
}
