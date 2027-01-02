package org.pal4.port;

import android.app.AlertDialog;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.os.SystemClock;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.content.res.ColorStateList;
import android.content.SharedPreferences;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.ViewConfiguration;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.content.pm.ApplicationInfo;
import android.os.Build;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import org.libsdl.app.SDLActivity;
import org.libsdl.app.Pal4JoystickHandler;
import org.libsdl.app.SDLSurface;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Collections;

public final class VulkanActivity extends SDLActivity {
    // This activity is exported for normal launches. Only the in-process
    // receiver can mint a one-shot capability for an isolated engine trial.
    private static final String SLOT = "org.pal4.port.INTERNAL_ENGINE_SLOT";
    private static final class Ticket {
        final String nonce, lock, proof = java.util.UUID.randomUUID().toString();
        final boolean probe;
        final java.lang.ref.WeakReference<AndroidEngineEntryActivity> receiver;
        final int receiverTask;
        final long issued = SystemClock.elapsedRealtime();
        Ticket(String nonce, String lock, boolean probe, AndroidEngineEntryActivity entry) {
            receiver = new java.lang.ref.WeakReference<>(entry);
            receiverTask = entry.getTaskId();
            this.nonce = nonce;
            this.lock = lock;
            this.probe = probe;
        }
    }
    private static Ticket pendingSlot;
    private static volatile boolean running;
    private static String shutdownFailure;
    private AndroidContentLease contentLease;
    private Ticket activeTrial;
    private boolean returnTrialTask;

    static synchronized Intent trialIntent(AndroidEngineEntryActivity app, String nonce, String lockSha256,
                                           boolean probeOnly) throws IOException {
        if (!BuildConfig.MOD_MANAGER || nonce == null || !nonce.matches("[0-9a-f]{32}")
                || lockSha256 == null || !lockSha256.matches("[0-9a-f]{64}"))
            throw new IOException("引擎试运行凭据无效");
        if (shutdownFailure != null) throw new IOException("上次引擎资源释放失败，请重启应用");
        if (running || (pendingSlot != null && SystemClock.elapsedRealtime() - pendingSlot.issued < 30000))
            throw new IOException("请先结束当前引擎会话");
        File base = new File(app.getFilesDir().getCanonicalFile(), "mods/trial/" + nonce);
        if (!base.isDirectory() || !base.equals(base.getCanonicalFile()) ||
                Files.exists(new File(base, "health.json").toPath(), java.nio.file.LinkOption.NOFOLLOW_LINKS))
            throw new IOException("引擎试运行快照不存在或已使用");
        Ticket ticket = new Ticket(nonce, lockSha256, probeOnly, app);
        Intent intent = new Intent(app, VulkanActivity.class).setAction(SLOT)
            .putExtra(SLOT, ticket.proof).putExtra(SLOT + ".nonce", nonce)
            .putExtra(SLOT + ".lock", lockSha256).putExtra(SLOT + ".probe", probeOnly);
        pendingSlot = ticket;
        return intent;
    }

    private static synchronized Ticket consumeTicket(Intent intent) throws IOException {
        running = true;
        if (!SLOT.equals(intent.getAction()) && !intent.hasExtra(SLOT)) return null;
        Ticket ticket = pendingSlot;
        if (ticket == null || !SLOT.equals(intent.getAction()) ||
                !ticket.proof.equals(intent.getStringExtra(SLOT)) ||
                !ticket.nonce.equals(intent.getStringExtra(SLOT + ".nonce")) ||
                !ticket.lock.equals(intent.getStringExtra(SLOT + ".lock")) ||
                ticket.probe != intent.getBooleanExtra(SLOT + ".probe", !ticket.probe))
            throw new IOException("引擎试运行凭据已失效");
        pendingSlot = null;
        return ticket;
    }

    static synchronized void cancelTrial(AndroidEngineEntryActivity receiver, String nonce) {
        if (pendingSlot != null && pendingSlot.receiver.get() == receiver && pendingSlot.nonce.equals(nonce))
            pendingSlot = null;
    }

    private void prepareTrial(Ticket ticket) throws IOException, ErrnoException {
        if (SystemClock.elapsedRealtime() - ticket.issued >= 30000)
            throw new IOException("引擎试运行凭据已失效");
        ArrayList<String> args = new ArrayList<>();
        Collections.addAll(args, "--android-engine-slot", ticket.nonce, ticket.lock, ticket.probe ? "probe" : "play");
        if (!ticket.probe) {
            File root = new File(getFilesDir().getCanonicalFile(), "mods/trial/" + ticket.nonce);
            boolean standalone = independentWorld(new File(root, "lock.json"));
            stageShaders();
            allowMenu = !standalone;
            if (!standalone) {
                // Resolve only this APK's own selected game assets. Do not
                // create, load or redirect a normal save beside gamedata.
                File data = new File(GameDataDirectory.root(this, null), "gamedata");
                if (!data.isDirectory() || !data.canRead())
                    throw new IOException("当前引擎尚未安装本地游戏资源");
                Collections.addAll(args, "--data", data.getAbsolutePath(), "--background-save",
                    "--feedback-version", BuildConfig.VERSION_NAME);
                SceneSamples.appendArguments(args, AndroidGameSettings.sceneSamples(this), SceneSamples.UNKNOWN);
            }
        }
        nativeArguments = args.toArray(new String[0]);
    }

    @Override protected void onDestroy() {
        boolean exited = false;
        try {
            super.onDestroy();
            exited = true;
        } finally {
            IOException leaseError = null;
            try {
                if (contentLease != null) contentLease.close();
            } catch (IOException e) {
                leaseError = e;
                Log.w("PAL4", "MOD lease release failed", e);
            } finally {
                contentLease = null;
                synchronized (VulkanActivity.class) {
                    if (!exited || leaseError != null) shutdownFailure = "SDL shutdown failed";
                    running = false;
                }
                // Only a foreground user finish may restore the original
                // receiver task. HOME/background destruction never raises UI.
                if (activeTrial != null) {
                    Ticket ticket = activeTrial;
                    activeTrial = null;
                    AndroidEngineEntryActivity entry = ticket.receiver.get();
                    if (entry != null) {
                        entry.trialClosed(ticket.receiverTask, returnTrialTask, exited && leaseError == null);
                    } else {
                        // The receiving Activity was collected while its separate game task
                        // stayed alive. Only now may the imported, uncommitted copy be removed.
                        Context context = getApplicationContext();
                        new Thread(() -> {
                            try { EngineSnapshotReader.release(context, ticket.nonce); }
                            catch (IOException e) { Log.w("PAL4Mods", "trial cleanup failed", e); }
                        }, "engine-cleanup").start();
                    }
                }
            }
        }
    }
    // JNI (I)V. Cache the supported sample bits, never the temporary launch choice.
    public void reportSceneSampleMaskFromNative(int mask) {
        AndroidGameSettings.reportSceneSampleMask(this, mask);
    }

    private static native void nativeFeedbackTextResult(long token, byte[] text);
    public void editFeedbackTextFromNative(long token, int field, byte[] initial) {
        FeedbackTextDialog.show(this, field, new String(initial, StandardCharsets.UTF_8),
                text -> nativeFeedbackTextResult(token, text == null ? null : text.getBytes(StandardCharsets.UTF_8)));
    }

    public String feedbackDeviceIdFromNative() { return GameFeedbackUpload.deviceId(this); }
    public String uploadGameFeedbackFromNative(byte[] body) { return GameFeedbackUpload.upload(body); }
    private static final int HOLD_BUTTON_SIZE_DP = 64;
    private static final String[] SHADERS = {
        "atomic_basic.vert.spv", "atomic_basic.frag.spv", "combat_oldtv.frag.spv",
        "scene_invert.frag.spv", "scene_blur.frag.spv"
    };
    private String[] nativeArguments = {};
    private String startupError;
    private MovieHoldButton movieHoldButton;
    private StoryHoldButton storyHoldButton;
    private DebugMenu debugMenu;
    private AlertDialog returnToTitleDialog;
    private static native void nativeRequestReturnToTitle();
    private boolean allowMenu, feedbackVisible, librariesLoaded;
    private static final String STORY_AUTO_ADVANCE = "story_auto_advance";
    private static final String STORY_AUTO_SPEED = "story_auto_speed";
    private static native void nativeSetMobileUi(boolean enabled);
    private static native void nativeSetForceVirtualPad(boolean enabled);
    private static native void nativeEnableCustomPad(boolean enabled);
    private static native void nativeVirtualAction(int generation, String action, boolean down);
    private VirtualPadLayout padLayout;
    private VirtualPadOverlay customPad;

