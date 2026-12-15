package org.pal4.port;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageInstaller;
import android.content.pm.PackageInfo;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.Settings;
import android.view.View;
import android.widget.CheckBox;
import android.widget.LinearLayout;

import java.io.IOException;
import java.util.UUID;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/** The update installer always delegates the final decision to Android's installer. */
public final class AndroidLauncherActivity extends Activity {
    private static final String INSTALL_RESULT = "org.pal4.port.INSTALL_RESULT";
    private static final ExecutorService WORKER = Executors.newSingleThreadExecutor();
    private static final int INSTALL_PERMISSION = 41;
    private static final int PICK_USER_DATA = 42;
    private static final String DISPLAY_SETTINGS = "pal4_display_settings";
    private static final String SHOW_FPS = "show_fps";
    private static final String DEBUG_MENU = "debug_menu";
    private static final String SCENE_SAMPLES = "scene_samples";
    private static final String SAMPLE_MASK = "scene_sample_mask";

    static SharedPreferences displaySettings(Context context) {
        return context.getSharedPreferences(DISPLAY_SETTINGS, Context.MODE_PRIVATE);
    }

    static boolean showFps(Context context) {
        return displaySettings(context).getBoolean(SHOW_FPS, false);
    }

    static boolean debugMenuEnabled(Context context) {
        return displaySettings(context).getBoolean(DEBUG_MENU, false);
    }

    static int sceneSamples(Context context) {
        SharedPreferences prefs = displaySettings(context);
        return SceneSamples.selected(prefs.getInt(SAMPLE_MASK, SceneSamples.UNKNOWN),
            prefs.getInt(SCENE_SAMPLES, 0));
    }

    static void reportSceneSampleMask(Context context, int mask) {
        displaySettings(context).edit().putInt(SAMPLE_MASK, mask & SceneSamples.MASK).apply();
    }

    private void showDisplaySettings() {
        SharedPreferences prefs = displaySettings(this);
        launcher.showDisplaySettings(showFps(this), debugMenuEnabled(this), sceneSamples(this),
            prefs.getInt(SAMPLE_MASK, SceneSamples.UNKNOWN),
            (fps, debug, samples) -> prefs.edit().putBoolean(SHOW_FPS, fps).putBoolean(DEBUG_MENU, debug)
                .putInt(SCENE_SAMPLES, samples).apply());
    }
    private static final String DATA_GUIDE = "1. 将制作器放到自己安装的原版《仙剑奇侠传四》根目录（旁边有 gamedata）。\n"
        + "2. 使用包含界面生成的新版制作器生成 .pal4data；需要带上旧档时，勾选「包含游戏存档」。\n"
        + "3. 将数据包传到手机，点「导入游戏数据」，在系统文件选择器中选中它。\n"
        + "导入一次即可；以后只更新程序，不必重新导入。";
    private State state;
    private AndroidLauncherView launcher;

    private static final class State {
        volatile AndroidLauncherActivity owner;
        boolean busy;
        boolean waitingPermission;
        boolean committing;
        int session = -1;
        int percent = -1;
        String installToken;
        String message = "";
        AndroidUpdateClient.UpdateInfo update;
        volatile boolean scanningCrash = true;
        volatile boolean uploadingCrash;
        volatile boolean crashAvailable;
        volatile String crashMessage = "正在检查本地崩溃报告…";
        boolean initialGameFocus = true;
        boolean rescanAfterGame;
        Boolean dataReady;
        boolean dataCheckRunning;
        boolean waitingForDataFile;
        boolean importSaves;

        void show(String text) {
            message = text;
            refreshOwner();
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
        State retained = (State) getLastNonConfigurationInstance();
        state = retained != null ? retained : new State();
        state.owner = this;
        if (saved != null && retained == null) {
            state.session = saved.getInt("session", -1);
            state.waitingPermission = saved.getBoolean("permission", false);
            state.committing = saved.getBoolean("committing", false);
            state.installToken = saved.getString("installToken");
            state.rescanAfterGame = saved.getBoolean("rescanAfterGame", false);
            state.busy = state.waitingPermission || state.committing;
            state.waitingForDataFile = saved.getBoolean("waitingForDataFile", false);
            state.importSaves = saved.getBoolean("importSaves", false);
        }
        launcher = new AndroidLauncherView(this, this::launchGame, this::checkForUpdate,
            this::showDisplaySettings, this::pickData, this::uploadCrashReport);
        setContentView(launcher);
        AndroidLauncherView.enterFullscreen(getWindow());
        String version;
        try { version = getPackageManager().getPackageInfo(getPackageName(), 0).versionName; }
        catch (Exception e) { version = "未知"; }
        launcher.version.setText("版本 " + version);
        refresh();
        if (retained == null) {
            scanCrashReport();
            checkData(false);
        }
        if (INSTALL_RESULT.equals(getIntent().getAction())) handleResult(getIntent());
    }

