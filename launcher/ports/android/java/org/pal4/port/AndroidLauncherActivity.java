package org.pal4.port;

import android.Manifest;
import android.app.Activity;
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
import android.provider.Settings;
import android.view.View;
import android.widget.Toast;

import java.io.IOException;
import java.util.UUID;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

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
        Toast.makeText(this,"正在校验引擎 APK…",Toast.LENGTH_SHORT).show();
        WORKER.execute(() -> {
            try {
                AndroidEngineInstaller.Prepared candidate=AndroidEngineInstaller.prepare(app,uri);
                MAIN.post(() -> {
                    if(isFinishing() || isDestroyed()) { app.getPackageManager().getPackageInstaller().abandonSession(candidate.session); return; }
                    new android.app.AlertDialog.Builder(this).setTitle("安装定制引擎？")
                        .setMessage("独立测试包 · 版本号 "+candidate.version+"\nSHA-256 "+candidate.sha256+
                            "\n系统将再次要求确认。不会自动删除数据；旧版本不能静默降级。")
                        .setNegativeButton("取消",(d,w)->app.getPackageManager().getPackageInstaller().abandonSession(candidate.session))
                        .setPositiveButton("交给系统安装",(d,w)->{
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
            Toast.makeText(this, "请等待数据检查完成", Toast.LENGTH_SHORT).show();
            return;
        }
        checkData(slot < 0 ? Launch.SAFE : Launch.TRIAL, null, slot);
    }

    private void showDisplaySettings() {
        SharedPreferences prefs = displaySettings(this);
        launcher.showDisplaySettings(showFps(this), prefs.getBoolean(SHOW_FPS_GRAPH, false),
            debugMenuEnabled(this), prefs.getBoolean(COMBAT_TILT, true),
            prefs.getBoolean(MOBILE_UI, true), forceVirtualPad(this), sceneSamples(this),
            prefs.getInt(SAMPLE_MASK, SceneSamples.UNKNOWN), fpsLimit(this), anisotropy(this), renderDistance(this),
            (fps, graph, debug, tilt, mobile, forcePad, samples, limit, anisotropy, distance) -> prefs.edit().putBoolean(SHOW_FPS, fps)
                .putBoolean(SHOW_FPS_GRAPH, graph).putBoolean(DEBUG_MENU, debug).putBoolean(COMBAT_TILT, tilt)
                .putBoolean(MOBILE_UI, mobile).putBoolean(FORCE_VIRTUAL_PAD, forcePad).putInt(SCENE_SAMPLES, samples)
                .putInt(FPS_LIMIT, limit).putInt(ANISOTROPY, anisotropy).putInt(RENDER_DISTANCE, distance).apply());
    }
    private State state;
    private AndroidLauncherView launcher;
    private AndroidLauncherView.UpdateDialog updateDialog;
    private ModManagerController modSheet;
    private int themeMode;

    private static final class State {
        volatile AndroidLauncherActivity owner;
        final LauncherFlow flow = new LauncherFlow();
        // After process death only Android can restore an already committed session.
        boolean busy() { return waitingPermission || pendingExport != null || committing || flow.busy(); }
        boolean waitingPermission;
        boolean waitingNotification;
        boolean committing;
        long nextAutoCheck;
        long checkGeneration;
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
        volatile String crashMessage = "正在检查本地崩溃报告…";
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

        void show(String text) {
            message = text;
            refreshOwner();
        }

        void importFailed(String reason) {
            dataFailed("导入未完成", reason);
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
        State retained = (State) getLastNonConfigurationInstance();
        state = retained != null ? retained : new State();
        state.owner = this;
        if (saved != null && retained == null) {
            state.session = saved.getInt("session", -1);
            state.waitingPermission = saved.getBoolean("permission", false);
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
            this::uploadCrashReport, this::showUpdateDetails, this::cycleTheme, this::finish,
            BuildConfig.MOD_MANAGER ? this::showMods : null, BuildConfig.MOD_MANAGER ? this::showLaunchModes : null);
        setContentView(launcher);
        AndroidLauncherView.enterFullscreen(getWindow());
        launcher.styleSystemBars(getWindow());
        if (AndroidEngineInstaller.handle(this, getIntent())) {
            // The system installer owns confirmation and installation.
        } else if (AndroidUpdateRestart.completed(this)) {
            updateCompleted();
        } else if (INSTALL_RESULT.equals(getIntent().getAction())) {
            handleResult(getIntent());
        } else if (state.committing &&
                   !AndroidUpdateRestart.ownsCallback(this, state.session, state.installToken)) {
            failInstall("安装已结束，请重新打开启动器查看更新。");
        }
        refresh();
        if (retained == null) {
            scanCrashReport();
            checkData();
        }
    }

    @Override protected void onResume() {
        super.onResume();
        AndroidUpdateRestart.dismissNotice(this);
        if (state.showDetails && updateDialog == null) showUpdateDetails();
        // A launcher resumed from Home need not go through onCreate again.
        if (!BuildConfig.MOD_MANAGER && !state.showDetails && !BuildConfig.GITEE_RELEASE_REPO.isEmpty()
                && SystemClock.elapsedRealtime() >= state.nextAutoCheck) checkForUpdate();
        if (state.rescanAfterGame) {
            state.rescanAfterGame = false;
            if (!state.scanningCrash) {
                state.scanningCrash = true;
                state.crashMessage = "正在检查本地崩溃报告…";
                scanCrashReport();
            }
        }
        // A removable volume may have been inserted or ejected while we were away.
        if (!state.busy() && !state.waitingForDataFile && !state.dataCheckRunning) checkData();
        refresh();
    }

    @Override public Object onRetainNonConfigurationInstance() { return state; }

    @Override public void onConfigurationChanged(Configuration configuration) {
        super.onConfigurationChanged(configuration);
        if (themeMode == 0) {
            launcher.setLauncherTheme(themeMode, systemLight(configuration));
            launcher.styleSystemBars(getWindow());
        }
    }

    private SharedPreferences themePreferences() {
        return getSharedPreferences(LAUNCHER_PREFERENCES, Context.MODE_PRIVATE);
    }

    private static boolean systemLight(Configuration configuration) {
        return (configuration.uiMode & Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_NO;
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
        out.putBoolean("permission", state.waitingPermission);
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
        launcher.renderData(state.dataCheckRunning ? null : state.dataError, state.message + (external ? " · 外部引擎 · 继续时检查对应私有进度" : currentProgress ? state.progressNote : ""), state.transferPercent, state.exportStorage);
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
                    ? "检测到崩溃记录。仅在点击「上传崩溃记录」后提交设备品牌和型号、系统与游戏版本、运行日志、场景状态及可用的崩溃堆栈。" : "";
            } catch (IOException | RuntimeException e) {
                task.crashMessage = "无法检查崩溃报告：" + detail(e);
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
        task.crashMessage = "正在上传崩溃报告…";
        refresh();
        WORKER.execute(() -> {
            try {
                String id = AndroidCrashReporter.upload(context);
                task.crashAvailable = false;
                task.crashMessage = "崩溃报告已上传，报告编号：" + id;
            } catch (IOException | RuntimeException e) {
                task.crashMessage = "崩溃记录上传失败，请重试：" + detail(e);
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
                AndroidUpdateClient.UpdateInfo result = AndroidUpdateClient.check();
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
            else state.dataFailed("导出未完成", "未获得存储权限，无法写入下载目录。");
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
                }));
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
                        task.show("下载已取消，请重试。");
                    }
                });
            } catch (IOException | RuntimeException e) {
                MAIN.post(() -> {
                    task.flow.finishDownload(false);
                    task.downloadPercent = -1;
                    String error = "下载更新失败：" + detail(e);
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

    private void installDownloaded() {
        if (state.session < 0 || state.committing) return;
        if (!getPackageManager().canRequestPackageInstalls()) {
            state.waitingPermission = true;
            state.show("请允许此应用安装更新，返回后继续。");
            try {
                startActivityForResult(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                    Uri.parse("package:" + getPackageName())), INSTALL_PERMISSION);
            } catch (RuntimeException e) { failInstall("无法打开安装授权：" + detail(e)); }
            return;
        }
        state.waitingPermission = false;
        state.committing = true;
        state.installToken = "pal4-install:" + UUID.randomUUID();
        state.show("请在系统界面确认安装。如未自动重开，请点完成通知或从桌面打开。");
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
                throw new IOException("无法保存安装状态。");
            AndroidUpdateClient.commit(this, state.session, pending.getIntentSender());
        } catch (IOException | RuntimeException e) { failInstall("安装更新失败：" + detail(e)); }
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        // Keep every result in one switch: duplicate request codes must fail at compile time.
        switch (request) {
            case EXPORT_MOD_DOCUMENTS:
                if (!BuildConfig.MOD_MANAGER) return;
                if (modSheet != null && modSheet.visible())
                    modSheet.exportDocuments(result == RESULT_OK && data != null ? data.getData() : null);
                else Toast.makeText(this,"导出中断，请重新进入 MOD 详情页。",Toast.LENGTH_LONG).show();
                return;
            case EngineHandoff.REQUEST:
                if (!BuildConfig.MOD_MANAGER) return;
                engines.complete(result, data);
                return;
            case PICK_ENGINE_APK:
                if (!BuildConfig.MOD_MANAGER) return;
                if (result == RESULT_OK && data != null && data.getData() != null) prepareEngineInstall(data.getData());
                else Toast.makeText(this,"已取消引擎安装",Toast.LENGTH_SHORT).show();
                return;
            case PICK_MOD_BLOCKS:
                if (!BuildConfig.MOD_MANAGER) return;
                if (result == RESULT_OK && data != null && data.getData() != null) {
                    if (modSheet != null && modSheet.visible()) modSheet.importBlocks(data.getData());
                    else Toast.makeText(this,"请重新打开 MOD 预览或详情页选择内容目录。",Toast.LENGTH_LONG).show();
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
                    Toast.makeText(this, "已取消导入，未更改已安装版本", Toast.LENGTH_SHORT).show();
                    return;
                }
                if (modSheet == null || !modSheet.visible()) showMods();
                if (request == PICK_MOD_PROFILE) modSheet.importProfile(data.getData());
                else if (request == PICK_MOD_FEED) {
                    state.pendingFeed = data.getData();
                    Toast.makeText(this,"接下来请选择对应的 64 字节签名文件",Toast.LENGTH_LONG).show();
                    pickMod(PICK_MOD_SIGNATURE);
                } else if (request == PICK_MOD_SIGNATURE) {
                    if (feed != null) modSheet.fetch(feed,data.getData());
                    else Toast.makeText(this,"请重新选择更新清单",Toast.LENGTH_SHORT).show();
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
                if (result == RESULT_OK && data != null) {
                    String summary = data.getStringExtra("summary");
                    if (data.getBooleanExtra("resources", false)) checkData(Launch.CHECK, summary);
                    else state.show(summary);
                } else state.show("已退出 Steam 下载。");
                refresh();
                return;
            case PICK_USER_DATA:
                if (!state.waitingForDataFile) return;
                state.waitingForDataFile = false;
                if (result != RESULT_OK) {
                    state.show("已取消选择文件。");
                    return;
                }
                Uri uri = data == null ? null : data.getData();
                ClipData clip = data == null ? null : data.getClipData();
                if (uri == null && clip != null && clip.getItemCount() == 1)
                    uri = clip.getItemAt(0).getUri();
                if (uri == null) state.importFailed("系统文件选择器未返回可读取的文件，请重新选择一个本地数据包。");
                else importSelectedData(uri);
                return;
            case INSTALL_PERMISSION:
                if (!state.waitingPermission) return;
                state.waitingPermission = false;
                if (getPackageManager().canRequestPackageInstalls()) installDownloaded();
                else failInstall("未获得安装授权，已取消更新。");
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
            if (confirm == null) { failInstall("系统未提供安装确认界面。"); return; }
            try { startActivity(confirm); }
            catch (RuntimeException e) { failInstall("无法打开安装确认：" + detail(e)); }
        } else if (result == PackageInstaller.STATUS_SUCCESS) {
            // If this is still the old process, leave the marker for its replacement.
            state.show("更新已安装，正在重新打开启动器。");
        } else {
            String message = intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE);
            failInstall("安装未完成" + (message == null ? "。" : "：" + message));
        }
    }

    private void updateCompleted() {
        AndroidUpdateRestart.clear(this);
        state.session = -1;
        state.flow.endInstall();
        state.waitingPermission = state.committing = false;
        state.installToken = null;
        state.update = null;
        state.show("更新安装成功。");
    }

    private void failInstall(String message) {
        AndroidUpdateRestart.clear(this);
        if (state.session >= 0) AndroidUpdateClient.abandon(getApplicationContext(), state.session);
        state.session = -1; state.waitingPermission = false; state.committing = false;
        state.installToken = null;
        state.flow.endInstall();
        state.show(message);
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
                    throw new IllegalStateException(GameDataDirectory.label(location) + "不可用，请检查存储设备。");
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
                    if (plan != null && !owner.isFinishing() && !owner.isDestroyed()) {
                        task.dataError = null;
                        owner.beginImport(plan);
                        return;
                    }
                    task.message = "已选择" + GameDataDirectory.label(location) + "。原位置的数据和存档不会移动。";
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
            return "无法检查游戏数据：" + detail(error);
        }
    }

    private static String progressKey(AndroidMods.State mods) {
        if (!BuildConfig.MOD_MANAGER || mods == null) return "";
        return mods.lock.optString("saveBranch", "");
    }

    private static java.io.File activeSaveRoot(Context context, String location, AndroidMods.State mods)
            throws IOException {
        if (BuildConfig.MOD_MANAGER && mods == null) throw new IOException("请先确认当前 MOD 配置");
        if (independentWorld(mods)) throw new IOException("独立世界存档不使用原版存档槽");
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
        String label = " · 独立存档 " + key.substring(0, Math.min(8, key.length()));
        try {
            java.io.File folder = new java.io.File(activeSaveRoot(context, location, mods), "save");
            String[] names = folder.list((dir, name) -> name.matches("(0|[1-9][0-9]?)\\.dat"));
            if (names == null) return label;
            java.util.TreeSet<Integer> slots = new java.util.TreeSet<>();
            for (String name : names) slots.add(Integer.parseInt(name.substring(0, name.indexOf('.'))));
            return label + (slots.isEmpty() ? "（空）" : " 槽号 " + slots);
        } catch (IOException | RuntimeException unavailable) {
            return label + "（待初始化或不可用）";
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
                        throw new IOException("当前启用的 MOD 没有可用的试玩存档。");
                    AndroidMods.prepareLaunch(context, launch == Launch.SAFE);
                    if(launch==Launch.TRIAL && trialSlot>=100){
                        AndroidMods.Trial selected=null;
                        for(AndroidMods.Trial candidate:task.modCache.mods.trials)if(candidate.slot==trialSlot && candidate.id!=null)selected=candidate;
                        if(selected==null)throw new IOException("试玩入口已失效");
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
                    task.show(error.isEmpty() ? importSummary : "已下载，但启动检查未通过：" + error);
                owner.refresh();
                if (issue != null && !owner.isFinishing() && !owner.isDestroyed()) {
                    if (launch == Launch.CHECK) task.show("MOD 初始化失败：" + issue);
                    else new android.app.AlertDialog.Builder(owner).setTitle("MOD 启动检查失败")
                        .setMessage(issue + "\n请检查 MOD 配置，或从更多启动中选择安全启动。")
                        .setPositiveButton("知道了", null).show();
                    return;
                }
                if (launch == Launch.CHECK || owner.isFinishing() || owner.isDestroyed()) return;
                if (!error.isEmpty()) owner.launcher.showHelp(error, owner::pickData);
                else if (launch == Launch.CONTINUE && !resumeReady) task.show("当前存储位置没有可恢复的后台进度。");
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
                state.dataFailed("导出未完成", "无法申请存储权限：" + detail(error));
            }
            return;
        }
        exportSaves(location);
    }

    private void exportSaves(String location) {
        State task = state;
        // Share the existing exclusive data-transfer phase; exporting never changes the default volume.
        if (!task.flow.beginImport(true)) {
            task.dataFailed("导出未完成", "当前无法开始导出，请关闭更新窗口后重试。");
            return;
        }
        ++task.checkGeneration;
        task.exportStorage = location;
        task.transferPercent = 0;
        task.show("正在从" + GameDataDirectory.label(location) + "导出存档，请勿关闭启动器。");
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
        if (failure == null) task.show("存档已导出到下载目录：" + name);
        else task.dataFailed("导出未完成", failure);
    }

    private void beginImport(ImportGuide.Choice plan) {
        state.waitingForDataFile = true;
        refresh();
        if (plan.steam) {
            Intent steam = new Intent().setClassName(this, "org.pal4.port.SteamImportActivity");
            steam.putExtra("storage", plan.storage);
            steam.putExtra("savesOnly", plan.savesOnly);
            steam.putExtra("include", !plan.savesOnly && plan.include);
            steam.putExtra("themeMode", themeMode);
            try { startActivityForResult(steam, STEAM_IMPORT); }
            catch (RuntimeException error) {
                state.waitingForDataFile = false;
                state.importFailed("无法打开 Steam 下载：" + detail(error));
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
                state.waitingForDataFile = false;
                state.importFailed("无法打开系统文件选择器：" + detail(e));
                checkData();
            }
        }
    }

    private void importSelectedData(Uri uri) {
        State task = state;
        if (task.busy()) {
            task.importFailed("其他操作尚未完成，请稍后重新选择文件。");
            return;
        }
        Context context = getApplicationContext();
        String location = requestedStorage();
        boolean savesOnly = task.savesOnly;
        boolean overwrite = savesOnly && task.overwriteSaves;
        boolean wantSaves = savesOnly || task.importSaves;
        task.savesOnly = task.overwriteSaves = task.importSaves = false;
        if (!task.flow.beginImport(wantSaves)) {
            task.importFailed("当前无法开始导入，请关闭更新窗口后重试。");
            return;
        }
        ++task.checkGeneration;
        task.transferPercent = -1;
        task.show(savesOnly ? "正在校验并导入存档，请勿关闭启动器。" : "正在校验并导入游戏数据，请勿关闭启动器。");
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
                            task.show(done == total ? "正在完成写入…" :
                                (savesOnly ? "正在安装存档" : "正在安装游戏资源") + "  " + done + " / " + total);
                        });
                    }
                };
                UserDataPackage.Result result;
                if (savesOnly) {
                    java.io.File selected = activeSaveRoot(context, location, task.modCache.mods);
                    java.io.InputStream input = context.getContentResolver().openInputStream(uri);
                    if (input == null) throw new IOException("无法打开所选文件");
                    result = UserDataPackage.installSaves(selected.toPath(), input, overwrite, progress);
                } else {
                    if (wantSaves && BuildConfig.MOD_MANAGER && (task.modCache.mods == null ||
                            independentWorld(task.modCache.mods) || !progressKey(task.modCache.mods).isEmpty()))
                        throw new IOException("请仅安装游戏数据，再单独导入当前玩法的存档包");
                    result = UserDataPackage.install(context, location, uri, wantSaves, progress);
                }
                success = true;
                resultMessage = savesOnly ? "存档包处理完成。" : "游戏数据已导入，可以开始游戏。";
                if (wantSaves) resultMessage += " 已导入 " + result.savedSlots + " 个存档槽，跳过 " +
                    result.skippedSlots + " 个已有或不完整的存档槽。";
            } catch (IOException | RuntimeException error) {
                resultMessage = detail(error);
            }
            String error = dataReadinessError(context, location, !savesOnly && success);
            if (success && !savesOnly && !error.isEmpty()) {
                success = false;
                resultMessage = "数据包已写入，但启动检查未通过：" + error;
            }
            String message = resultMessage;
            boolean imported = success;
            AndroidMods.State current = task.modCache.mods;
            String checkedKey = progressKey(current), note = progressNote(context, location, current);
            boolean resumeReady = error.isEmpty() && hasBackgroundSave(context, location, current);
            MAIN.post(() -> {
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
            state.rescanAfterGame = false;
            state.show("无法启动游戏：" + detail(e));
        }
    }

    private static String detail(Exception e) {
        return e.getLocalizedMessage() == null ? e.getClass().getSimpleName() : e.getLocalizedMessage();
    }

    @Override protected void onDestroy() {
        if (modSheet != null) modSheet.close();
        if (launcher != null) launcher.dismissDialogs();
        updateDialog = null;
        if (state.owner == this) state.owner = null;
        if (isFinishing() && !isChangingConfigurations() && !state.committing && state.session >= 0) {
            AndroidUpdateClient.abandon(getApplicationContext(), state.session);
            state.session = -1;
        }
        if (!isChangingConfigurations()) state.flow.close();
        super.onDestroy();
    }
}