    public void presentVirtualPad(int page, int generation, boolean jump, int hint) {
        runOnUiThread(() -> {
            if (isFinishing() || isDestroyed() || padLayout == null || !padLayout.enabled()) return;
            if (customPad == null) customPad = new VirtualPadOverlay(this, padLayout, (token, action, down) -> {
                if ("f8".equals(action)) {
                    if (down) VirtualPadScreenshot.capture(this, getNativeSurface());
                } else nativeVirtualAction(token, action, down);
            });
            customPad.show(page, generation, jump, hint);
            syncMovieSkipVisibility();
        });
    }
    private static native void nativeRequestBackgroundSave();
    private static native void nativeSetRenderSettings(int fpsLimit, int anisotropy, int distance, int scale);

    public boolean saveLauncherLanguage(String code) {
        return getSharedPreferences("pal4_launcher", MODE_PRIVATE).edit()
            .putString("language_code", code).commit();
    }

    public boolean saveForceVirtualPad(boolean enabled) {
        return AndroidGameSettings.displaySettings(this).edit()
            .putBoolean(AndroidGameSettings.FORCE_VIRTUAL_PAD, enabled).commit();
    }

    // Called on the SDL thread when applying the shared in-game display page.
    // Keep the active Surface and samplers unchanged until the next launch.
    public boolean saveRenderSettings(int fps, int anisotropy, int distance, int scale) {
        return AndroidGameSettings.displaySettings(this).edit()
            .putInt(AndroidGameSettings.FPS_LIMIT, RenderSettings.fpsLimit(fps))
            .putInt(AndroidGameSettings.ANISOTROPY, RenderSettings.anisotropy(anisotropy))
            .putInt(AndroidGameSettings.RENDER_DISTANCE, RenderSettings.renderDistance(distance))
            .putInt(AndroidGameSettings.RENDER_SCALE_PERCENT, RenderSettings.renderScalePercent(scale))
            .commit();
    }
    private int frameRateLimit;
    private static native void nativeSurfaceSize(int width, int height);