    @Override protected void onResume() {
        super.onResume();
        if (state.rescanAfterGame) {
            state.rescanAfterGame = false;
            if (!state.scanningCrash) {
                state.scanningCrash = true;
                state.crashMessage = "正在检查本地崩溃报告…";
                scanCrashReport();
            }
        }
        refresh();
    }

    @Override public Object onRetainNonConfigurationInstance() { return state; }

    @Override protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        out.putInt("session", state.session);
        out.putBoolean("permission", state.waitingPermission);
        out.putBoolean("committing", state.committing);
        out.putString("installToken", state.installToken);
        out.putBoolean("rescanAfterGame", state.rescanAfterGame);
        out.putBoolean("waitingForDataFile", state.waitingForDataFile);
        out.putBoolean("importSaves", state.importSaves);
    }

    @Override public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) AndroidLauncherView.hideSystemBars(getWindow());
    }

    private long installedVersion() throws Exception {
        PackageInfo info = getPackageManager().getPackageInfo(getPackageName(), 0);
        return Build.VERSION.SDK_INT >= 28 ? info.getLongVersionCode() : info.versionCode;
    }

    private void refresh() {
        if (isFinishing() || isDestroyed()) return;
        String message = state.message;
        if (message.isEmpty()) {
            if (state.dataReady == null) message = "正在检查游戏数据…";
            else message = state.dataReady ? "游戏数据已就绪。" : "尚未导入完整的游戏数据和界面文件。";
        }
        launcher.status.setText(message);
        launcher.progress.setVisibility(state.busy && !state.committing && !state.waitingPermission
            ? View.VISIBLE : View.GONE);
        launcher.progress.setIndeterminate(state.percent < 0);
        if (state.percent >= 0) launcher.progress.setProgress(state.percent);
        launcher.check.setEnabled(!state.busy && !state.waitingForDataFile);
        launcher.play.setEnabled(!state.busy && !state.scanningCrash && !state.dataCheckRunning &&
            !state.waitingForDataFile);
        launcher.importData.setEnabled(!state.busy && !state.dataCheckRunning && !state.waitingForDataFile);
        launcher.uploadCrash.setVisibility(state.crashAvailable ? View.VISIBLE : View.GONE);
        launcher.uploadCrash.setEnabled(state.crashAvailable && !state.uploadingCrash);
        launcher.crashStatus.setText(state.crashMessage);
        launcher.crashStatus.setVisibility(state.crashMessage.isEmpty() ? View.GONE : View.VISIBLE);
        if (state.initialGameFocus && launcher.play.isEnabled()) {
            state.initialGameFocus = false;
            launcher.play.requestFocus();
        }
    }

    private void scanCrashReport() {
        final State task = state;
        final Context context = getApplicationContext();
        WORKER.execute(() -> {
            try {
                task.crashAvailable = AndroidCrashReporter.prepare(context);
                task.crashMessage = task.crashAvailable
                    ? "可手动上传 PAL4 诊断信息至项目服务器。" : "";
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
                task.crashMessage = "上传失败，请重试：" + detail(e);
            } finally {
                task.uploadingCrash = false;
                task.refreshOwner();
            }
        });
    }

    private void checkForUpdate() {
        if (state.busy) return;
        final State task = state;
        task.busy = true; task.percent = -1; task.show("正在检查更新…");
        WORKER.execute(() -> {
            try {
                AndroidUpdateClient.UpdateInfo found = AndroidUpdateClient.check();
                AndroidLauncherActivity activity = task.owner;
                if (activity == null) { task.busy = false; task.show("检查完成，请重新检查。"); return; }
                activity.runOnUiThread(() -> {
                    if (task.owner == null) { task.busy = false; return; }
                    AndroidLauncherActivity current = task.owner;
                    try {
                        task.busy = false;
                        if (found.versionCode <= current.installedVersion()) {
                            task.show("已是最新版本。"); return;
                        }
                        task.update = found;
                        task.show("发现新版本 " + found.versionName);
                        new AlertDialog.Builder(current).setTitle("发现更新")
                            .setMessage("下载并安装版本 " + found.versionName + "？")
                            .setNegativeButton("取消", (d, w) -> { task.update = null; task.show("已取消更新。"); })
                            .setPositiveButton("下载", (d, w) -> current.downloadUpdate())
                            .setOnCancelListener(d -> { task.update = null; task.show("已取消更新。"); })
                            .show();
                    } catch (Exception e) { task.show("无法读取当前版本：" + detail(e)); }
                });
            } catch (IOException | RuntimeException e) {
                task.busy = false; task.show("检查更新失败：" + detail(e));
            }
        });
    }

    private void downloadUpdate() {
        if (state.busy || state.update == null) return;
        final State task = state;
        final Context context = getApplicationContext();
        task.busy = true; task.percent = 0; task.show("正在下载更新…");
        WORKER.execute(() -> {
            try {
                int id = AndroidUpdateClient.download(context, task.update, value -> {
                    task.percent = Math.max(0, Math.min(100, value));
                    task.show("正在下载并校验更新：" + task.percent + "%");
                });
                task.session = id;
                AndroidLauncherActivity activity = task.owner;
                if (activity == null) {
                    AndroidUpdateClient.abandon(context, id);
                    task.session = -1; task.busy = false; task.show("下载已取消，请重试。");
                } else activity.runOnUiThread(() -> {
                    if (task.owner != null) task.owner.installDownloaded();
                    else {
                        AndroidUpdateClient.abandon(context, id);
                        task.session = -1; task.busy = false; task.show("下载已取消，请重试。");
                    }
                });
            } catch (IOException | RuntimeException e) {
                task.busy = false; task.show("下载更新失败：" + detail(e));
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
        state.show("请在系统安装界面确认更新。");
        Intent callback = new Intent(this, AndroidLauncherActivity.class)
            .setAction(INSTALL_RESULT).setData(Uri.parse(state.installToken))
            .addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP);
        int flags = PendingIntent.FLAG_UPDATE_CURRENT;
        if (Build.VERSION.SDK_INT >= 31) flags |= PendingIntent.FLAG_MUTABLE;
        PendingIntent pending = PendingIntent.getActivity(this, state.session, callback, flags);
        try { AndroidUpdateClient.commit(this, state.session, pending.getIntentSender()); }
        catch (IOException | RuntimeException e) { failInstall("安装更新失败：" + detail(e)); }
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request == PICK_USER_DATA) {
            state.waitingForDataFile = false;
            if (result == RESULT_OK && data != null && data.getData() != null)
                importSelectedData(data.getData());
            else refresh();
            return;
        }
        if (request != INSTALL_PERMISSION || !state.waitingPermission) return;
        state.waitingPermission = false;
        if (getPackageManager().canRequestPackageInstalls()) installDownloaded();
        else failInstall("未获得安装授权，已取消更新。");
    }

    @Override protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        if (INSTALL_RESULT.equals(intent.getAction())) handleResult(intent);
    }

    private void handleResult(Intent intent) {
        int result = intent.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE);
        int id = intent.getIntExtra(PackageInstaller.EXTRA_SESSION_ID, -1);
        if (!state.committing || state.session < 0 || id != state.session ||
            state.installToken == null || !state.installToken.equals(intent.getDataString())) return;
        if (result == PackageInstaller.STATUS_PENDING_USER_ACTION) {
            Intent confirm = intent.getParcelableExtra(Intent.EXTRA_INTENT);
            if (confirm == null) { failInstall("系统未提供安装确认界面。"); return; }
            try { startActivity(confirm); }
            catch (RuntimeException e) { failInstall("无法打开安装确认：" + detail(e)); }
        } else if (result == PackageInstaller.STATUS_SUCCESS) {
            state.session = -1; state.committing = false; state.busy = false;
            state.installToken = null;
            state.show("更新安装成功。");
        } else {
            String message = intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE);
            failInstall("安装未完成" + (message == null ? "。" : "：" + message));
        }
    }

    private void failInstall(String message) {
        if (state.session >= 0) AndroidUpdateClient.abandon(getApplicationContext(), state.session);
        state.session = -1; state.waitingPermission = false; state.committing = false;
        state.installToken = null;
        state.busy = false; state.show(message);
    }

    private String requestedStorage() {
        return getIntent().getStringExtra("storage");
    }

    private void checkData(boolean playWhenReady) {
        State task = state;
        if (task.dataCheckRunning) return;
        task.dataCheckRunning = true;
        refresh();
        Context context = getApplicationContext();
        String location = requestedStorage();
        WORKER.execute(() -> {
            boolean ready = BundledGameData.hasBundle(context) || UserDataPackage.isReady(context, location);
            AndroidLauncherActivity current = task.owner;
            Runnable completed = () -> {
                task.dataCheckRunning = false;
                task.dataReady = ready;
                AndroidLauncherActivity owner = task.owner;
                if (owner == null) return;
                owner.refresh();
                if (!playWhenReady || owner.isFinishing() || owner.isDestroyed()) return;
                if (ready) owner.openGame();
                else owner.showDataRequired();
            };
            if (current != null) current.runOnUiThread(completed);
            else completed.run();
        });
    }

    private void showDataRequired() {
        new AlertDialog.Builder(this).setTitle("需要导入游戏数据")
            .setMessage(DATA_GUIDE)
            .setNegativeButton("稍后", null)
            .setPositiveButton("导入游戏数据", (dialog, which) -> pickData()).show();
    }

    private void pickData() {
        if (state.busy || state.waitingForDataFile || state.dataCheckRunning) return;
        CheckBox saves = new CheckBox(this);
        saves.setText("同时导入数据包里的游戏存档（不会覆盖现有存档）");
        saves.setChecked(false);
        LinearLayout options = new LinearLayout(this);
        options.setOrientation(LinearLayout.VERTICAL);
        int pad = Math.round(24 * getResources().getDisplayMetrics().density);
        options.setPadding(pad, pad / 2, pad, 0);
        options.addView(saves);
        new AlertDialog.Builder(this).setTitle("导入游戏数据")
            .setMessage("请选择自己制作的 .pal4data 文件。若只需要游戏资源，保持下方选项关闭。")
            .setView(options).setNegativeButton("取消", null)
            .setPositiveButton("选择文件", (dialog, which) -> {
                state.importSaves = saves.isChecked();
                state.waitingForDataFile = true;
                refresh();
                Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                pick.addCategory(Intent.CATEGORY_OPENABLE);
                pick.setType("*/*");
                pick.putExtra(Intent.EXTRA_LOCAL_ONLY, true);
                pick.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                try { startActivityForResult(pick, PICK_USER_DATA); }
                catch (RuntimeException e) {
                    state.waitingForDataFile = false;
                    state.show("无法打开系统文件选择器：" + detail(e));
                }
            }).show();
    }

    private void importSelectedData(Uri uri) {
        State task = state;
        if (task.busy) return;
        Context context = getApplicationContext();
        String location = requestedStorage();
        boolean wantSaves = task.importSaves;
        task.busy = true;
        task.percent = -1;
        task.show("正在校验并导入游戏数据，请勿关闭启动器。");
        WORKER.execute(() -> {
            String resultMessage;
            try {
                int[] previous = {-1};
                UserDataPackage.Result result = UserDataPackage.install(context, location, uri, wantSaves, (done, total) -> {
                    if (total <= 0) return;
                    int now = (int) Math.min(99, done * 100 / total);
                    if (now != previous[0]) {
                        previous[0] = now;
                        task.percent = now;
                        task.refreshOwner();
                    }
                });
                resultMessage = "游戏数据已导入，可以开始游戏。";
                if (wantSaves) resultMessage += " 已导入 " + result.savedSlots + " 个存档槽，跳过 " +
                    result.skippedSlots + " 个已有或不完整的存档槽。";
            } catch (IOException | RuntimeException error) {
                resultMessage = "导入未完成：" + detail(error);
            }
            boolean ready = BundledGameData.hasBundle(context) || UserDataPackage.isReady(context, location);
            String message = resultMessage;
            AndroidLauncherActivity current = task.owner;
            Runnable completed = () -> {
                task.dataReady = ready;
                task.busy = false;
                task.percent = -1;
                task.show(message);
            };
            if (current != null) current.runOnUiThread(completed);
            else completed.run();
        });
    }

    private void launchGame() {
        if (state.busy || state.scanningCrash || state.waitingForDataFile) return;
        checkData(true);
    }

    private void openGame() {
        Intent next = new Intent(this, BundledGameData.hasBundle(this)
            ? OfflineInstallActivity.class : VulkanActivity.class);
        if (getIntent().getExtras() != null) next.putExtras(getIntent().getExtras());
        launcher.play.setEnabled(false);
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
        if (state.owner == this) state.owner = null;
        if (isFinishing() && !isChangingConfigurations() && !state.committing && state.session >= 0) {
            AndroidUpdateClient.abandon(getApplicationContext(), state.session);
            state.session = -1;
        }
        super.onDestroy();
    }
}
