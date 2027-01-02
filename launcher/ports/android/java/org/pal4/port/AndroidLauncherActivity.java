package org.pal4.port;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.app.ActivityOptions;
import android.app.PendingIntent;
import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageInstaller;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.View;
import android.widget.Toast;

import java.io.IOException;
import java.util.UUID;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import org.json.JSONObject;

import static org.pal4.port.AndroidGameSettings.*;

/** The update installer always delegates the final decision to Android's installer. */
public final class AndroidLauncherActivity extends Activity {
    private static final String INSTALL_RESULT = "org.pal4.port.INSTALL_RESULT";
    private static final ExecutorService WORKER = Executors.newSingleThreadExecutor();
    // A slow or offline mirror must not queue ahead of data checks, imports or starting a game.
    private static final ExecutorService INDEX_WORKER = Executors.newSingleThreadExecutor();
    private static final Handler MAIN = new Handler(Looper.getMainLooper());
    private static final int INSTALL_PERMISSION = 41;
    private static final int PICK_USER_DATA = 42;
    private static final int STEAM_IMPORT = 44;
    private static final int UPDATE_NOTIFICATIONS = 43;
    private static final int EXPORT_SAVES_PERMISSION = 45;
    private static final int PICK_MOD_PACKAGE = 46;
    private static final int PICK_MOD_PROFILE = 47;
    private static final int PICK_MOD_FEED = 48;
    private static final int PICK_MOD_SIGNATURE = 49;
    private static final int PICK_MOD_BLOCKS = 50;
    private static final int PICK_ENGINE_APK = 51;
    private static final int EXPORT_MOD_DOCUMENTS = 52;
    private static final String LAUNCHER_PREFERENCES = "pal4_launcher";
    private static final String THEME_MODE = "theme_mode";
    private static final String LANGUAGE_CODE = "language_code";
    private enum Launch { CHECK, PLAY, CONTINUE, SAFE, TRIAL }

    private void showMods() {
        if (!BuildConfig.MOD_MANAGER || (modSheet != null && modSheet.visible())) return;
        modSheet = new ModManagerController(launcher, WORKER, state.modCache,
                () -> pickMod(PICK_MOD_PACKAGE), () -> pickMod(PICK_MOD_PROFILE), () -> pickMod(PICK_MOD_FEED),
                () -> pickMod(PICK_MOD_BLOCKS), () -> {
                    refresh();
                    if (state.modCache.mods != null && !state.dataCheckRunning &&
                            !progressKey(state.modCache.mods).equals(state.resumeKey)) checkData();
                },
                () -> engines.menu(() -> pickMod(PICK_ENGINE_APK)), this::chooseDocumentExport);
        modSheet.open();
    }

    private void chooseDocumentExport(String filename) {
        Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                .setType("application/zip").putExtra(Intent.EXTRA_TITLE, filename);
        try { startActivityForResult(intent, EXPORT_MOD_DOCUMENTS); }
        catch (RuntimeException e) {
            modSheet.exportDocuments(null);
            Toast.makeText(this,detail(e),Toast.LENGTH_LONG).show();
        }
    }