    @Override
    protected SDLSurface createSDLSurface(android.content.Context context) {
        nativeSurfaceSize(0, 0);
        return new SDLSurface(context) {
            @Override
            public void surfaceCreated(android.view.SurfaceHolder holder) {
                super.surfaceCreated(holder);
                // A display hint, not the actual limit. Reapply on surface recreation.
                if (Build.VERSION.SDK_INT >= 30 && frameRateLimit > 0) {
                    try {
                        holder.getSurface().setFrameRate(frameRateLimit, android.view.Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
                    } catch (IllegalArgumentException | IllegalStateException error) {
                        Log.w("PAL4", "Display rejected refresh-rate hint", error);
                    }
                }
            }

            @Override
            protected void onSizeChanged(int w, int h, int oldW, int oldH) {
                super.onSizeChanged(w, h, oldW, oldH);
                nativeSurfaceSize(w, h);
            }

            @Override
            public boolean onTouch(View view, MotionEvent event) {
                // SDL normalizes MotionEvent using the last buffer size. During
                // immersive/inset changes that buffer can lag behind the view.
                if (getWidth() <= 0 || getHeight() <= 0) return true;
                mWidth = getWidth();
                mHeight = getHeight();
                return super.onTouch(view, event);
            }
        };
    }
    static native void nativeCombatTilt(long session, int direction);
    private CombatTiltSensor combatTilt;
    private long combatTiltSession;

    // The game thread sends transitions only. Sensor callbacks and registration
    // share the UI thread, including pause/focus-loss cancellation.
    public void updateCombatTiltFromNative(long session) {
        runOnUiThread(() -> {
            combatTiltSession = session;
            syncCombatTilt();
        });
    }

    private void syncCombatTilt() {
        if (combatTilt != null) combatTilt.select(movieActivityResumed && hasWindowFocus()
            && !isFinishing() && !isDestroyed() ? combatTiltSession : 0);
    }

    private static native void nativeSetStoryAutoAdvance(boolean enabled);
    private static native void nativeSetStoryAutoSpeed(boolean enabled);
    private static final String DEBUG_EXPANDED = "debug.expanded";
    private static final String DEBUG_LOCKED = "debug.locked";
    private static final String DEBUG_NO_CHASE = "debug.no_chase", DEBUG_LETHAL = "debug.lethal";
    private boolean noChase, oneHit;
    private boolean debugExpanded, healthLocked, restoreLock, hideDebugArrow;
    private static native void nativeDebugAction(int action);
    private static native void nativeBackpackTap(long token, int action);
    private long backpackToken;
    private int backpackState;

    public void updateBackpackFromNative(long token, int state) {
        runOnUiThread(() -> {
            if (!BuildConfig.MOD_MANAGER || !allowMenu || isFinishing() || isDestroyed()) return;
            backpackToken = token;
            backpackState = state;
            if (debugMenu != null) debugMenu.updateBackpack();
        });
    }
    private long displayedStorySpeedToken;
    private static native void nativeSetStorySpeedHeld(long token, boolean held);
    private long displayedMovieId;
    private boolean movieActivityResumed;
    private FrameRateOverlay fpsView;
    // RmlUi provides viewport fractions, not Android density-independent pixels.
    private float hudWidth, hudHeight;

    public void reserveHudCornerFromNative(float width, float height) {
        runOnUiThread(() -> {
            hudWidth = width;
            hudHeight = height;
            positionFps();
        });
    }

    private void positionFps() {
        if (fpsView != null && fpsView.getParent() instanceof View) {
            View parent = (View) fpsView.getParent();
            float right = hudWidth * parent.getWidth() + dp(6);
            fpsView.setTranslationX(hudWidth > 0 ? Math.max(0, right - fpsView.getLeft()) : 0);
        }
        if (debugMenu != null) debugMenu.position();
    }

    private boolean showFps, showGraph;
    private boolean fpsSampling;
    private static native int nativePresentedFrameCount();
    private final Runnable sampleFps = new Runnable() {
        @Override public void run() {
            if (!fpsSampling || fpsView == null) return;
            fpsView.sample(nativePresentedFrameCount(), SystemClock.elapsedRealtime());
            fpsView.postDelayed(this, FrameRateHistory.SAMPLE_MS);
        }
    };
    private static native void nativeRequestMovieSkip(long movieId);
    private static final int LEGACY_IMMERSIVE_FLAGS =
        View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN |
        View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN |
        View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY;
    private final Runnable reapplyImmersive = this::applyImmersive;

    // This only chooses the startup assets. The native host must reproduce
    // the lock from signed packages before any independent world can run.
    private boolean standaloneWorld() throws IOException {
        if (!BuildConfig.MOD_MANAGER || getIntent().getBooleanExtra("skipModsOnce", false)) return false;
        return independentWorld(new File(getFilesDir().getCanonicalFile(), "mods/live/lock.json"));
    }

    private static boolean independentWorld(File lock) throws IOException {
        if (!lock.isFile() || lock.length() > (4 << 20) || !lock.equals(lock.getCanonicalFile()))
            throw new IOException("Missing or invalid prepared MOD lock");
        try {
            JSONObject plan = new JSONObject(new String(Files.readAllBytes(lock.toPath()), StandardCharsets.UTF_8));
            return !"pal4.base".equals(plan.getString("base"))
                && (plan.getJSONObject("providers").has("world.grid") || plan.getJSONObject("resources").has("world/grid"));
        } catch (JSONException error) {
            throw new IOException("Invalid MOD launch selection", error);
        }
    }

    private void prepareLaunch() {
        try {
            // Claim the ticket before any fallible preparation. Even an expired
            // or failed trial must notify its own receiver after shutdown.
            activeTrial = consumeTicket(getIntent());
            // Hold until SDL/native shutdown, even while paused/backgrounded.
            // Non-MOD launches and the normal application never take this lease.
            if(BuildConfig.MOD_MANAGER && !getIntent().getBooleanExtra("skipModsOnce",false) &&
               new File(getFilesDir(),"mods/live").isDirectory())contentLease=AndroidContentLease.player(this);
            if (activeTrial != null) {
                prepareTrial(activeTrial);
                return;
            }
            AndroidCrashReporter.markGameStart(this);
            final boolean standalone = standaloneWorld();
            final File gameData = standalone ? null : GameDataDirectory.open(this, getIntent().getStringExtra("storage"));
            stageShaders();
            final ArrayList<String> args = new ArrayList<>();
            final String parity = (getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0
                ? getIntent().getStringExtra("parity_case") : null;
            if (standalone) {
                // No original game path, load slot, parity route or automatic
                // background save is valid for a guest-defined world.
                allowMenu = false;
            } else if (BuildConfig.MOD_MANAGER && "org.pal4.port.vkmods.library".equals(getPackageName())
                    && "controller_route".equals(getIntent().getStringExtra("parity_case"))) {
                // Dedicated lab flavor only. Both deployment and unique private
                // per-run input must be present; intent cannot supply paths or switches.
                final String runId = getIntent().getStringExtra("route_run");
                final File external = getExternalFilesDir(null);
                if (external == null || runId == null || !runId.matches("[0-9a-f]{32}"))
                    throw new IOException("invalid controller replay");
                final File deployment = new File(external,"pal4-replay-marker.json");
                if (!deployment.isFile() || deployment.length()>65536) throw new IOException("missing lab identity");
                final JSONObject lab;
                try {
                    lab = new JSONObject(new String(Files.readAllBytes(deployment.toPath()), StandardCharsets.UTF_8));
                } catch (JSONException error) {
                    throw new IOException("invalid controller lab identity", error);
                }
                final File inputRoot = new File(getFilesDir().getCanonicalFile(),"vk-routes/"+runId);
                final File marker = new File(inputRoot,"pad.input");
                final File slot = new File(inputRoot,"save/0.dat");
                if (lab.optInt("schema")!=1 || !getPackageName().equals(lab.optString("package")) ||
                        lab.optString("avd").isEmpty() || !marker.getCanonicalFile().equals(marker) ||
                        !slot.getCanonicalFile().equals(slot) || !slot.isFile() || !marker.isFile() ||
                        marker.length()!=39 || !("pad-v1:"+runId).equals(new String(
                             Files.readAllBytes(marker.toPath()), StandardCharsets.US_ASCII)) ||
                        Files.exists(new File(inputRoot,"logs").toPath(), java.nio.file.LinkOption.NOFOLLOW_LINKS))
                    throw new IOException("controller replay not staged or already used");
                allowMenu=false;
                Collections.addAll(args,"--data",gameData.getAbsolutePath(),"--save-root",inputRoot.getAbsolutePath(),
                    "--logs",new File(inputRoot,"logs").getAbsolutePath(),"--hidden","--width","800","--height","600",
                    "--load-slot","0","--audio-backend","null","--test-seconds","75");
            } else if ("story_new_game".equals(parity) && BuildConfig.MOD_MANAGER
                    && "org.pal4.port.vkmods.library".equals(getPackageName())) {
                // Debug-only lab replay: no intent-supplied paths or switches.
                // The fresh per-run root must contain only the two route inputs
                // and a matching one-use marker; no existing saves are accepted.
                final String run = getIntent().getStringExtra("route_run");
                final File external = getExternalFilesDir(null);
                if (external == null || run == null || !run.matches("[0-9a-f]{32}"))
                    throw new IOException("invalid new-game replay id");
                final File labFile = new File(external, "pal4-replay-marker.json");
                if (!labFile.isFile() || labFile.length() > 65536)
                    throw new IOException("missing lab identity");
                try {
                    final JSONObject lab = new JSONObject(new String(Files.readAllBytes(labFile.toPath()), StandardCharsets.UTF_8));
                    if (lab.optInt("schema") != 1 || !getPackageName().equals(lab.optString("package")) || lab.optString("avd").isEmpty())
                        throw new IOException("invalid lab identity");
                } catch (JSONException error) { throw new IOException("invalid lab identity", error); }
                final File replay = new File(getFilesDir().getCanonicalFile(), "vk-story-new/" + run);
                final File marker = new File(replay, "story.input");
                final File inputs = new File(replay, "inputs.txt");
                final File waypoints = new File(replay, "waypoints.txt");
                final String[] entries = replay.list();
                if (entries == null || entries.length != 3 || marker.length() != 41 ||
                    !replay.getCanonicalFile().equals(replay) || !marker.getCanonicalFile().equals(marker) ||
                    !inputs.getCanonicalFile().equals(inputs) || !waypoints.getCanonicalFile().equals(waypoints) ||
                    !marker.isFile() || !inputs.isFile() || !waypoints.isFile() ||
                    inputs.length() > 262144 || waypoints.length() > 262144 ||
                    !("story-v1:" + run).equals(new String(Files.readAllBytes(marker.toPath()), StandardCharsets.US_ASCII)) ||
                    new File(replay, "save").exists() || new File(replay, "logs").exists())
                    throw new IOException("new-game replay missing or already used");
                allowMenu = false;
                Collections.addAll(args, "--data", gameData.getAbsolutePath(), "--save-root", replay.getAbsolutePath(),
                    "--logs", new File(replay, "logs").getAbsolutePath(), "--hidden", "--width", "800", "--height", "600",
                    "--test-title-new-game", "--test-quiz-input", "--route", inputs.getAbsolutePath(),
                    "--route-waypoints", waypoints.getAbsolutePath(), "--test-route-camera-relative", "--skip-movies",
                    "--test-story-speed-10x", "--test-stop-story", "10300", "--test-export-slot", "99",
                    "--test-game-seed", "362668717", "--no-shadows", "--audio-backend", "null", "--test-seconds", "600");
            } else if ("story_relay".equals(parity) && BuildConfig.MOD_MANAGER
                    && "org.pal4.port.vkmods.library".equals(getPackageName())) {
                // A new private run can continue only a native story_new_game export.
                // Never accept paths, a substitute DAT or caller-provided engine options.
                final String run = getIntent().getStringExtra("route_run");
                final File external = getExternalFilesDir(null);
                if (external == null || run == null || !run.matches("[0-9a-f]{32}"))
                    throw new IOException("invalid story relay id");
                final File labFile = new File(external, "pal4-replay-marker.json");
                if (!labFile.isFile() || labFile.length() > 65536)
                    throw new IOException("missing relay lab identity");
                try {
                    final JSONObject lab = new JSONObject(new String(Files.readAllBytes(labFile.toPath()), StandardCharsets.UTF_8));
                    if (lab.optInt("schema") != 1 || !getPackageName().equals(lab.optString("package"))
                            || !"vklibrary".equals(lab.optString("avd")))
                        throw new IOException("invalid relay lab identity");
                } catch (JSONException error) { throw new IOException("invalid relay lab identity", error); }
                final File root = getFilesDir().getCanonicalFile();
                final File replay = new File(root, "vk-story-relay/" + run);
                final String[] names = {"relay.input", "inputs.txt", "waypoints.txt", "m01_exit.txt",
                    "m01_tomb.txt", "q01_house.txt", "q01_tree_n02.txt", "q01_tree_q01.txt",
                    "taiping_m02_1.txt", "taiping_m02_3.txt"};
                final String[] entries = replay.list();
                if (!replay.getCanonicalFile().equals(replay) || entries == null || entries.length != names.length)
                    throw new IOException("missing or reused story relay");
                for (String name : names) {
                    final File input = new File(replay, name);
                    if (!input.getCanonicalFile().equals(input) || !input.isFile() || input.length() > 262144)
                        throw new IOException("invalid relay fixture");
                }
                final String token = new String(Files.readAllBytes(new File(replay,"relay.input").toPath()), StandardCharsets.US_ASCII);
                if (!token.matches("relay-v1:" + run + ":[0-9a-f]{32}"))
                    throw new IOException("invalid relay marker");
                final String prev = token.substring(token.lastIndexOf(':') + 1);
                final File prior = new File(root, "vk-story-new/" + prev);
                final File origin = new File(prior, "story.input");
                final File export = new File(prior, "save/99.dat");
                if (!origin.getCanonicalFile().equals(origin) || !origin.isFile() || origin.length()!=41 ||
                    !("story-v1:" + prev).equals(new String(Files.readAllBytes(origin.toPath()), StandardCharsets.US_ASCII))
                    || !export.getCanonicalFile().equals(export) || !export.isFile()
                    || export.length()<100 || export.length()>67108864)
                    throw new IOException("missing native new-game export");
                final File save = new File(replay, "save");
                if (!save.mkdir()) throw new IOException("reused story relay");
                Files.copy(export.toPath(), new File(save,"0.dat").toPath());
                allowMenu = false;
                Collections.addAll(args, "--data", gameData.getAbsolutePath(), "--save-root", replay.getAbsolutePath(),
                    "--logs", new File(replay, "logs").getAbsolutePath(), "--hidden", "--width", "800", "--height", "600",
                    "--load-slot", "0", "--route", new File(replay,"inputs.txt").getAbsolutePath(),
                    "--route-waypoints", new File(replay,"waypoints.txt").getAbsolutePath(), "--test-route-camera-relative",
                    "--test-combat-inputs", "--test-combat-policy", "m01-first", "--test-chapter-story",
                    "--test-departure-waypoints", replay.getAbsolutePath(), "--test-taiping-waypoints", replay.getAbsolutePath(),
                    "--test-story-speed-10x", "--test-stop-story", "20300", "--test-export-slot", "99",
                    "--test-game-seed", "362668717", "--test-combat-seed", "362668717",
                    "--no-shadows", "--audio-backend", "null", "--test-seconds", "3600");
            } else if ("battle_route".equals(parity) && BuildConfig.MOD_MANAGER) {
                // Signed active profile and real SDL/Vulkan player. Instrumentation
                // prepares a private input route; never accept paths or arbitrary
                // engine switches from an intent. Not available in public builds.
                final String run = getIntent().getStringExtra("route_run");
                final int combatSeed = getIntent().getIntExtra("route_combat_seed", 1);
                if (combatSeed < 1 || combatSeed > 65535)
                    throw new IllegalArgumentException("invalid private combat seed");
                if (run == null || !run.matches("[0-9a-f]{32}"))
                    throw new IllegalArgumentException("invalid replay id");
                final File replay = new File(getFilesDir(), "vk-routes/" + run);
                if (!new File(replay, "save/0.dat").isFile() || !new File(replay, "inputs.txt").isFile()
                        || !new File(replay, "waypoints.txt").isFile() || new File(replay, "logs").exists())
                    throw new IOException("missing or already used replay input");
                allowMenu = false;
                Collections.addAll(args, "--data", gameData.getAbsolutePath(), "--save-root", replay.getAbsolutePath(),
                    "--logs", new File(replay, "logs").getAbsolutePath(), "--hidden", "--width", "800", "--height", "450",
                    "--load-slot", "0", "--test-game-seed", "1", "--test-loaded-story", "10600",
                    "--route", new File(replay, "inputs.txt").getAbsolutePath(),
                    "--route-waypoints", new File(replay, "waypoints.txt").getAbsolutePath(),
                    "--test-route-camera-relative", "--test-combat-inputs", "--test-combat-seed", Integer.toString(combatSeed),
                    "--test-combat-normal", "--test-combat-input-interval", "3", "--audio-backend", "null",
                    "--test-seconds", "300");
                if (getIntent().getBooleanExtra("route_trace_only", false))
                    args.add("--test-combat-trace-only");
                final int actor = getIntent().getIntExtra("route_stunt_actor", 0);
                final int skill = getIntent().getIntExtra("route_stunt_record", 0);
                final int casts = getIntent().getIntExtra("route_stunt_casts", 1);
                if (casts < 1 || casts > 8 || (casts > 1 && actor == 0))
                    throw new IllegalArgumentException("invalid private stunt count");
                if (actor != 0 || skill != 0) {
                    if (actor < 1 || actor > 65535 || skill < 1 || skill > 65535
                            || getIntent().getBooleanExtra("route_pointer_attack", false)
                            || getIntent().getBooleanExtra("route_magic_first", false))
                        throw new IllegalArgumentException("invalid private stunt inputs");
                    Collections.addAll(args, "--test-combat-first-command", "4",
                        "--test-combat-stunt-actor", Integer.toString(actor),
                        "--test-combat-stunt-record", Integer.toString(skill));
                    if (casts > 1) Collections.addAll(args, "--test-combat-stunt-casts", Integer.toString(casts));
                }
                if (getIntent().getBooleanExtra("route_magic_first", false)) {
                    if (getIntent().getBooleanExtra("route_pointer_attack", false))
                        throw new IllegalArgumentException("conflicting test inputs");
                    Collections.addAll(args, "--test-combat-first-command", "3");
                }
                if (getIntent().getBooleanExtra("route_pointer_attack", false))
                    args.add("--test-combat-pointer");
            } else if ("cave_memory".equals(parity)) {
                final File fixture = new File(getFilesDir(), "vk-cave-memory");
                Collections.addAll(args, "--data", gameData.getAbsolutePath(), "--save-root", fixture.getAbsolutePath(),
                    "--logs", new File(fixture, "logs").getAbsolutePath(), "--hidden", "--width", "800", "--height", "600",
                    "--load-slot", "0", "--test-loaded-story", "10600", "--test-position", "440.653", "-50.54", "-780.273",
                    "--test-position-scene", "M01/1", "--route", new File(fixture, "inputs.txt").getAbsolutePath(),
                    "--route-waypoints", new File(fixture, "waypoints.txt").getAbsolutePath(), "--test-route-camera-relative",
                    "--test-stop-story", "10602", "--test-target-scene", "M01/1",
                    // Emulated presentations and real dialogue confirmations can
                    // exceed two minutes. Keep the same scene and story guards.
                    "--audio-backend", "null", "--no-shadows", "--test-seconds", "900");
            } else if ("title".equals(parity) || "load".equals(parity)) {
                final File parityRoot = new File(getFilesDir(), "vk-parity");
                final File parityData = new File(gameData.getParentFile(), "vk-parity/gamedata");
                final File saveRoot = new File(parityRoot, "saves");
                final File logs = new File(new File(parityRoot, parity), "logs");
                final File ui = new File(getFilesDir(), "ui/rmlui");
                Collections.addAll(args, "--data", parityData.getAbsolutePath(), "--save-root", saveRoot.getAbsolutePath(),
                    "--logs", logs.getAbsolutePath(), "--rmlui-data", ui.getAbsolutePath(),
                    "--hidden", "--width", "800", "--height", "600", "--no-shadows",
                    "--audio-backend", "null", "--test-seconds", "load".equals(parity) ? "28" : "8");
                if ("load".equals(parity)) Collections.addAll(args, "--test-title-load", "M01/1");
            } else {
                allowMenu = true;
                final boolean feedbackTest = "feedback".equals(parity);
                final int trialSlot = BuildConfig.MOD_MANAGER ? getIntent().getIntExtra("modTrial", -1) : -1;
                final boolean trial = trialSlot >= 0 && trialSlot <= 99;
                final String trialNonce=trial ? getIntent().getStringExtra("modTrialNonce") : null;
                // Legacy 106/107 preview only; signed author trials use normal game policy.
                if (trial && trialNonce==null) Os.setenv("PAL4_MOD_PREVIEW_NATIVE_CAMERA", "1", true);
                else Os.unsetenv("PAL4_MOD_PREVIEW_NATIVE_CAMERA");
                if(trialNonce!=null && !trialNonce.matches("[0-9a-f]{32}"))throw new IllegalArgumentException("invalid trial branch");
                final File saveRoot = trial ? new File(getFilesDir(), trialNonce==null ? "mods/play" : "mods/play/trial/"+trialNonce)
                    : feedbackTest ? new File(gameData.getParentFile(), "vk-feedback") : gameData.getParentFile();
                Collections.addAll(args, "--data", gameData.getAbsolutePath(), "--save-root", saveRoot.getAbsolutePath(),
                    "--logs", new File(getFilesDir(), "vulkan-logs").getAbsolutePath());
                if (feedbackTest) Collections.addAll(args, "--test-live-teleport");
                else args.add("--background-save");
                if (trial) {
                    Collections.addAll(args, "--load-slot", Integer.toString(trialSlot));
                } else if (getIntent().getBooleanExtra("continueBackground", false)) {
                    args.add("--continue-background");
                } else {
                    final int slot = getIntent().getIntExtra("loadSlot", -1);
                    if (slot >= 0 && slot <= 99) Collections.addAll(args, "--load-slot", Integer.toString(slot));
                }
                SceneSamples.appendArguments(args, AndroidGameSettings.sceneSamples(this),
                    getIntent().getIntExtra("sceneSamples", SceneSamples.UNKNOWN));
            }
            Collections.addAll(args, "--feedback-version", BuildConfig.VERSION_NAME);
            String language = getSharedPreferences("pal4_launcher", MODE_PRIVATE)
                .getString("language_code", "");
            if (language != null && !language.isEmpty()) Collections.addAll(args, "--lang", language);
            if (BuildConfig.MOD_MANAGER && getIntent().getBooleanExtra("skipModsOnce", false)) {
                args.add("--android-skip-mods-once");
            }
            nativeArguments = args.toArray(new String[0]);
        } catch (RuntimeException | IOException | ErrnoException error) {
            Log.e("PAL4", "Vulkan startup preparation failed", error);
            startupError = error.toString();
        }
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        prepareLaunch();
        Pal4JoystickHandler.install();
        super.onCreate(savedInstanceState);
        if (savedInstanceState != null) {
            debugExpanded = savedInstanceState.getBoolean(DEBUG_EXPANDED);
            restoreLock = savedInstanceState.getBoolean(DEBUG_LOCKED);
            noChase = savedInstanceState.getBoolean(DEBUG_NO_CHASE);
            oneHit = savedInstanceState.getBoolean(DEBUG_LETHAL);
        }
        scheduleImmersive();
    }

    @Override
    protected void onSaveInstanceState(Bundle state) {
        state.putBoolean(DEBUG_EXPANDED, debugExpanded);
        state.putBoolean(DEBUG_LOCKED, healthLocked || restoreLock);
        state.putBoolean(DEBUG_NO_CHASE, noChase);
        state.putBoolean(DEBUG_LETHAL, oneHit);
        super.onSaveInstanceState(state);
    }

    @Override
    protected void onResume() {
        super.onResume();
        movieActivityResumed = true;
        syncCombatTilt();
        showFps = AndroidGameSettings.showFps(this);
        showGraph = AndroidGameSettings.displaySettings(this)
            .getBoolean(AndroidGameSettings.SHOW_FPS_GRAPH, false);
        if (allowMenu && librariesLoaded && !isFinishing()) {
            if (debugMenu == null) {
                debugMenu = new DebugMenu();
                addContentView(debugMenu, new FrameLayout.LayoutParams(-1, -1));
                debugMenu.requestApplyInsets();
            }
            hideDebugArrow = AndroidGameSettings.hideDebugArrow(this);
            if (hideDebugArrow) debugExpanded = false;
            debugMenu.setDebugEnabled(AndroidGameSettings.debugMenuEnabled(this));
        }
        syncMovieSkipVisibility();
        syncFpsVisibility();
        scheduleImmersive();
    }

    @Override
    protected void onPause() {
        returnTrialTask = activeTrial != null && movieActivityResumed && isFinishing();
        // Signal the game thread before SDL can suspend it; never serialize on the UI thread.
        if (allowMenu && librariesLoaded && !isFinishing()) nativeRequestBackgroundSave();
        movieActivityResumed = false;
        syncCombatTilt();
        if (returnToTitleDialog != null) returnToTitleDialog.dismiss();
        syncMovieSkipVisibility();
        syncFpsVisibility();
        super.onPause();
    }

    private void syncFpsVisibility() {
        final boolean visible = (showFps || showGraph) && librariesLoaded && startupError == null &&
            movieActivityResumed && hasWindowFocus() && !isFinishing();
        if (fpsView != null) fpsView.configure(showFps, showGraph);
        if (visible == fpsSampling) return;
        fpsSampling = visible;
        if (!visible) {
            fpsView.removeCallbacks(sampleFps);
            fpsView.setVisibility(View.GONE);
            positionFps();
            return;
        }
        if (fpsView == null) {
            fpsView = new FrameRateOverlay(this);
            fpsView.addOnLayoutChangeListener((v,l,t,r,b,ol,ot,or,ob) -> positionFps());
            fpsView.configure(showFps, showGraph);
            final FrameLayout.LayoutParams lp =
                new FrameLayout.LayoutParams(-2, -2, Gravity.TOP | Gravity.LEFT);
            lp.setMargins(dp(12), dp(12), 0, 0);
            addContentView(fpsView, lp);
            if (debugMenu != null) debugMenu.bringToFront();
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
                fpsView.setOnApplyWindowInsetsListener((view, insets) -> {
                    final android.view.DisplayCutout cutout = insets.getDisplayCutout();
                    final int left = dp(12) + (cutout == null ? 0 : cutout.getSafeInsetLeft());
                    final int top = dp(12) + (cutout == null ? 0 : cutout.getSafeInsetTop());
                    if (lp.leftMargin != left || lp.topMargin != top) {
                        lp.leftMargin = left;
                        lp.topMargin = top;
                        view.setLayoutParams(lp);
                    }
                    return insets;
                });
                fpsView.requestApplyInsets();
            }
        }
        fpsView.reset(nativePresentedFrameCount(), SystemClock.elapsedRealtime());
        fpsView.setVisibility(View.VISIBLE);
        positionFps();
        fpsView.postDelayed(sampleFps, FrameRateHistory.SAMPLE_MS);
    }

    // Called by the SDL thread only when a movie starts, changes or finishes.
    public void updateMovieSkipButtonFromNative(long movieId) {
        runOnUiThread(() -> {
            if (isFinishing() || isDestroyed()) return;
            if (movieId != displayedMovieId && movieHoldButton != null) movieHoldButton.resetForMovie();
            displayedMovieId = movieId;
            if (movieId != 0 && movieHoldButton == null) {
                movieHoldButton = new MovieHoldButton();
                final FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(dp(HOLD_BUTTON_SIZE_DP), dp(HOLD_BUTTON_SIZE_DP),
                    Gravity.TOP | Gravity.RIGHT);
                lp.topMargin = dp(14);
                lp.rightMargin = dp(16);
                addContentView(movieHoldButton, lp);
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
                    movieHoldButton.setOnApplyWindowInsetsListener((view, insets) -> {
                        final android.view.DisplayCutout cutout = insets.getDisplayCutout();
                        lp.topMargin = dp(14) + (cutout == null ? 0 : cutout.getSafeInsetTop());
                        lp.rightMargin = dp(16) + (cutout == null ? 0 : cutout.getSafeInsetRight());
                        view.setLayoutParams(lp);
                        return insets;
                    });
                    movieHoldButton.requestApplyInsets();
                }
            }
            syncMovieSkipVisibility();
        });
    }

