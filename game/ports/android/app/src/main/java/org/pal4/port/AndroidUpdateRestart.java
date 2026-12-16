package org.pal4.port;

import android.content.BroadcastReceiver;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.util.Log;

/** The installer can kill the old process before delivering its success callback. */
public final class AndroidUpdateRestart extends BroadcastReceiver {
    private static final long WINDOW_MS = 30 * 60 * 1000L;

    private static SharedPreferences prefs(Context context) {
        return context.getSharedPreferences("pal4_update_commit", Context.MODE_PRIVATE);
    }

    static boolean remember(Context context, int session, int target, String token) {
        // This must survive replacement. Only arm it for a verified, user-requested APK.
        return target > BuildConfig.VERSION_CODE && prefs(context).edit().clear()
            .putInt("session", session).putInt("target", target).putString("token", token)
            .putLong("started", System.currentTimeMillis()).commit();
    }

    static void clear(Context context) {
        prefs(context).edit().clear().apply();
    }

    static boolean matches(long started, long now, int target, int installed) {
        return started > 0 && now >= started && now - started <= WINDOW_MS
            && target > 0 && target == installed;
    }

    static boolean completed(Context context) {
        SharedPreferences p = prefs(context);
        return matches(p.getLong("started", 0), System.currentTimeMillis(),
            p.getInt("target", -1), BuildConfig.VERSION_CODE);
    }

    static boolean ownsCallback(Context context, int session, String token) {
        SharedPreferences p = prefs(context);
        return session >= 0 && session == p.getInt("session", -1)
            && token != null && token.equals(p.getString("token", null))
            && p.getInt("target", -1) > BuildConfig.VERSION_CODE;
    }

    @Override public void onReceive(Context context, Intent intent) {
        if (!Intent.ACTION_MY_PACKAGE_REPLACED.equals(intent.getAction()) || !completed(context)) return;
        // The launcher consumes the marker, including when the installer callback won the race.
        // Normal store/ADB installs must never bring the game to the foreground.
        Intent launch = Intent.makeMainActivity(new ComponentName(context, AndroidLauncherActivity.class))
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP);
        try { context.startActivity(launch); }
        catch (RuntimeException restricted) {
            Log.w("PAL4", "Open the updated launcher from the home screen", restricted);
        }
    }
}