    final EngineHandoff engines = new EngineHandoff(this, this::refresh);
    private void pickMod(int request) {
        boolean tree = request == PICK_MOD_BLOCKS;
        Intent intent = new Intent(tree ? Intent.ACTION_OPEN_DOCUMENT_TREE : Intent.ACTION_OPEN_DOCUMENT);
        if (request == PICK_MOD_PACKAGE) intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE,true);
        if (!tree) {
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("*/*");
        }
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        try { startActivityForResult(intent, request); }
        catch (RuntimeException e) { Toast.makeText(this, detail(e), Toast.LENGTH_LONG).show(); }
    }

    private void prepareEngineInstall(Uri uri) {
        Context app=getApplicationContext();
        Toast.makeText(this,LauncherI18n.tr("android.flow.checking"),Toast.LENGTH_SHORT).show();
        WORKER.execute(() -> {
            try {
                AndroidEngineInstaller.Prepared candidate=AndroidEngineInstaller.prepare(app,uri);
                MAIN.post(() -> {
                    if(isFinishing() || isDestroyed()) { app.getPackageManager().getPackageInstaller().abandonSession(candidate.session); return; }
                    new android.app.AlertDialog.Builder(this).setTitle(LauncherI18n.tr("android.flow.install"))
                        .setMessage(LauncherI18n.trf("android.flow.version", candidate.version)+"\nSHA-256 "+candidate.sha256+
                            LauncherI18n.tr("android.flow.prompt"))
                        .setNegativeButton(LauncherI18n.tr("android.cancel"),(d,w)->app.getPackageManager().getPackageInstaller().abandonSession(candidate.session))
                        .setPositiveButton(LauncherI18n.tr("android.flow.system"),(d,w)->{
                            try { AndroidEngineInstaller.commit(this,candidate); }
                            catch(IOException error) { app.getPackageManager().getPackageInstaller().abandonSession(candidate.session);
                                Toast.makeText(this,detail(error),Toast.LENGTH_LONG).show(); }
                        }).setOnCancelListener(d->app.getPackageManager().getPackageInstaller().abandonSession(candidate.session)).show();
                });
            } catch(IOException | RuntimeException error) { MAIN.post(()->Toast.makeText(this,detail(error),Toast.LENGTH_LONG).show()); }
        });
    }

    private boolean loadingModes;

    private void showLaunchModes() {
        if (loadingModes || state.busy()) return;
        loadingModes = true;
        Context app = getApplicationContext();
        ModManagerController.Cache cache = state.modCache;
        WORKER.execute(() -> {
            if (cache.catalog == null) cache.catalog = new ModPresentation(app);
            AndroidMods.State current = cache.mods;
            MAIN.post(() -> {
                loadingModes = false;
                if (!isFinishing() && !isDestroyed() && state.owner == this)
                    new ModLaunchSheet(launcher, cache.catalog, current, this::playWithMods).open();
            });
        });
    }

    private void playWithMods(int slot) {
        if (state.busy() || state.waitingForDataFile || state.dataCheckRunning) {
            Toast.makeText(this, LauncherI18n.tr("android.wait"), Toast.LENGTH_SHORT).show();
            return;
        }
        checkData(slot < 0 ? Launch.SAFE : Launch.TRIAL, null, slot);
    }

    private void showDisplaySettings() {
        SharedPreferences prefs = displaySettings(this);
        launcher.showDisplaySettings(showFps(this), prefs.getBoolean(SHOW_FPS_GRAPH, false),
            debugMenuEnabled(this), hideDebugArrow(this), Tilt.read(prefs),
            prefs.getBoolean(MOBILE_UI, true), forceVirtualPad(this), sceneSamples(this),
            prefs.getInt(SAMPLE_MASK, SceneSamples.UNKNOWN), fpsLimit(this), anisotropy(this), renderDistance(this), renderScalePercent(this),
            (fps, graph, debug, hideArrow, tilt, mobile, forcePad, samples, limit, anisotropy, distance, scale) -> tilt.writeTo(prefs.edit()).putBoolean(SHOW_FPS, fps)
                .putBoolean(SHOW_FPS_GRAPH, graph).putBoolean(DEBUG_MENU, debug)
                .putBoolean(HIDE_DEBUG_ARROW, hideArrow)
                .putBoolean(MOBILE_UI, mobile).putBoolean(FORCE_VIRTUAL_PAD, forcePad).putInt(SCENE_SAMPLES, samples)
                .putInt(FPS_LIMIT, limit).putInt(ANISOTROPY, anisotropy).putInt(RENDER_DISTANCE, distance).putInt(RENDER_SCALE_PERCENT, scale).apply());
    }
    private State state;
    private AndroidLauncherView launcher;
    private AndroidLauncherView.UpdateDialog updateDialog;
    private ModManagerController modSheet;
    private int themeMode;
    private LauncherLanDialog lanDialog;
    private AlertDialog pairingDialog;
    private String pairingShown = "";
    private String lanProgress = "";
    private final Runnable lanPoll = new Runnable() {
        @Override public void run() {
            if (state == null || state.owner != AndroidLauncherActivity.this || isFinishing() || isDestroyed()) return;
            try {
                if (state.lan != null) {
                    JSONObject s = state.lan.state();
                    if (lanDialog != null) lanDialog.refresh();
                    String code=s.optString("pairCode");
                    if (pairingDialog != null && !pairingDialog.isShowing()) pairingDialog = null;
                    if (pairingDialog != null && !code.equals(pairingShown)) pairingDialog.dismiss();
                    if (!code.isEmpty() && !code.equals(pairingShown) &&
                            (pairingDialog == null || !pairingDialog.isShowing())) {
                        pairingShown=code;
                        if (lanDialog == null && state.lan != null)
                            lanDialog = new LauncherLanDialog(AndroidLauncherActivity.this, launcher, state.lan,
                                AndroidLauncherActivity.this::refresh);
                        if (lanDialog != null)
                            pairingDialog = lanDialog.showPairing(s.optString("pairName"), code,
                                () -> lanCommand(2, code), () -> lanCommand(3, code));
                    }
                    if(code.isEmpty())pairingShown="";
                    boolean busy=s.optInt("busy")!=0;
                    // The progress label is temporary, not an import or update result.
                    String progress = "";
                    if (busy) {
                        long done = s.optLong("done"), total = s.optLong("total");
                        int percent = total > 0 ? Math.min(100, (int)(100.0 * done / total)) : 0;
                        progress = total > 0 ? "局域网传输  ·  " + (percent / 5 * 5) + "%"
                            : s.optString("message", "正在处理局域网传输…");
                    }
                    if (!progress.equals(lanProgress)) {
                        lanProgress = progress;
                        if (!busy && !state.waitingForDataFile && !state.busy() && !state.dataCheckRunning)
                            checkData();
                        else refresh();
                    }
                }
            } catch (RuntimeException error) { state.message="局域网共享："+detail(error); }
            MAIN.postDelayed(this,500);
        }
    };

    private static final class State {
        volatile AndroidLauncherActivity owner;
        final LauncherFlow flow = new LauncherFlow();
        // After process death only Android can restore an already committed session.
        boolean busy() { return permission.pending() || pendingExport != null || committing || flow.busy(); }
        final InstallPermission permission = new InstallPermission();
        boolean waitingNotification;
        boolean committing;
        long nextAutoCheck;
        volatile long checkGeneration;
        volatile boolean updatesStopped;
        boolean showDetails;
        int targetVersion;
        int session = -1;
        Integer transferPercent; // null: no data transfer, -1: indeterminate phase
        String pendingExport; // Source volume while Android 8/9 asks for Downloads access.
        String exportStorage;
        int downloadPercent = -1;
        String downloadError = "";
        boolean downloading() { return downloadPercent >= 0; }
        String installToken;
        String message = "";
        AndroidUpdateClient.UpdateInfo update;
        volatile boolean scanningCrash = true;
        volatile boolean uploadingCrash;
        volatile boolean crashAvailable;
        volatile String crashMessage = LauncherI18n.tr("android.check_crash");
        boolean initialGameFocus = true;
        boolean rescanAfterGame;
        final ModManagerController.Cache modCache = new ModManagerController.Cache();
        android.net.Uri pendingFeed;
        String dataError; // null while unverified, empty when ready
        String resumeKey = "", progressNote = "";
        String resumeStorage; // Only a checkpoint on this verified volume is eligible.
        boolean dataCheckRunning;
        long internalBytes = -1, sdBytes = -1;
        String pendingStorage;
        boolean waitingForDataFile;
        boolean importSaves; // optional content of a full game data package
        boolean savesOnly;
        boolean overwriteSaves;
        LauncherLan lan;
        String lanStorage;

        void show(String text) {
            message = text;
            refreshOwner();
        }

        void importFailed(String reason) {
            dataFailed(LauncherI18n.tr("android.aborted"), reason);
        }

        void dataFailed(String title, String reason) {
            show(title + "：" + reason);
            AndroidLauncherActivity activity = owner;
            if (activity != null && !activity.isFinishing() && !activity.isDestroyed())
                activity.launcher.showDataFailure(title, reason);
        }

        void refreshOwner() {
            AndroidLauncherActivity activity = owner;
            if (activity != null) activity.runOnUiThread(() -> {
                if (owner != null) owner.refresh();
            });
        }
    }

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        Object savedTheme = themePreferences().getAll().get(THEME_MODE);
        themeMode = LauncherUi.themeMode(savedTheme instanceof Integer ? (Integer) savedTheme : 0);
        String savedLang = themePreferences().getString(LANGUAGE_CODE, "zh-CN");
        LauncherI18n.setActiveLocale(savedLang);
        State retained = (State) getLastNonConfigurationInstance();
        state = retained != null ? retained : new State();
        state.owner = this;
        if (saved != null && retained == null) {
            state.session = saved.getInt("session", -1);
            if (saved.getBoolean("permission", false)) state.permission.begin();
            state.pendingExport = saved.getString("pendingExport");
            state.committing = saved.getBoolean("committing", false);
            state.installToken = saved.getString("installToken");
            state.targetVersion = saved.getInt("targetVersion");
            state.rescanAfterGame = saved.getBoolean("rescanAfterGame", false);
            state.waitingForDataFile = saved.getBoolean("waitingForDataFile", false);
            state.importSaves = saved.getBoolean("importSaves", false);
            state.savesOnly = saved.getBoolean("savesOnly", false);
            state.overwriteSaves = state.savesOnly && saved.getBoolean("overwriteSaves", false);
        }
        launcher = new AndroidLauncherView(this, themeMode, systemLight(getResources().getConfiguration()),
            () -> launchGame(Launch.PLAY), () -> launchGame(Launch.CONTINUE),
            this::showDisplaySettings, this::pickData, this::selectStorage,
            this::uploadCrashReport, this::showUpdateDetails, this::cycleTheme, this::chooseLanguage, this::finish,
            BuildConfig.MOD_MANAGER ? this::showMods : null, BuildConfig.MOD_MANAGER ? this::showLaunchModes : null, this::showLan);
        setContentView(launcher);
        AndroidLauncherView.enterFullscreen(getWindow());
        launcher.styleSystemBars(getWindow());
        ensureLan();
        if (AndroidEngineInstaller.handle(this, getIntent())) {
            // The system installer owns confirmation and installation.
        } else if (AndroidUpdateRestart.completed(this)) {
            updateCompleted();
        } else if (INSTALL_RESULT.equals(getIntent().getAction())) {
            handleResult(getIntent());
        } else if (state.committing &&
                   !AndroidUpdateRestart.ownsCallback(this, state.session, state.installToken)) {
            failInstall(LauncherI18n.tr("android.flow.finished"));
        }
        refresh();
        if (retained == null) {
            scanCrashReport();
            checkData();
        }
    }

    @Override protected void onResume() {
        super.onResume();
        // The game may have changed the language while the launcher was paused.
        int language = LauncherI18n.parseLocale(themePreferences().getString(LANGUAGE_CODE, "zh-CN"));
        if (language != LauncherI18n.activeLocale()) {
            LauncherI18n.setActiveLocale(language);
            recreate();
            return;
        }
        if(state.lan!=null && !state.waitingForDataFile && !state.busy())try{state.lan.resume();}catch(RuntimeException e){state.show("局域网恢复失败："+detail(e));}
        MAIN.removeCallbacks(lanPoll);MAIN.post(lanPoll);
        AndroidUpdateRestart.dismissNotice(this);
        // Some settings activities resume us without delivering a useful result.
        if (state.permission.pending() && getPackageManager().canRequestPackageInstalls())
            finishInstallPermission(true);
        if (state.showDetails && updateDialog == null) showUpdateDetails();
        // A launcher resumed from Home need not go through onCreate again.
        if (!state.showDetails && BuildConfig.ONLINE_UPDATES
                && SystemClock.elapsedRealtime() >= state.nextAutoCheck) checkForUpdate();
        if (state.rescanAfterGame) {
            state.rescanAfterGame = false;
            if (!state.scanningCrash) {
                state.scanningCrash = true;
                state.crashMessage = LauncherI18n.tr("android.check_crash");
                scanCrashReport();
            }
        }
        // A removable volume may have been inserted or ejected while we were away.
        if (!state.busy() && !state.waitingForDataFile && !state.dataCheckRunning) checkData();
        refresh();
    }

    @Override protected void onStop() {
        MAIN.removeCallbacks(lanPoll);
        if(state != null && state.lan != null)try{state.lan.pause();}catch(RuntimeException e){state.message="局域网暂停失败："+detail(e);}
        super.onStop();
    }

    private void ensureLan() {
        String storage=requestedStorage();
        if(state.lan!=null && storage.equals(state.lanStorage))return;
        if (lanDialog != null) {
            lanDialog.dismiss();
            lanDialog = null;
            pairingDialog = null;
            pairingShown = "";
        }
        if(state.lan!=null){state.lan.close();state.lan=null;}
        try {
            java.io.File root=GameDataDirectory.root(getApplicationContext(),storage);
            java.io.File privateDir=new java.io.File(getFilesDir(),"lan-"+storage);
            state.lan=new LauncherLan(root.getAbsolutePath(),privateDir.getAbsolutePath(),Build.MODEL);
            state.lanStorage=storage;
        } catch(RuntimeException e){state.lanStorage=null;state.message="无法启动局域网共享："+detail(e);}
    }
    private void lanCommand(int command,String value){
        try{if(state.lan!=null)state.lan.command(command,value);}catch(RuntimeException e){state.show("局域网操作失败："+detail(e));}
    }
    private void showLan(){
        if(state.busy() || state.waitingForDataFile || state.dataCheckRunning)return;
        ensureLan();if(state.lan==null){state.show("局域网服务不可用。");return;}
        if (lanDialog == null)
            lanDialog = new LauncherLanDialog(this, launcher, state.lan, this::refresh);
        lanDialog.show();
    }

    @Override public Object onRetainNonConfigurationInstance() { return state; }

    @Override public void onConfigurationChanged(Configuration configuration) {
        super.onConfigurationChanged(configuration);
        // Keep the live dialogs and flow owner. Rotation is a layout change, not
        // a new data check, installation attempt or settings session.
        if (launcher == null) return;
        launcher.requestApplyInsets();
        launcher.requestLayout();
        if (hasWindowFocus()) AndroidLauncherView.hideSystemBars(getWindow());
        if (themeMode == 0) {
            launcher.setLauncherTheme(themeMode, systemLight(configuration));
            launcher.styleSystemBars(getWindow());
        }
        if (lanDialog != null) lanDialog.onConfigurationChanged();
    }

    private SharedPreferences themePreferences() {
        return getSharedPreferences(LAUNCHER_PREFERENCES, Context.MODE_PRIVATE);
    }

    private static boolean systemLight(Configuration configuration) {
        return (configuration.uiMode & Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_NO;
    }

    private void chooseLanguage() {
        new android.app.AlertDialog.Builder(this)
            .setSingleChoiceItems(LauncherI18n.LOCALE_NAMES, LauncherI18n.activeLocale(), (dialog, index) -> {
                dialog.dismiss();
                if (index == LauncherI18n.activeLocale()) return;
                LauncherI18n.setActiveLocale(index);
                themePreferences().edit().putString(LANGUAGE_CODE, LauncherI18n.activeCode()).apply();
                recreate();
            }).show();
    }

    private void cycleTheme() {
        int next = LauncherUi.nextTheme(themeMode);
        themePreferences().edit().putInt(THEME_MODE, next).apply();
        themeMode = next;
        launcher.setLauncherTheme(themeMode, systemLight(getResources().getConfiguration()));
        launcher.styleSystemBars(getWindow());
    }

    @Override protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        out.putInt("session", state.session);
        out.putBoolean("permission", state.permission.pending());
        out.putString("pendingExport", state.pendingExport);
        out.putBoolean("committing", state.committing);
        out.putString("installToken", state.installToken);
        out.putInt("targetVersion", state.targetVersion);
        out.putBoolean("rescanAfterGame", state.rescanAfterGame);
        out.putBoolean("waitingForDataFile", state.waitingForDataFile);
        out.putBoolean("importSaves", state.importSaves);
        out.putBoolean("savesOnly", state.savesOnly);
        out.putBoolean("overwriteSaves", state.overwriteSaves);
    }

    @Override public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            launcher.styleSystemBars(getWindow());
            AndroidLauncherView.hideSystemBars(getWindow());
        }
    }

    private void refresh() {
        if (isFinishing() || isDestroyed()) return;
        refreshUpdateDialog();
        boolean canUpdate = !state.busy() && !state.waitingNotification && !state.waitingForDataFile && !state.dataCheckRunning;
        launcher.updateIcon.setVisibility(state.update == null ? View.GONE : View.VISIBLE);
        launcher.updateIcon.setEnabled(state.downloading() || (canUpdate && !state.flow.checking()));
        boolean world = independentWorld(state.modCache.mods);
        boolean external = BuildConfig.MOD_MANAGER && engines.selected();
        launcher.play.setEnabled((external || world || "".equals(state.dataError)) && !state.busy() && !state.scanningCrash && !state.dataCheckRunning &&
            !state.waitingForDataFile);
        boolean currentProgress = !BuildConfig.MOD_MANAGER || (state.modCache.mods != null &&
            progressKey(state.modCache.mods).equals(state.resumeKey));
        boolean canResume = currentProgress && !world && state.resumeStorage != null && state.pendingStorage == null &&
            state.resumeStorage.equals(requestedStorage());
        if (external) canResume = !world && state.pendingStorage == null;
        launcher.resumeGame.setVisibility(canResume ? View.VISIBLE : View.GONE);
        launcher.resumeGame.setEnabled(canResume && launcher.play.isEnabled());
        launcher.importData.setEnabled(canUpdate);
        launcher.renderStorage(state.pendingStorage != null ? state.pendingStorage : requestedStorage(),
            state.internalBytes, state.sdBytes, canUpdate);
        launcher.renderData(state.dataCheckRunning ? null : state.dataError,
            (lanProgress.isEmpty() || state.busy() ? state.message : lanProgress) + (external ? LauncherI18n.tr("android.flow.external") : currentProgress ? state.progressNote : ""), state.transferPercent, state.exportStorage);
        launcher.exit.setEnabled(!state.busy() && !state.uploadingCrash && !state.waitingForDataFile);
        launcher.renderCrash(state.crashMessage, state.crashAvailable, state.uploadingCrash || state.scanningCrash);
        if (state.initialGameFocus && state.dataError != null && !state.scanningCrash && canUpdate) {
            state.initialGameFocus = false;
            (launcher.resumeGame.isEnabled() ? launcher.resumeGame :
                launcher.play.isEnabled() ? launcher.play : launcher.importData).requestFocus();
        }
    }

    private void scanCrashReport() {
        final State task = state;
        final Context context = getApplicationContext();
        WORKER.execute(() -> {
            try {
                task.crashAvailable = AndroidCrashReporter.prepare(context);
                task.crashMessage = task.crashAvailable
                    ? LauncherI18n.tr("android.crash_info") : "";
            } catch (IOException | RuntimeException e) {
                task.crashMessage = LauncherI18n.trf("android.check_crash_error", detail(e));
            } finally {
                task.scanningCrash = false;
                task.refreshOwner();
            }
        });
    }

    private void uploadCrashReport() {
        if (!state.crashAvailable || state.uploadingCrash || state.scanningCrash) return;
        final State task = state;
        final Context context = getApplicationContext();
        task.uploadingCrash = true;
        task.crashMessage = LauncherI18n.tr("win.status.uploading");
        refresh();
        WORKER.execute(() -> {
            try {
                String id = AndroidCrashReporter.upload(context);
                task.crashAvailable = false;
                task.crashMessage = LauncherI18n.trf("win.status.uploaded", id);
            } catch (IOException | RuntimeException e) {
                task.crashMessage = LauncherI18n.trf("android.crash_fail", detail(e));
            } finally {
                task.uploadingCrash = false;
                task.refreshOwner();
            }
        });
    }

    private void checkForUpdate() {
        final State task = state;
        if (task.busy() || task.waitingForDataFile || !task.flow.beginCheck()) return;
        refresh();
        final long generation = ++task.checkGeneration;
        task.nextAutoCheck = SystemClock.elapsedRealtime() + 5 * 60_000L;
        INDEX_WORKER.execute(() -> {
            try {
                AndroidUpdateClient.UpdateInfo result = AndroidUpdateClient.check(
                    () -> task.updatesStopped || generation != task.checkGeneration);
                MAIN.post(() -> finishCheck(task, generation, result, null));
            } catch (IOException | RuntimeException e) {
                MAIN.post(() -> finishCheck(task, generation, null, e));
            }
        });
    }

    private static void finishCheck(State task, long generation, AndroidUpdateClient.UpdateInfo result, Exception error) {
        if (generation != task.checkGeneration) return; // data transfer superseded this check
        boolean newer = result != null && result.isNewerThan(BuildConfig.VERSION_CODE);
        if (!task.flow.finishCheck(error == null, newer, result == null ? 0 : result.size)) return;
        if (result != null) task.update = newer ? result : null;
        task.refreshOwner();
    }

    private void refreshUpdateDialog() {
        if (updateDialog != null)
            updateDialog.render(state.downloadPercent, state.waitingNotification, state.downloadError);
    }

    private void showUpdateDetails() {
        if (state.update == null || state.waitingForDataFile || updateDialog != null) return;
        // A hidden or recreated download dialog observes the same native transfer.
        if (!state.downloading() && (state.busy() || !state.flow.details(true))) return;
        state.showDetails = true;
        updateDialog = launcher.showUpdateDetails(state.update, this::requestUpdate, () -> {
            state.flow.details(false);
            state.showDetails = false;
            state.downloadError = "";
            updateDialog = null;
        });
        refreshUpdateDialog();
    }

    private void requestUpdate() {
        if (state.busy() || state.waitingNotification || state.update == null) return;
        if (!getPackageManager().canRequestPackageInstalls()) {
            openInstallPermission();
            return;
        }
        if (!state.flow.download()) return;
        state.message = "";
        state.downloadPercent = 0;
        state.downloadError = "";
        if (Build.VERSION.SDK_INT >= 33 && AndroidUpdateRestart.needsNotificationPermission(this)
                && !displaySettings(this).getBoolean("asked_update_notifications", false)) {
            state.waitingNotification = true;
            refresh();
            displaySettings(this).edit().putBoolean("asked_update_notifications", true).apply();
            try {
                requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS}, UPDATE_NOTIFICATIONS);
                return;
            } catch (RuntimeException unavailable) {
                state.waitingNotification = false;
            }
        }
        downloadUpdate();
    }

    @Override public void onRequestPermissionsResult(int request, String[] permissions, int[] results) {
        super.onRequestPermissionsResult(request, permissions, results);
        if (request == EXPORT_SAVES_PERMISSION && state.pendingExport != null) {
            String location = state.pendingExport;
            state.pendingExport = null;
            if (results.length > 0 && results[0] == PackageManager.PERMISSION_GRANTED)
                exportSaves(location);
            else state.dataFailed(LauncherI18n.tr("android.flow.export_failed"), LauncherI18n.tr("android.flow.storage"));
            return;
        }
        if (request != UPDATE_NOTIFICATIONS || !state.waitingNotification) return;
        state.waitingNotification = false;
        downloadUpdate(); // Delivery of the optional completion notice never gates installation.
    }

    private void downloadUpdate() {
        if (state.update == null) return;
        final State task = state;
        final Context context = getApplicationContext();
        final AndroidUpdateClient.UpdateInfo selected = task.update;
        task.targetVersion = selected.versionCode;
        refresh();
        WORKER.execute(() -> {
            try {
                int id = AndroidUpdateClient.download(context, selected, value -> MAIN.post(() -> {
                    int percent = task.flow.progress(value, 100);
                    if (percent < 0 || percent == task.downloadPercent) return;
                    task.downloadPercent = percent;
                    if (task.owner != null) task.owner.refreshUpdateDialog();
                }), () -> task.updatesStopped);
                MAIN.post(() -> {
                    task.downloadPercent = -1;
                    if (task.flow.finishDownload(task.owner != null) && task.owner != null) {
                        task.session = id;
                        task.showDetails = false;
                        if (task.owner.updateDialog != null) task.owner.updateDialog.window.dismiss();
                        task.owner.installDownloaded();
                    } else {
                        AndroidUpdateClient.abandon(context, id);
                        task.showDetails = false;
                        task.show(LauncherI18n.tr("android.download_cancel"));
                    }
                });
            } catch (IOException | RuntimeException e) {
                MAIN.post(() -> {
                    task.flow.finishDownload(false);
                    task.downloadPercent = -1;
                    String error = LauncherI18n.trf("win.download_fail", detail(e));
                    if (task.showDetails && task.flow.details(true)) {
                        task.downloadError = error;
                        task.refreshOwner();
                    } else {
                        task.show(error);
                    }
                });
            }
        });
    }

    private void openInstallPermission() {
        if (!state.permission.begin()) return;
        // The user may have enabled it manually while the retry prompt was open.
        if (getPackageManager().canRequestPackageInstalls()) {
            finishInstallPermission(true);
            return;
        }
        state.show("请开启「允许来自此来源的应用」，返回后自动继续更新。");
        if (!InstallPermission.openSettings(this, INSTALL_PERMISSION))
            failInstall("无法自动打开授权页面。" + InstallFailure.PERMISSION, false);
    }

    private void finishInstallPermission(boolean allowed) {
        switch (state.permission.returned(allowed, state.session, state.update != null)) {
            case IGNORE: return;
            case EXPLAIN: failInstall(InstallFailure.PERMISSION); return;
            case COMMIT: installDownloaded(); return;
            case DOWNLOAD: retryUpdate(); return;
            case RECHECK:
                state.show("已获得安装权限。请在检查到新版本后点更新图标继续。");
                checkForUpdate();
        }
    }

    private void retryUpdate() {
        if (updateDialog == null) showUpdateDetails();
        if (updateDialog != null) requestUpdate();
    }

    private void installDownloaded() {
        if (state.session < 0 || state.committing) return;
        // Permission can change during the download. Keep this verified session while away.
        if (!getPackageManager().canRequestPackageInstalls()) {
            openInstallPermission();
            return;
        }
        state.committing = true;
        state.installToken = "pal4-install:" + UUID.randomUUID();
        state.show(LauncherI18n.tr("android.flow.reopen"));
        Intent callback = new Intent(this, AndroidLauncherActivity.class)
            .setAction(INSTALL_RESULT).setData(Uri.parse(state.installToken))
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP);
        int flags = PendingIntent.FLAG_UPDATE_CURRENT;
        if (Build.VERSION.SDK_INT >= 31) flags |= PendingIntent.FLAG_MUTABLE;
        try {
            Bundle options = null;
            if (Build.VERSION.SDK_INT >= 35) {
                options = ActivityOptions.makeBasic().setPendingIntentCreatorBackgroundActivityStartMode(
                    ActivityOptions.MODE_BACKGROUND_ACTIVITY_START_ALLOWED).toBundle();
            }
            PendingIntent pending = PendingIntent.getActivity(this, state.session, callback, flags, options);
            if (!AndroidUpdateRestart.remember(this, state.session, state.targetVersion, state.installToken))
                throw new IOException(LauncherI18n.tr("android.flow.state"));
            AndroidUpdateClient.commit(this, state.session, pending.getIntentSender());
        } catch (IOException | RuntimeException e) { failInstall(LauncherI18n.trf("android.flow.update", detail(e))); }
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        // Keep every result in one switch: duplicate request codes must fail at compile time.
        switch (request) {
            case EXPORT_MOD_DOCUMENTS:
                if (!BuildConfig.MOD_MANAGER) return;
                if (modSheet != null && modSheet.visible())
                    modSheet.exportDocuments(result == RESULT_OK && data != null ? data.getData() : null);
                else Toast.makeText(this,LauncherI18n.tr("android.flow.interrupted"),Toast.LENGTH_LONG).show();
                return;
            case EngineHandoff.REQUEST:
                if (!BuildConfig.MOD_MANAGER) return;
                engines.complete(result, data);
                return;
            case PICK_ENGINE_APK:
                if (!BuildConfig.MOD_MANAGER) return;
                if (result == RESULT_OK && data != null && data.getData() != null) prepareEngineInstall(data.getData());
                else Toast.makeText(this,LauncherI18n.tr("android.install_cancel"),Toast.LENGTH_SHORT).show();
                return;
            case PICK_MOD_BLOCKS:
                if (!BuildConfig.MOD_MANAGER) return;
                if (result == RESULT_OK && data != null && data.getData() != null) {
                    if (modSheet != null && modSheet.visible()) modSheet.importBlocks(data.getData());
                    else Toast.makeText(this,LauncherI18n.tr("android.flow.location"),Toast.LENGTH_LONG).show();
                }
                return;
            case PICK_MOD_PACKAGE:
            case PICK_MOD_PROFILE:
            case PICK_MOD_FEED:
            case PICK_MOD_SIGNATURE:
                if (!BuildConfig.MOD_MANAGER) return;
                android.net.Uri feed = state.pendingFeed;
                state.pendingFeed = null;
                if (result != RESULT_OK || data == null ||
                        (data.getData() == null && (request != PICK_MOD_PACKAGE || data.getClipData() == null))) {
                    Toast.makeText(this, LauncherI18n.tr("android.import_cancel"), Toast.LENGTH_SHORT).show();
                    return;
                }
                if (modSheet == null || !modSheet.visible()) showMods();
                if (request == PICK_MOD_PROFILE) modSheet.importProfile(data.getData());
                else if (request == PICK_MOD_FEED) {
                    state.pendingFeed = data.getData();
                    Toast.makeText(this,LauncherI18n.tr("android.flow.signature"),Toast.LENGTH_LONG).show();
                    pickMod(PICK_MOD_SIGNATURE);
                } else if (request == PICK_MOD_SIGNATURE) {
                    if (feed != null) modSheet.fetch(feed,data.getData());
                    else Toast.makeText(this,LauncherI18n.tr("android.flow.manifest"),Toast.LENGTH_SHORT).show();
                } else {
                    java.util.List<android.net.Uri> files = new java.util.ArrayList<>();
                    android.content.ClipData clip = data.getClipData();
                    if (clip == null) files.add(data.getData());
                    else for (int i=0;i<clip.getItemCount() && i<=AndroidMods.MAX_BATCH;i++)
                        files.add(clip.getItemAt(i).getUri());
                    modSheet.importPackages(files);
                }
                return;
            case STEAM_IMPORT:
                state.waitingForDataFile = false;
                if (state.lan != null) state.lan.resume();
                if (result == RESULT_OK && data != null) {
                    String summary = data.getStringExtra("summary");
                    if (data.getBooleanExtra("resources", false)) checkData(Launch.CHECK, summary);
                    else state.show(summary);
                } else state.show(LauncherI18n.tr("android.steam_quit"));
                refresh();
                return;
            case PICK_USER_DATA:
                if (!state.waitingForDataFile) return;
                state.waitingForDataFile = false;
                if (result != RESULT_OK) {
                    if (state.lan != null) state.lan.resume();
                    state.show(LauncherI18n.tr("android.file_cancel"));
                    return;
                }
                Uri uri = data == null ? null : data.getData();
                ClipData clip = data == null ? null : data.getClipData();
                if (uri == null && clip != null && clip.getItemCount() == 1)
                    uri = clip.getItemAt(0).getUri();
                if (uri == null) { if (state.lan != null) state.lan.resume(); state.importFailed(LauncherI18n.tr("android.flow.picker")); }
                else importSelectedData(uri);
                return;
            case INSTALL_PERMISSION:
                finishInstallPermission(getPackageManager().canRequestPackageInstalls());
                return;
            default:
                return;
        }
    }

    @Override protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        if (AndroidEngineInstaller.handle(this,intent)) return;
        if (AndroidUpdateRestart.completed(this)) updateCompleted();
        else if (INSTALL_RESULT.equals(intent.getAction())) handleResult(intent);
        else if ((intent.hasExtra("storage") || getIntent().hasExtra("storage")) &&
                 !state.busy() && !state.waitingForDataFile && state.pendingStorage == null) {
            // singleTop delivers a new storage selection without replacing getIntent().
            setIntent(intent);
            state.message = "";
            ensureLan();
            checkData();
        }
    }

    private void handleResult(Intent intent) {
        int result = intent.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE);
        int id = intent.getIntExtra(PackageInstaller.EXTRA_SESSION_ID, -1);
        if (!AndroidUpdateRestart.ownsCallback(this, id, intent.getDataString())) return;
        state.session = id;
        state.installToken = intent.getDataString();
        state.committing = true;
        if (result == PackageInstaller.STATUS_PENDING_USER_ACTION) {
            Intent confirm = intent.getParcelableExtra(Intent.EXTRA_INTENT);
            if (confirm == null) { failInstall(LauncherI18n.tr("android.flow.unavailable")); return; }
            try { startActivity(confirm); }
            catch (RuntimeException e) { failInstall(LauncherI18n.trf("android.flow.confirmation", detail(e))); }
        } else if (result == PackageInstaller.STATUS_SUCCESS) {
            // If this is still the old process, leave the marker for its replacement.
            state.show(LauncherI18n.tr("android.flow.updated"));
        } else {
            String message = intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE);
            failInstall(InstallFailure.reason(result, message));
        }
    }

    private void updateCompleted() {
        AndroidUpdateRestart.clear(this);
        state.session = -1;
        state.flow.endInstall();
        state.permission.clear();
        state.committing = false;
        state.installToken = null;
        state.update = null;
        state.show(LauncherI18n.tr("android.success"));
    }

    private void failInstall(String message) {
        failInstall(message, true);
    }

    private void failInstall(String message, boolean canOpenSettings) {
        AndroidUpdateRestart.clear(this);
        if (state.session >= 0) AndroidUpdateClient.abandon(getApplicationContext(), state.session);
        state.session = -1; state.permission.clear(); state.committing = false;
        state.installToken = null;
        state.flow.endInstall();
        boolean allowed = getPackageManager().canRequestPackageInstalls();
        if (!allowed && canOpenSettings) message = InstallFailure.PERMISSION;
        state.show("更新未安装：" + message);
        if (!isFinishing() && !isDestroyed()) {
            Runnable retry = null;
            if (!allowed && canOpenSettings) retry = this::openInstallPermission;
            if (allowed && state.update != null) retry = this::retryUpdate;
            launcher.showInstallFailure(message, allowed ? "重新下载并安装" : "去设置", retry);
        }
    }

    private String requestedStorage() {
        Intent intent = getIntent();
        String requested = INSTALL_RESULT.equals(intent.getAction()) ? null : intent.getStringExtra("storage");
        return GameDataDirectory.selectedLocation(this, requested);
    }

    private void selectStorage(String location) {
        selectStorage(location, null);
    }

    private void selectStorage(String location, ImportGuide.Choice plan) {
        State task = state;
        if (task.busy() || task.waitingForDataFile || task.dataCheckRunning) return;
        task.pendingStorage = location;
        task.dataCheckRunning = true;
        task.message = "";
        refresh();
        Context context = getApplicationContext();
        WORKER.execute(() -> {
            String failure = null;
            try {
                if (GameDataDirectory.availableBytes(context, location) < 0)
                    throw new IllegalStateException(LauncherI18n.trf("android.flow.device", LauncherDataButton.volumeLabel(location)));
                // A user can intentionally select an empty volume before the first download.
                GameDataDirectory.remember(context, location);
            } catch (RuntimeException error) {
                failure = detail(error);
            }
            String reason = failure;
            MAIN.post(() -> {
                task.dataCheckRunning = false;
                task.pendingStorage = null;
                AndroidLauncherActivity owner = task.owner;
                if (owner == null) return;
                if (reason == null) {
                    owner.getIntent().removeExtra("storage");
                    owner.ensureLan();
                    if (plan != null && !owner.isFinishing() && !owner.isDestroyed()) {
                        task.dataError = null;
                        owner.beginImport(plan);
                        return;
                    }
                    task.message = LauncherI18n.trf("android.flow.selected", LauncherDataButton.volumeLabel(location));
                } else task.message = reason;
                owner.checkData();
            });
        });
    }

    private static String dataReadinessError(Context context, String location, boolean remember) {
        try {
            java.io.File root = GameDataDirectory.root(context, location);
            if (BuildConfig.STEAM_DATA) HdUiUpgrade.recoverBeforeCheck(root);
            String error = UserDataPackage.readinessError(root.toPath());
            if (remember && error.isEmpty()) GameDataDirectory.remember(context, location);
            return error;
        } catch (IOException | RuntimeException error) {
            return LauncherI18n.trf("android.flow.check", detail(error));
        }
    }

    private static String progressKey(AndroidMods.State mods) {
        if (!BuildConfig.MOD_MANAGER || mods == null) return "";
        return mods.lock.optString("saveBranch", "");
    }

    private static java.io.File activeSaveRoot(Context context, String location, AndroidMods.State mods)
            throws IOException {
        if (BuildConfig.MOD_MANAGER && mods == null) throw new IOException(LauncherI18n.tr("android.flow.profile"));
        if (independentWorld(mods)) throw new IOException(LauncherI18n.tr("android.flow.independent"));
        return BackgroundSave.activeRoot(GameDataDirectory.root(context, location), progressKey(mods));
    }

    private static boolean hasBackgroundSave(Context context, String location, AndroidMods.State mods) {
        try {
            return BackgroundSave.available(activeSaveRoot(context, location, mods));
        } catch (IOException | RuntimeException unavailable) {
            return false;
        }
    }

    private static String progressNote(Context context, String location, AndroidMods.State mods) {
        String key = progressKey(mods);
        if (key.isEmpty()) return "";
        String label = LauncherI18n.trf("android.flow.saves", key.substring(0, Math.min(8, key.length())));
        try {
            java.io.File folder = new java.io.File(activeSaveRoot(context, location, mods), "save");
            String[] names = folder.list((dir, name) -> name.matches("(0|[1-9][0-9]?)\\.dat"));
            if (names == null) return label;
            java.util.TreeSet<Integer> slots = new java.util.TreeSet<>();
            for (String name : names) slots.add(Integer.parseInt(name.substring(0, name.indexOf('.'))));
            return label + (slots.isEmpty() ? LauncherI18n.tr("android.flow.empty") : LauncherI18n.trf("android.flow.slots", slots));
        } catch (IOException | RuntimeException unavailable) {
            return label + LauncherI18n.tr("android.flow.pending");
        }
    }

    private void checkData() {
        checkData(Launch.CHECK, null);
    }

    private static boolean independentWorld(AndroidMods.State mods) {
        if (!BuildConfig.MOD_MANAGER || mods == null || "pal4.base".equals(mods.lock.optString("base"))) return false;
        org.json.JSONObject providers = mods.lock.optJSONObject("providers"), resources = mods.lock.optJSONObject("resources");
        return (providers != null && providers.has("world.grid")) || (resources != null && resources.has("world/grid"));
    }

    private void checkData(Launch launch, String importSummary) {
        checkData(launch, importSummary, -1);
    }

    private void checkData(Launch launch, String importSummary, int trialSlot) {
        State task = state;
        if (task.dataCheckRunning) return;
        task.dataCheckRunning = true;
        task.dataError = null;
        refresh();
        Context context = getApplicationContext();
        String location = requestedStorage();
        final String[] trialNonce = {null};
        WORKER.execute(() -> {
            long internal = GameDataDirectory.availableBytes(context, GameDataDirectory.INTERNAL);
            long sd = GameDataDirectory.availableBytes(context, GameDataDirectory.SD);
            boolean bundled = BundledGameData.hasBundle(context);
            String modError = null;
            if (BuildConfig.MOD_MANAGER && launch != Launch.SAFE && task.modCache.mods == null) {
                try {
                    task.modCache.mods = AndroidMods.initialize(context);
                } catch (IOException | RuntimeException e) {
                    android.util.Log.w("PAL4Mods", "MOD initialization failed", e);
                    modError = detail(e);
                }
            }
            boolean world = launch == Launch.PLAY && independentWorld(task.modCache.mods);
            String error = bundled || world ? "" :
                dataReadinessError(context, location, launch != Launch.CHECK || importSummary != null);
            // A bundled installer can start without installed data, but cannot resume yet.
            AndroidMods.State current = task.modCache.mods;
            String checkedKey = progressKey(current), note = progressNote(context, location, current);
            boolean resumeReady = !world && error.isEmpty() && hasBackgroundSave(context, location, current) &&
                (!bundled || dataReadinessError(context, location, false).isEmpty());
            if (BuildConfig.MOD_MANAGER && launch != Launch.CHECK && error.isEmpty() && modError == null) {
                try {
                    if (launch == Launch.TRIAL && !task.modCache.mods.trialReady(trialSlot))
                        throw new IOException(LauncherI18n.tr("android.flow.no_trial"));
                    AndroidMods.prepareLaunch(context, launch == Launch.SAFE);
                    if(launch==Launch.TRIAL && trialSlot>=100){
                        AndroidMods.Trial selected=null;
                        for(AndroidMods.Trial candidate:task.modCache.mods.trials)if(candidate.slot==trialSlot && candidate.id!=null)selected=candidate;
                        if(selected==null)throw new IOException(LauncherI18n.tr("android.flow.expired"));
                        trialNonce[0]=TrialBranch.prepare(context,selected.owner,selected.id).nonce;
                    }
                } catch (IOException | RuntimeException e) { modError = detail(e); }
            }
            if (BuildConfig.STEAM_DATA && !world && launch != Launch.CHECK && error.isEmpty() && modError == null)
                HdUiUpgrade.beforeLaunch(context, location);
            String issue = modError;
            MAIN.post(() -> {
                task.dataCheckRunning = false;
                task.internalBytes = internal;
                task.sdBytes = sd;
                AndroidLauncherActivity owner = task.owner;
                task.dataError = error;
                task.resumeStorage = resumeReady ? location : null;
                task.resumeKey = checkedKey;
                task.progressNote = note;
                if (owner == null) return;
                if (!location.equals(owner.requestedStorage())) {
                    owner.checkData();
                    return;
                }
                if (importSummary != null)
                    task.show(error.isEmpty() ? importSummary : LauncherI18n.trf("android.flow.downloaded", error));
                owner.refresh();
                if (issue != null && !owner.isFinishing() && !owner.isDestroyed()) {
                    if (launch == Launch.CHECK) task.show(LauncherI18n.trf("android.flow.init", issue));
                    else new android.app.AlertDialog.Builder(owner).setTitle(LauncherI18n.tr("android.flow.launch"))
                        .setMessage(issue + LauncherI18n.tr("android.flow.safe"))
                        .setPositiveButton(LauncherI18n.tr("android.ok"), null).show();
                    return;
                }
                if (launch == Launch.CHECK || owner.isFinishing() || owner.isDestroyed()) return;
                if (!error.isEmpty()) owner.launcher.showHelp(error, owner::pickData);
                else if (launch == Launch.CONTINUE && !resumeReady) task.show(LauncherI18n.tr("android.flow.resume"));
                else owner.openGame(location, launch, trialSlot,trialNonce[0]);
            });
        });
    }

    private void pickData() {
        if (state.busy() || state.waitingForDataFile || state.dataCheckRunning) return;
        launcher.showImportOptions(plan -> selectStorage(plan.storage, plan), this::requestSaveExport);
    }

    private void requestSaveExport(String location) {
        if (state.busy() || state.waitingForDataFile || state.dataCheckRunning || state.waitingNotification) return;
        if (Build.VERSION.SDK_INT <= 28 && SaveExport.needsPermission(this)) {
            state.pendingExport = location;
            refresh();
            try {
                requestPermissions(new String[]{Manifest.permission.WRITE_EXTERNAL_STORAGE}, EXPORT_SAVES_PERMISSION);
            } catch (RuntimeException error) {
                state.pendingExport = null;
                state.dataFailed(LauncherI18n.tr("android.flow.export_failed"), LauncherI18n.trf("android.flow.request", detail(error)));
            }
            return;
        }
        exportSaves(location);
    }

    private void exportSaves(String location) {
        State task = state;
        // Share the existing exclusive data-transfer phase; exporting never changes the default volume.
        if (!task.flow.beginImport(true)) {
            task.dataFailed(LauncherI18n.tr("android.flow.export_failed"), LauncherI18n.tr("android.flow.busy_export"));
            return;
        }
        ++task.checkGeneration;
        task.exportStorage = location;
        task.transferPercent = 0;
        task.show(LauncherI18n.trf("android.flow.exporting", LauncherDataButton.volumeLabel(location)));
        Context context = getApplicationContext();
        WORKER.execute(() -> {
            try {
                String name = SaveExport.write(context, activeSaveRoot(context, location, task.modCache.mods), percent ->
                    MAIN.post(() -> {
                        task.transferPercent = task.flow.progress(percent, 100);
                        task.refreshOwner();
                    }));
                MAIN.post(() -> finishSaveExport(task, name, null));
            } catch (IOException | RuntimeException error) {
                MAIN.post(() -> finishSaveExport(task, null, detail(error)));
            }
        });
    }

    private static void finishSaveExport(State task, String name, String failure) {
        task.flow.finishImport(failure == null);
        task.exportStorage = null;
        task.transferPercent = null;
        if (failure == null) task.show(LauncherI18n.trf("android.flow.exported", name));
        else task.dataFailed(LauncherI18n.tr("android.flow.export_failed"), failure);
    }

    private void beginImport(ImportGuide.Choice plan) {
        try{if(state.lan!=null)state.lan.pause();}catch(RuntimeException e){state.show("无法暂停局域网传输："+detail(e));return;}
        state.waitingForDataFile = true;
        refresh();
        if (plan.steam) {
            Intent steam = new Intent().setClassName(this, "org.pal4.port.SteamImportActivity");
            steam.putExtra("storage", plan.storage);
            steam.putExtra("savesOnly", plan.savesOnly);
            steam.putExtra("include", !plan.savesOnly && plan.include);
            steam.putExtra("themeMode", themeMode);
            steam.putExtra("language", LauncherI18n.activeCode());
            try { startActivityForResult(steam, STEAM_IMPORT); }
            catch (RuntimeException error) {
                if(state.lan!=null)state.lan.resume();
                state.waitingForDataFile = false;
                state.importFailed(LauncherI18n.trf("android.flow.steam", detail(error)));
                checkData();
            }
        } else {
            state.savesOnly = plan.savesOnly;
            state.overwriteSaves = plan.savesOnly && plan.include;
            state.importSaves = !plan.savesOnly && plan.include;
            Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            pick.addCategory(Intent.CATEGORY_OPENABLE);
            pick.setType("*/*");
            pick.putExtra(Intent.EXTRA_LOCAL_ONLY, true);
            pick.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            try { startActivityForResult(pick, PICK_USER_DATA); }
            catch (RuntimeException e) {
                if(state.lan!=null)state.lan.resume();
                state.waitingForDataFile = false;
                state.importFailed(LauncherI18n.trf("android.flow.chooser", detail(e)));
                checkData();
            }
        }
    }

    private void importSelectedData(Uri uri) {
        State task = state;
        if (task.busy()) {
            task.importFailed(LauncherI18n.tr("android.flow.busy"));
            return;
        }
        Context context = getApplicationContext();
        String location = requestedStorage();
        boolean savesOnly = task.savesOnly;
        boolean overwrite = savesOnly && task.overwriteSaves;
        boolean wantSaves = savesOnly || task.importSaves;
        task.savesOnly = task.overwriteSaves = task.importSaves = false;
        if (!task.flow.beginImport(wantSaves)) {
            task.importFailed(LauncherI18n.tr("android.flow.busy_import"));
            return;
        }
        ++task.checkGeneration;
        task.transferPercent = -1;
        task.show(savesOnly ? LauncherI18n.tr("android.flow.importing_saves") : LauncherI18n.tr("android.flow.importing_data"));
        WORKER.execute(() -> {
            String resultMessage;
            boolean success = false;
            try {
                UserDataPackage.Progress progress = new UserDataPackage.Progress() {
                    private int previous = -1;
                    private long lastPublish;

                    @Override public void update(long done, long total) {
                        if (total <= 0) return;
                        int now = (int) Math.min(99, done * 100 / total);
                        if (now == previous) return;
                        previous = now;
                        MAIN.post(() -> {
                            task.transferPercent = Math.min(99, task.flow.progress(done, total));
                            task.refreshOwner();
                        });
                    }

                    @Override public void publishing(int done, int total) {
                        long now = SystemClock.elapsedRealtime();
                        if (done > 0 && done < total && now - lastPublish < 250) return;
                        lastPublish = now;
                        MAIN.post(() -> {
                            task.transferPercent = done == total ? -1 : done * 100 / total;
                            task.show(done == total ? LauncherI18n.tr("android.flow.finalizing") :
                                (savesOnly ? LauncherI18n.tr("android.flow.install_saves") : LauncherI18n.tr("android.flow.install_data")) + "  " + done + " / " + total);
                        });
                    }
                };
                UserDataPackage.Result result;
                if (savesOnly) {
                    java.io.File selected = activeSaveRoot(context, location, task.modCache.mods);
                    java.io.InputStream input = context.getContentResolver().openInputStream(uri);
                    if (input == null) throw new IOException(LauncherI18n.tr("android.flow.file"));
                    result = UserDataPackage.installSaves(selected.toPath(), input, overwrite, progress);
                } else {
                    if (wantSaves && BuildConfig.MOD_MANAGER && (task.modCache.mods == null ||
                            independentWorld(task.modCache.mods) || !progressKey(task.modCache.mods).isEmpty()))
                        throw new IOException(LauncherI18n.tr("android.flow.separate"));
                    result = UserDataPackage.install(context, location, uri, wantSaves, progress);
                }
                success = true;
                resultMessage = savesOnly ? LauncherI18n.tr("android.flow.saves_done") : LauncherI18n.tr("android.flow.ready");
                if (wantSaves) resultMessage += LauncherI18n.trf("android.flow.count", result.savedSlots, result.skippedSlots);
            } catch (IOException | RuntimeException error) {
                resultMessage = detail(error);
            }
            String error = dataReadinessError(context, location, !savesOnly && success);
            if (success && !savesOnly && !error.isEmpty()) {
                success = false;
                resultMessage = LauncherI18n.trf("android.flow.installed", error);
            }
            String message = resultMessage;
            boolean imported = success;
            AndroidMods.State current = task.modCache.mods;
            String checkedKey = progressKey(current), note = progressNote(context, location, current);
            boolean resumeReady = error.isEmpty() && hasBackgroundSave(context, location, current);
            MAIN.post(() -> {
                if(task.lan!=null)task.lan.resume();
                task.dataError = error;
                task.resumeStorage = resumeReady ? location : null;
                task.resumeKey = checkedKey;
                task.progressNote = note;
                task.flow.finishImport(imported);
                task.transferPercent = null;
                if (imported) task.show(message);
                else task.importFailed(message);
            });
        });
    }

    private void launchGame(Launch launch) {
        if (!(launch == Launch.CONTINUE ? launcher.resumeGame : launcher.play).isEnabled()) return;
        if (BuildConfig.MOD_MANAGER && (launch == Launch.PLAY || launch == Launch.CONTINUE)
                && engines.playSelected(launch == Launch.CONTINUE)) return;
        checkData(launch, null);
    }

    private void openGame(String location, Launch launch, int trialSlot,String trialNonce) {
        if (BuildConfig.MOD_MANAGER && (launch == Launch.PLAY || launch == Launch.CONTINUE)
                && engines.playSelected(launch == Launch.CONTINUE)) return;
        try { if (state.lan != null) state.lan.pause(); } catch (RuntimeException e) { state.show("无法暂停局域网传输：" + detail(e)); return; }
        Intent next = new Intent(this, !(launch == Launch.PLAY && independentWorld(state.modCache.mods)) && BundledGameData.hasBundle(this)
            ? OfflineInstallActivity.class : VulkanActivity.class);
        if (!INSTALL_RESULT.equals(getIntent().getAction()) && getIntent().getExtras() != null)
            next.putExtras(getIntent().getExtras());
        next.putExtra("storage", location);
        next.putExtra("skipModsOnce", launch == Launch.SAFE);
        next.removeExtra("modTrial");next.removeExtra("modTrialNonce");
        if (BuildConfig.MOD_MANAGER && launch == Launch.TRIAL) {
            next.putExtra("modTrial", trialNonce==null ? trialSlot : 0);
            if(trialNonce!=null)next.putExtra("modTrialNonce",trialNonce);
        }
        next.putExtra("continueBackground", launch == Launch.CONTINUE);
        if (launch == Launch.CONTINUE) next.removeExtra("loadSlot");
        launcher.play.setEnabled(false);
        launcher.resumeGame.setEnabled(false);
        state.rescanAfterGame = true;
        try { startActivity(next); }
        catch (RuntimeException e) {
            if(state.lan!=null)state.lan.resume();
            state.rescanAfterGame = false;
            state.show(LauncherI18n.trf("android.flow.start", detail(e)));
        }
    }

    private static String detail(Exception e) {
        return e.getLocalizedMessage() == null ? e.getClass().getSimpleName() : e.getLocalizedMessage();
    }

    @Override protected void onDestroy() {
        if (modSheet != null) modSheet.close();
        MAIN.removeCallbacks(lanPoll);
        if(lanDialog!=null)lanDialog.dismiss();
        if(pairingDialog!=null)pairingDialog.dismiss();
        if (launcher != null) launcher.dismissDialogs();
        updateDialog = null;
        if (state.owner == this) state.owner = null;
        if (!isChangingConfigurations()) state.updatesStopped = true;
        if (isFinishing() && !isChangingConfigurations() && !state.committing && state.session >= 0) {
            AndroidUpdateClient.abandon(getApplicationContext(), state.session);
            state.session = -1;
        }
        if (!isChangingConfigurations()) {state.flow.close();if(state.lan!=null){state.lan.close();state.lan=null;}}
        super.onDestroy();
    }
}