    private int dp(float value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    public void setFeedbackVisibleFromNative(boolean visible) {
        runOnUiThread(() -> {
            if (isFinishing() || isDestroyed()) return;
            feedbackVisible = visible;
            syncMovieSkipVisibility();
        });
    }

    private void syncMovieSkipVisibility() {
        if (customPad != null) customPad.setActive(movieActivityResumed && hasWindowFocus() &&
            !isFinishing() && !feedbackVisible && displayedMovieId == 0);
        if (debugMenu != null) {
            boolean visible = movieActivityResumed && hasWindowFocus() && !isFinishing() && !feedbackVisible && displayedMovieId == 0;
            if (visible && restoreLock) {
                restoreLock = false;
                debugMenu.lockHealth(true);
            }
            debugMenu.setVisibility(visible && !hideDebugArrow ? View.VISIBLE : View.GONE);
        }
        syncStorySpeedVisibility();
        if (movieHoldButton == null) return;
        final boolean visible = displayedMovieId != 0 && movieActivityResumed && hasWindowFocus() && !feedbackVisible;
        if (!visible) movieHoldButton.cancelHold();
        movieHoldButton.setVisibility(visible ? View.VISIBLE : View.GONE);
    }

    // This full-screen container is not clickable. Only its arrow and panel own touches.
    private final class DebugMenu extends FrameLayout {
        private final SharedPreferences prefs = AndroidGameSettings.displaySettings(VulkanActivity.this);
        private static final String MENU_X = "menu_x", MENU_Y = "menu_y";
        private float xFraction = prefs.getFloat(MENU_X, 0f), yFraction = prefs.getFloat(MENU_Y, .35f);
        private final Arrow arrow = new Arrow();
        private final LinearLayout panel = new LinearLayout(getContext());
        private final LinearLayout stats, extra, combat;
        private final LinearLayout backpack;
        private final Button inspect, buy, closeBag;
        private final CheckBox number, curve, chase, lethal;
        private final Button lock;

        DebugMenu() {
            super(VulkanActivity.this);
            if (Build.VERSION.SDK_INT >= 28) {
                setOnApplyWindowInsetsListener((view, insets) -> {
                    android.view.DisplayCutout c = insets.getDisplayCutout();
                    if (c == null) setPadding(0, 0, 0, 0);
                    else setPadding(c.getSafeInsetLeft(), c.getSafeInsetTop(),
                        c.getSafeInsetRight(), c.getSafeInsetBottom());
                    return insets;
                });
            }
            panel.setOrientation(LinearLayout.VERTICAL);
            panel.setClickable(true); // consume gaps, too
            panel.setPadding(dp(2), dp(2), dp(2), dp(2));
            panel.setBackground(surface(0xed13232d));
            addView(panel, new LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT));
            addView(arrow, new LayoutParams(dp(32), dp(32)));
            LinearLayout shortcuts = row();
            button(shortcuts, "问题反馈").setOnClickListener(v -> {
                debugExpanded = false;
                refresh();
                nativeDebugAction(6);
            });
            button(shortcuts, "返回主界面").setOnClickListener(v -> confirmReturnToTitle());
            // Keep a way back inside the panel even if an edge gesture or
            // a cutout makes the floating handle hard to reach.
            Button collapse = button(shortcuts, "收起");
            LinearLayout.LayoutParams collapseParams = (LinearLayout.LayoutParams) collapse.getLayoutParams();
            collapseParams.width = dp(36);
            collapseParams.weight = 0;
            collapse.setOnClickListener(v -> {
                debugExpanded = false;
                refresh();
            });
            backpack = row();
            inspect = button(backpack, "扩展背包");
            buy = button(backpack, "确认购买");
            closeBag = button(backpack, "关闭背包");
            updateBackpack();
            storyOption("自动剧情推进", STORY_AUTO_ADVANCE, VulkanActivity::nativeSetStoryAutoAdvance);
            storyOption("自动10倍速", STORY_AUTO_SPEED, VulkanActivity::nativeSetStoryAutoSpeed)
                .setTooltipText("同时勾选自动剧情推进时生效");
            LinearLayout display = row();
            number = option(display, "显示帧率");
            curve = option(display, "帧率曲线");
            number.setOnCheckedChangeListener((button, value) -> {
                showFps = value;
                prefs.edit().putBoolean(AndroidGameSettings.SHOW_FPS, value).apply();
                syncFpsVisibility();
            });
            curve.setOnCheckedChangeListener((button, value) -> {
                showGraph = value;
                prefs.edit().putBoolean(AndroidGameSettings.SHOW_FPS_GRAPH, value).apply();
                syncFpsVisibility();
            });
            stats = row();
            extra = row();
            String[] labels = {"精", "气", "神"};
            for (int i = 0; i < labels.length; i++) {
                final int action = i + 1;
                Button add = button(stats, labels[i] + " +100");
                add.setContentDescription("全队" + labels[i] + "加100");
                add.setOnClickListener(v -> nativeDebugAction(action));
            }
            button(extra, "加钱 +1000").setOnClickListener(v -> nativeDebugAction(7));
            lock = button(extra, "");
            lock.setOnClickListener(v -> lockHealth(!healthLocked));
            combat = row();
            chase = option(combat, "怪物不再追击");
            lethal = option(combat, "1击毙命");
            chase.setOnCheckedChangeListener((button, value) -> {
                noChase = value;
                nativeDebugAction(value ? 8 : 9);
                refresh();
            });
            lethal.setOnCheckedChangeListener((button, value) -> {
                oneHit = value;
                nativeDebugAction(value ? 10 : 11);
                refresh();
            });
        }

        private void updateBackpack() {
            final long token = backpackToken;
            backpack.setVisibility(backpackState == 0 ? GONE : VISIBLE);
            inspect.setVisibility(backpackState == 1 ? VISIBLE : GONE);
            buy.setVisibility(backpackState == 3 ? VISIBLE : GONE);
            closeBag.setVisibility(backpackState >= 2 ? VISIBLE : GONE);
            inspect.setOnClickListener(v -> nativeBackpackTap(token, 1));
            buy.setOnClickListener(v -> nativeBackpackTap(token, 2));
            closeBag.setOnClickListener(v -> nativeBackpackTap(token, 3));
            requestLayout();
        }

        private void confirmReturnToTitle() {
            if (returnToTitleDialog != null || !hasWindowFocus() || isFinishing() || isDestroyed()) return;
            returnToTitleDialog = new AlertDialog.Builder(VulkanActivity.this)
                .setMessage("返回游戏主界面？未保存的进度将丢失。")
                .setNegativeButton("取消", null)
                .setPositiveButton("返回主界面", (dialog, which) -> {
                    if (!movieActivityResumed || isFinishing() || isDestroyed()) return;
                    debugExpanded = false;
                    refresh();
                    nativeRequestReturnToTitle();
                })
                .setOnDismissListener(dialog -> returnToTitleDialog = null)
                .show();
        }

        private CheckBox storyOption(String label, String key, java.util.function.Consumer<Boolean> apply) {
            CheckBox option = option(row(), label);
            option.setChecked(prefs.getBoolean(key, false));
            option.setOnCheckedChangeListener((button, enabled) -> {
                apply.accept(allowMenu && enabled);
                prefs.edit().putBoolean(key, enabled).apply();
            });
            return option;
        }

        private CheckBox option(LinearLayout parent, String label) {
            CheckBox option = new CheckBox(getContext());
            option.setText(label);
            option.setTextColor(0xffedf8fa);
            option.setButtonTintList(ColorStateList.valueOf(0xff8ce6cc));
            option.setSingleLine();
            option.setHorizontallyScrolling(false);
            option.setAutoSizeTextTypeUniformWithConfiguration(10, 12, 1, TypedValue.COMPLEX_UNIT_DIP);
            option.setPadding(0, 0, 0, 0);
            parent.addView(option, new LinearLayout.LayoutParams(0, LayoutParams.MATCH_PARENT, 1f));
            return option;
        }

        private GradientDrawable surface(int color) {
            GradientDrawable bg = new GradientDrawable();
            bg.setColor(color);
            bg.setCornerRadius(dp(9));
            return bg;
        }

        private LinearLayout row() {
            LinearLayout row = new LinearLayout(getContext());
            panel.addView(row, new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, 0, 1f));
            return row;
        }

        private Button button(LinearLayout row, String label) {
            Button b = new Button(getContext());
            b.setBackground(new RippleDrawable(ColorStateList.valueOf(0x668ce6cc), surface(0xff233e49), null));
            b.setPadding(dp(3), 0, dp(3), 0);
            b.setSingleLine();
            b.setHorizontallyScrolling(false);
            b.setAutoSizeTextTypeUniformWithConfiguration(10, 12, 1, TypedValue.COMPLEX_UNIT_DIP);
            b.setTextColor(0xffedf8fa);
            b.setText(label);
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, LayoutParams.MATCH_PARENT, 1f);
            p.setMargins(dp(2), dp(2), dp(2), dp(2));
            row.addView(b, p);
            return b;
        }

        void setDebugEnabled(boolean enabled) {
            if (!enabled && (healthLocked || restoreLock)) {
                restoreLock = false;
                lockHealth(false);
            }
            stats.setVisibility(enabled ? VISIBLE : GONE);
            extra.setVisibility(enabled ? VISIBLE : GONE);
            combat.setVisibility(enabled ? VISIBLE : GONE);
            number.setChecked(showFps);
            curve.setChecked(showGraph);
            chase.setChecked(enabled && noChase);
            lethal.setChecked(enabled && oneHit);
            if (!enabled) noChase = oneHit = false;
            refresh();
        }

        private void lockHealth(boolean locked) {
            nativeDebugAction(locked ? 4 : 5);
            healthLocked = locked;
            refresh();
        }

        private void refresh() {
            panel.setVisibility(debugExpanded ? VISIBLE : GONE);
            arrow.setContentDescription((debugExpanded ? "收起" : "展开")
                + "反馈、返回主界面、自动剧情推进、自动10倍速" + (stats.getVisibility() == VISIBLE ? "与调试" : "")
                + (healthLocked ? "，已锁血" : "") + "，可拖动");
            arrow.invalidate();
            lock.setText(healthLocked ? "取消锁血" : "锁血 100");
            lock.setTextColor(healthLocked ? 0xffffd584 : 0xffedf8fa);
            requestLayout();
        }

        @Override
        protected void onMeasure(int widthSpec, int heightSpec) {
            int w = MeasureSpec.getSize(widthSpec) - getPaddingLeft() - getPaddingRight();
            int h = MeasureSpec.getSize(heightSpec) - getPaddingTop() - getPaddingBottom();
            boolean debug = stats.getVisibility() == VISIBLE;
            LayoutParams p = (LayoutParams)panel.getLayoutParams();
            // Always fit on the roomier side of the handle, including mid-drag.
            p.width = Math.max(1, Math.min(dp(debug ? 220 : 184), (w - dp(32)) / 2));
            int rows = (debug ? 7 : 4) + (backpack.getVisibility() == VISIBLE ? 1 : 0);
            p.height = Math.max(1, Math.min(dp(4 + rows * 36), h));
            super.onMeasure(widthSpec, heightSpec);
        }

        private int travelX() { return Math.max(0, getWidth() - getPaddingLeft() - getPaddingRight() - arrow.getWidth()); }
        private int travelY() { return Math.max(0, getHeight() - getPaddingTop() - getPaddingBottom() - arrow.getHeight()); }

        @Override
        protected void onLayout(boolean changed, int left, int top, int right, int bottom) {
            super.onLayout(changed, left, top, right, bottom);
            position();
        }

        private void position() {
            float x = getPaddingLeft() + xFraction * travelX();
            float y = getPaddingTop() + yFraction * travelY();
            // Apply a temporary offset without overwriting the saved drag position.
            if (hudWidth > 0 && x < hudWidth * getWidth() + dp(6)) {
                y = Math.min(getPaddingTop() + travelY(), Math.max(y, hudHeight * getHeight() + dp(6)));
            }
            if (hudWidth > 0 && fpsView != null && fpsView.getVisibility() == VISIBLE &&
                    x + arrow.getWidth() > fpsView.getX() && x < fpsView.getX() + fpsView.getWidth() &&
                    y + arrow.getHeight() > fpsView.getY()) {
                y = Math.min(getPaddingTop() + travelY(), Math.max(y, fpsView.getBottom() + dp(6)));
            }
            arrow.setX(x);
            arrow.setY(y);
            boolean opensRight = xFraction <= .5f;
            // Reverse the glyph, not the View. The handle keeps the same
            // unmirrored bounds for drawing, hit testing and dragging.
            arrow.setPointsRight(opensRight != debugExpanded);
            if (!debugExpanded) return;
            panel.setX(opensRight ? x + arrow.getWidth() : x - panel.getWidth());
            float centered = y + (arrow.getHeight() - panel.getHeight()) / 2f;
            panel.setY(Math.max(getPaddingTop(), Math.min(centered,
                getHeight() - getPaddingBottom() - panel.getHeight())));
        }

        private final class Arrow extends View {
            private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
            private final Path chevron = new Path();
            private final int slop = ViewConfiguration.get(getContext()).getScaledTouchSlop();
            private float startX, startY, originX, originY, displayedY;
            private boolean dragging, canceled, pointsRight = true;

            Arrow() {
                super(VulkanActivity.this);
                setOnClickListener(v -> {
                    debugExpanded = !debugExpanded;
                    refresh();
                });
            }

            void setPointsRight(boolean value) {
                if (pointsRight == value) return;
                pointsRight = value;
                invalidate();
            }

            @Override
            protected void onDraw(Canvas canvas) {
                float x = getWidth() / 2f, y = getHeight() / 2f;
                paint.setStyle(Paint.Style.FILL);
                paint.setColor(healthLocked || oneHit || noChase ? 0xe6985713 : 0xbb142d35);
                canvas.drawCircle(x, y, dp(11), paint);
                paint.setStyle(Paint.Style.STROKE);
                paint.setStrokeWidth(dp(2.5f));
                paint.setStrokeJoin(Paint.Join.ROUND);
                paint.setStrokeCap(Paint.Cap.ROUND);
                paint.setColor(healthLocked || oneHit || noChase ? 0xffffdc80 : 0xffebfffa);
                chevron.rewind();
                float direction = pointsRight ? 1f : -1f;
                chevron.moveTo(x - direction * dp(2), y - dp(5));
                chevron.lineTo(x + direction * dp(3), y);
                chevron.lineTo(x - direction * dp(2), y + dp(5));
                canvas.drawPath(chevron, paint);
            }

            @Override
            public boolean onTouchEvent(MotionEvent event) {
                int action = event.getActionMasked();
                if (action == MotionEvent.ACTION_DOWN) {
                    startX = event.getRawX();
                    startY = event.getRawY();
                    originX = xFraction;
                    originY = yFraction;
                    displayedY = (getY() - DebugMenu.this.getPaddingTop()) / Math.max(1, travelY());
                    dragging = canceled = false;
                } else if (action == MotionEvent.ACTION_CANCEL || action == MotionEvent.ACTION_POINTER_DOWN) {
                    canceled = true;
                    xFraction = originX;
                    yFraction = originY;
                    position();
                } else if (canceled) {
                    return true;
                } else if (action == MotionEvent.ACTION_MOVE || action == MotionEvent.ACTION_UP) {
                    float dx = event.getRawX() - startX, dy = event.getRawY() - startY;
                    if (dx * dx + dy * dy > slop * slop) dragging = true;
                    if (dragging) {
                        xFraction = Math.min(1f, Math.max(0f, originX + dx / Math.max(1, travelX())));
                        yFraction = Math.min(1f, Math.max(0f, displayedY + dy / Math.max(1, travelY())));
                        position();
                        if (action == MotionEvent.ACTION_UP) {
                            prefs.edit().putFloat(MENU_X, xFraction).putFloat(MENU_Y, yFraction).apply();
                        }
                    } else if (action == MotionEvent.ACTION_UP) performClick();
                }
                return true;
            }
        }
    }

    // The SDL game thread publishes an eligibility generation, not a simulated tap.
    public void updateStorySpeedButtonFromNative(long token) {
        runOnUiThread(() -> {
            if (isFinishing() || isDestroyed()) return;
            if (token != displayedStorySpeedToken && storyHoldButton != null)
                storyHoldButton.cancelHold();
            displayedStorySpeedToken = token;
            if (token != 0 && storyHoldButton == null) {
                storyHoldButton = new StoryHoldButton();
                final FrameLayout.LayoutParams lp =
                    new FrameLayout.LayoutParams(dp(HOLD_BUTTON_SIZE_DP), dp(HOLD_BUTTON_SIZE_DP), Gravity.TOP | Gravity.RIGHT);
                lp.setMargins(0, dp(12), dp(12), 0);
                addContentView(storyHoldButton, lp);
                if (debugMenu != null) debugMenu.bringToFront();
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
                    storyHoldButton.setOnApplyWindowInsetsListener((view, insets) -> {
                        final android.view.DisplayCutout c = insets.getDisplayCutout();
                        final int top = dp(12) + (c == null ? 0 : c.getSafeInsetTop());
                        final int right = dp(12) + (c == null ? 0 : c.getSafeInsetRight());
                        if (lp.topMargin != top || lp.rightMargin != right) {
                            lp.topMargin = top;
                            lp.rightMargin = right;
                            view.setLayoutParams(lp);
                        }
                        return insets;
                    });
                    storyHoldButton.requestApplyInsets();
                }
            }
            syncStorySpeedVisibility();
        });
    }

    private void syncStorySpeedVisibility() {
        if (storyHoldButton == null) return;
        final boolean visible = displayedStorySpeedToken != 0 && displayedMovieId == 0 && !feedbackVisible &&
            movieActivityResumed && hasWindowFocus() && !isFinishing();
        storyHoldButton.setAvailable(visible);
    }

    private static boolean insideHoldButton(View button, float x, float y) {
        final float dx = x - button.getWidth() * .5f, dy = y - button.getHeight() * .5f;
        final float radius = Math.min(button.getWidth(), button.getHeight()) * .5f;
        return dx * dx + dy * dy <= radius * radius;
    }

    private void drawHoldButton(View button, Canvas canvas, Paint paint, RectF ring,
                                float progress, boolean held, String label, int labelSizeDp) {
        final float x = button.getWidth() * .5f, y = button.getHeight() * .5f;
        final float radius = Math.min(x, y) - dp(3);
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(held ? 0xEB4A341D : 0xD01C2028);
        canvas.drawCircle(x, y, radius, paint);
        ring.set(x - radius, y - radius, x + radius, y + radius);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(dp(3));
        paint.setStrokeCap(Paint.Cap.ROUND);
        paint.setColor(0x55FFFFFF);
        canvas.drawOval(ring, paint);
        if (progress > 0) {
            paint.setColor(0xFFFFD98D);
            canvas.drawArc(ring, -90, 360f * progress, false, paint);
        }
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(0xFFFFFFFF);
        paint.setTextAlign(Paint.Align.CENTER);
        paint.setTextSize(dp(labelSizeDp));
        paint.setFakeBoldText(true);
        canvas.drawText(label, x, y - (paint.ascent() + paint.descent()) * .5f, paint);
    }

    private final class StoryHoldButton extends View {
        private static final long HOLD_MS = 800;
        private static final long HINT_MS = 1000, FADE_MS = 600;
        private boolean introduced;
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF ring = new RectF();
        private int pointer = -1;
        private long token;
        private long beganAt;
        private boolean held;
        private float progress;
        private final Runnable tick = this::advanceHold;

        StoryHoldButton() {
            super(VulkanActivity.this);
            setVisibility(View.GONE);
            setContentDescription("按住以十倍速推进剧情");
            setClickable(true);
            setFocusable(true);
        }

        void setAvailable(boolean available) {
            if (!available) {
                cancelHold();
                animate().cancel();
                setAlpha(0f);
                setVisibility(GONE);
                return;
            }
            setVisibility(VISIBLE);
            // Eligibility may change every few lines. Only introduce the hint
            // once, then let touches bring it back, not focus or token changes.
            if (!introduced) {
                introduced = true;
                showHint();
            }
        }

        private void showHint() {
            animate().cancel();
            setAlpha(1f);
            // Fade the artwork, not visibility: the original 64dp target still
            // accepts a direct hold, including during or after the fade.
            if (pointer < 0) animate().alpha(0f).setStartDelay(HINT_MS).setDuration(FADE_MS).start();
        }

        private void advanceHold() {
            if (pointer < 0 || token != displayedStorySpeedToken || getVisibility() != VISIBLE) {
                cancelHold();
                return;
            }
            progress = Math.min(1f, (SystemClock.uptimeMillis() - beganAt) / (float) HOLD_MS);
            invalidate();
            if (progress < 1f) postOnAnimation(tick);
            else {
                held = true;
                nativeSetStorySpeedHeld(token, true);
            }
        }

        void cancelHold() {
            final boolean pressed = pointer >= 0;
            if (held) nativeSetStorySpeedHeld(token, false);
            held = false;
            pointer = -1;
            token = 0;
            progress = 0;
            removeCallbacks(tick);
            if (pressed) showHint();
            invalidate();
        }

        @Override protected void onDetachedFromWindow() {
            setAvailable(false);
            super.onDetachedFromWindow();
        }

        @Override protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            canvas.save();
            canvas.scale(.5f, .5f, getWidth() * .5f, getHeight() * .5f);
            drawHoldButton(this, canvas, paint, ring, progress, held, "10×", 19);
            canvas.restore();
        }

        @Override public boolean performClick() {
            super.performClick();
            return true; // Short taps do not change game speed.
        }

        @Override public boolean onTouchEvent(MotionEvent event) {
            switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                if (!insideHoldButton(this, event.getX(), event.getY()) || displayedStorySpeedToken == 0) return false;
                cancelHold();
                pointer = event.getPointerId(0);
                showHint();
                token = displayedStorySpeedToken;
                beganAt = SystemClock.uptimeMillis();
                postOnAnimation(tick);
                return true;
            case MotionEvent.ACTION_MOVE:
                if (pointer >= 0) {
                    final int index = event.findPointerIndex(pointer);
                    if (index < 0 || !insideHoldButton(this, event.getX(index), event.getY(index))) cancelHold();
                }
                break;
            case MotionEvent.ACTION_POINTER_UP:
                if (event.getPointerId(event.getActionIndex()) == pointer) cancelHold();
                break;
            case MotionEvent.ACTION_UP:
                if (pointer >= 0 && !held) performClick();
                cancelHold();
                break;
            case MotionEvent.ACTION_CANCEL:
                cancelHold();
                break;
            default:
                break;
            }
            return true;
        }
    }

    private final class MovieHoldButton extends View {
        private static final long HOLD_MS = 800;
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF ring = new RectF();
        private int pointerId = -1;
        private long beganAt;
        private long pointerMovieId;
        private boolean submitted;
        private float progress;
        private final Runnable tick = this::advanceHold;

        MovieHoldButton() {
            super(VulkanActivity.this);
            setContentDescription("长按跳过影片");
            setClickable(true);
            setFocusable(true);
            setLongClickable(true);
            setOnLongClickListener(view -> requestSkip(displayedMovieId));
            setVisibility(View.GONE);
        }

        private boolean requestSkip(long movieId) {
            if (submitted || getVisibility() != View.VISIBLE || movieId == 0 ||
                displayedMovieId != movieId) return false;
            submitted = true;
            progress = 1f;
            invalidate();
            nativeRequestMovieSkip(movieId);
            return true;
        }

        private void advanceHold() {
            if (pointerId < 0 || submitted || getVisibility() != View.VISIBLE ||
                displayedMovieId != pointerMovieId) return;
            progress = Math.min(1f, (SystemClock.uptimeMillis() - beganAt) / (float) HOLD_MS);
            invalidate();
            if (progress >= 1f) requestSkip(pointerMovieId);
            else postOnAnimation(tick);
        }

        void cancelHold() {
            pointerId = -1;
            pointerMovieId = 0;
            progress = 0;
            removeCallbacks(tick);
            invalidate();
        }

        void resetForMovie() {
            cancelHold();
            submitted = false;
        }

        @Override
        protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            drawHoldButton(this, canvas, paint, ring, progress, submitted, "跳过", 16);
        }

        @Override protected void onDetachedFromWindow() {
            cancelHold();
            super.onDetachedFromWindow();
        }

        @Override
        public boolean performClick() {
            super.performClick();
            return true; // Short presses never submit.
        }

        @Override
        public boolean onTouchEvent(MotionEvent e) {
            switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                if (!insideHoldButton(this, e.getX(), e.getY()) || displayedMovieId == 0)
                    return false;
                cancelHold();
                if (!submitted) {
                    pointerId = e.getPointerId(0);
                    pointerMovieId = displayedMovieId;
                    beganAt = SystemClock.uptimeMillis();
                    postOnAnimation(tick);
                }
                break;
            case MotionEvent.ACTION_MOVE:
                if (pointerId >= 0) {
                    final int index = e.findPointerIndex(pointerId);
                    if (index < 0 || !insideHoldButton(this, e.getX(index), e.getY(index)))
                        cancelHold();
                }
                break;
            case MotionEvent.ACTION_POINTER_UP:
                if (e.getPointerId(e.getActionIndex()) == pointerId) cancelHold();
                break;
            case MotionEvent.ACTION_UP:
                if (pointerId >= 0 && !submitted) performClick();
                cancelHold();
                break;
            case MotionEvent.ACTION_CANCEL:
                cancelHold();
                break;
            default:
                break;
            }
            return true;
        }
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        syncCombatTilt();
        syncMovieSkipVisibility();
        syncFpsVisibility();
        if (hasFocus) scheduleImmersive();
        else getWindow().getDecorView().removeCallbacks(reapplyImmersive);
    }

    @Override
    public void onWindowAttributesChanged(WindowManager.LayoutParams attributes) {
        super.onWindowAttributesChanged(attributes);
        // SDL posts a windowed style at startup and on a native fullscreen
        // exit. Restore the Activity's policy after its command finishes.
        if ((attributes.flags & WindowManager.LayoutParams.FLAG_FORCE_NOT_FULLSCREEN) != 0) {
            scheduleImmersive();
        }
    }

    @Override
    public void onSystemUiVisibilityChange(int visibility) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R &&
            (visibility & LEGACY_IMMERSIVE_FLAGS) != LEGACY_IMMERSIVE_FLAGS) {
            scheduleImmersive();
        }
    }

    private void scheduleImmersive() {
        if (startupError != null) return;
        final View decor = getWindow().getDecorView();
        decor.removeCallbacks(reapplyImmersive);
        decor.post(reapplyImmersive);
    }

    private void applyImmersive() {
        if (!hasWindowFocus() || isFinishing() || isDestroyed()) return;
        final Window window = getWindow();
        window.setFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN,
            WindowManager.LayoutParams.FLAG_FULLSCREEN | WindowManager.LayoutParams.FLAG_FORCE_NOT_FULLSCREEN);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.setDecorFitsSystemWindows(false);
            final WindowInsetsController controller = window.getInsetsController();
            if (controller != null) {
                controller.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                controller.hide(WindowInsets.Type.systemBars());
            }
        } else {
            window.getDecorView().setSystemUiVisibility(LEGACY_IMMERSIVE_FLAGS);
        }
    }

    @Override
    protected String[] getLibraries() {
        if (BuildConfig.MOD_MANAGER)
            return new String[] {"SDL2", "SDL2_mixer", "pal4_combat_host", "pal4_android"};
        return new String[] {"SDL2", "SDL2_mixer", "pal4_android"};
    }

    @Override
    public void loadLibraries() {
        if (startupError != null) throw new UnsatisfiedLinkError(startupError);
        super.loadLibraries();
        // Synchronize before SDL starts its game thread, without affecting parity runs.
        SharedPreferences prefs = AndroidGameSettings.displaySettings(this);
        nativeSetMobileUi(allowMenu && prefs.getBoolean(AndroidGameSettings.MOBILE_UI, true));
        nativeSetForceVirtualPad(allowMenu && AndroidGameSettings.forceVirtualPad(this));
        padLayout = allowMenu ? VirtualPadLayout.load(this) : null;
        nativeEnableCustomPad(padLayout != null && padLayout.enabled());
        frameRateLimit = allowMenu ? AndroidGameSettings.fpsLimit(this) : 0;
        nativeSetRenderSettings(frameRateLimit, allowMenu ? AndroidGameSettings.anisotropy(this) : 1,
            allowMenu ? AndroidGameSettings.renderDistance(this) : 1,
            allowMenu ? AndroidGameSettings.renderScalePercent(this) : 100);
        AndroidGameSettings.Tilt tilt = AndroidGameSettings.Tilt.read(prefs);
        if (allowMenu && tilt.enabled) combatTilt = new CombatTiltSensor(this, tilt);
        nativeSetStoryAutoAdvance(allowMenu && prefs.getBoolean(STORY_AUTO_ADVANCE, false));
        nativeSetStoryAutoSpeed(allowMenu && prefs.getBoolean(STORY_AUTO_SPEED, false));
        librariesLoaded = true;
    }

    @Override
    protected String[] getArguments() {
        return nativeArguments;
    }

    private void stageShaders() throws IOException, ErrnoException {
        final File directory = new File(getFilesDir(), "shaders");
        if (!directory.isDirectory() && !directory.mkdirs())
            throw new IOException("Cannot create Vulkan shader directory");
        final byte[] buffer = new byte[8192];
        for (final String name : SHADERS) {
            final File target = new File(directory, name);
            final File temporary = File.createTempFile("shader-", ".tmp", directory);
            try {
                try (InputStream input = getAssets().open("shaders/" + name);
                     FileOutputStream output = new FileOutputStream(temporary)) {
                    for (int count; (count = input.read(buffer)) != -1; )
                        output.write(buffer, 0, count);
                }
                Os.rename(temporary.getAbsolutePath(), target.getAbsolutePath());
            } finally {
                temporary.delete();
            }
        }
    }
}
