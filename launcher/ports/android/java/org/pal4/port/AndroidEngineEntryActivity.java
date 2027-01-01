package org.pal4.port;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Bundle;
import org.json.JSONObject;
import java.io.File;
import java.io.IOException;

/** The receiving APK is never allowed to reinterpret an arbitrary external
 * intent as SDL arguments. Only this activity creates an internal trial. */
public final class AndroidEngineEntryActivity extends Activity {
    private String caller, nonce, lock, mode, branch, callerCert;
    private EngineCampaign campaign;
    private final EngineTrialExit exit = new EngineTrialExit();
    private boolean cleanShutdown;
    private File trial;
    private boolean started, left, cancelled;
    private volatile boolean abandoned;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        Intent request = getIntent();
        caller = getCallingPackage();
        nonce = request.getStringExtra("nonce");
        lock = request.getStringExtra("lock");
        mode = request.getStringExtra("mode");
        if (!EngineHandoff.V2.equals(request.getAction()) ||
                !("probe".equals(mode)||"play".equals(mode)||"continue".equals(mode)) ||
                "probe".equals(mode)!=request.getBooleanExtra("probe",false)) {
            fail(new IOException("不支持此引擎交接版本或模式")); return;
        }
        if (!BuildConfig.MOD_MANAGER || state != null || caller == null || caller.equals(getPackageName())
                || request.getData() == null || !request.hasExtra("probe")
                || nonce == null || !nonce.matches("[0-9a-f]{32}")
                || lock == null || !lock.matches("[0-9a-f]{64}")) {
            finish();
            return;
        }
        try { callerCert=certificate(caller); }
        catch(Exception e) { fail(e);return; }
        // Same-signer companion builds are trusted by their publisher.
        // A different APK cannot self-approve access to a user's local game.
        if (getPackageManager().checkSignatures(getPackageName(), caller) == PackageManager.SIGNATURE_MATCH) {
            receive();
        } else {
            new AlertDialog.Builder(this).setTitle("接受外部 MOD 配置？")
                .setMessage("来源应用：" + caller + "\n签名：" + callerCert + "\n操作：" + mode + "\n配置锁：" + lock +
                    "\n仅当你独立信任该应用与 MOD 来源时继续。不会导入对方的存档。")
                .setPositiveButton("仅本次", (dialog, which) -> receive())
                .setNegativeButton("拒绝", (dialog, which) -> finish())
                .setOnCancelListener(dialog -> finish()).show();
        }
    }

    @SuppressWarnings("deprecation")
    private String certificate(String name)throws Exception {
        boolean modern=android.os.Build.VERSION.SDK_INT>=28;
        android.content.pm.PackageInfo info=getPackageManager().getPackageInfo(name,
                modern?PackageManager.GET_SIGNING_CERTIFICATES:PackageManager.GET_SIGNATURES);
        android.content.pm.Signature[] signatures=modern && info.signingInfo!=null?
                info.signingInfo.getApkContentsSigners():info.signatures;
        if(signatures==null || signatures.length!=1)throw new IOException("需要唯一应用签名");
        byte[] bytes=java.security.MessageDigest.getInstance("SHA-256").digest(signatures[0].toByteArray());
        StringBuilder text=new StringBuilder();
        for(byte b:bytes)text.append(String.format(java.util.Locale.ROOT,"%02x",b&255));
        return text.toString();
    }

    private void prepare(File snapshot)throws Exception {
        if(!callerCert.equals(certificate(caller)))throw new IOException("交接期间调用方变化");
        JSONObject config=AndroidModFiles.readJson(new File(snapshot,"lock.json").toPath());
        JSONObject trust=AndroidModFiles.readJson(new File(snapshot,"trust.json").toPath());
        java.util.TreeMap<String,String> signers=new java.util.TreeMap<>();
        java.util.Iterator<String> ids=config.getJSONObject("packages").keys();
        while(ids.hasNext()){
            String id=ids.next();
            signers.put(id,trust.getString(id));
        }
        java.util.ArrayList<String> identity=new java.util.ArrayList<>(java.util.Arrays.asList("slot-v2",
                caller,callerCert,getPackageName(),certificate(getPackageName()),
                String.valueOf(BuildConfig.VERSION_CODE),"1.0.0",lock));
        for(java.util.Map.Entry<String,String> signer:signers.entrySet()){
            identity.add(signer.getKey());identity.add(signer.getValue());
        }
        branch=EngineCampaign.digest(identity.toArray(new String[0]));
        String expected=getIntent().getStringExtra("branch");
        if(!branch.equals(expected) && !("probe".equals(mode) && "".equals(expected)))
            throw new IOException("引擎私有分支身份不符，请重新试启");
        if(!"probe".equals(mode)){
            campaign=EngineCampaign.checkout(snapshot.toPath().toRealPath(),branch);
            if("continue".equals(mode)){
                if(!"pal4.base".equals(config.getString("base")))
                    throw new IOException("当前独立世界不支持继续后台进度");
                File selected=BackgroundSave.activeRoot(new File(snapshot.getCanonicalFile(),"save"),
                        config.optString("saveBranch",""));
                if(!BackgroundSave.available(selected))throw new IOException("该引擎的当前配置没有可恢复进度");
            }
        }
        // The snapshot reader rejects these names on the wire. Only this receiver writes them.
        JSONObject request=new JSONObject().put("schema",2).put("nonce",nonce).put("lock",lock)
                .put("mode",mode).put("branch",branch);
        java.nio.file.Files.write(new File(snapshot,"handoff.json").toPath(),
                request.toString().getBytes(java.nio.charset.StandardCharsets.UTF_8),
                java.nio.file.StandardOpenOption.CREATE_NEW,java.nio.file.StandardOpenOption.WRITE);
    }

    private void receive() {
        new Thread(() -> {
            File snapshot = null;
            try {
                snapshot = EngineSnapshotReader.receive(this, caller, getIntent().getData(), nonce);
                if (!lock.equals(AndroidPlan.check(snapshot))) throw new IOException("接收端配置锁不一致");
                prepare(snapshot);
                final File ready = snapshot;
                runOnUiThread(() -> {
                    if (abandoned || isFinishing()) { release(); return; }
                    try {
                        trial = ready;
                        boolean probe = getIntent().getBooleanExtra("probe", true);
                        Intent intent = VulkanActivity.trialIntent(this, nonce, lock, probe);
                        started = true;
                        startActivity(intent);
                    } catch (Exception e) {
                        if (started) VulkanActivity.cancelTrial(this, nonce);
                        started = false;
                        fail(e);
                    }
                });
            } catch (Exception e) {
                if (snapshot != null) release();
                runOnUiThread(() -> fail(e));
            }
        }, "engine-receive").start();
    }

    private void fail(Exception error) {
        android.util.Log.e("PAL4Mods","engine.handoff.failed",error);
        cancelled = true;
        setResult(RESULT_CANCELED, new Intent().putExtra("reason",String.valueOf(error.getMessage())));
        finish();
    }

    @Override protected void onPause() {
        if (started) {
            left = true;
            exit.pause();
        }
        super.onPause();
    }

    @Override protected void onResume() {
        super.onResume();
        if (started && left && !cancelled) dispatch(exit.resume(), getTaskId());
    }

    void trialClosed(int expectedTask, boolean foregroundExit, boolean clean) {
        cleanShutdown = clean;
        dispatch(exit.shutdown(foregroundExit), expectedTask);
    }

    private void dispatch(EngineTrialExit.Action action, int expectedTask) {
        switch (action) {
            case VERIFY: new Thread(this::finishReceipt, "engine-receipt").start(); break;
            case DISCARD: new Thread(this::release, "engine-cleanup").start(); break;
            case RESTORE_TASK: restoreTrialTask(expectedTask); break;
            case WAIT: break;
        }
    }

    private void finishReceipt() {
        try {
            if (!cleanShutdown) throw new IOException("引擎未能安全释放会话资源");
            JSONObject receipt = AndroidModFiles.readJson(new File(trial,"health.json").toPath());
            boolean probe = "probe".equals(mode);
            if (receipt.getInt("schema") != 2 || !"complete".equals(receipt.getString("status"))
                    || !branch.equals(receipt.getString("branch")) || !mode.equals(receipt.getString("mode"))
                    || receipt.getBoolean("probeOnly") != probe
                    || !nonce.equals(receipt.getString("nonce")) || !lock.equals(receipt.getString("lockSha256")))
                throw new IOException("未收到与本次配置相符的宿主回执");
            if(abandoned || !callerCert.equals(certificate(caller)))throw new IOException("引擎授权已失效");
            if(!probe)campaign.commit();
            runOnUiThread(()->{
                setResult(RESULT_OK, new Intent().putExtra("nonce",nonce).putExtra("lock",lock)
                        .putExtra("probe",probe).putExtra("mode",mode).putExtra("branch",branch));
                finish();
            });
        } catch (Exception e) { runOnUiThread(()->fail(e)); }
        finally { release(); }
    }

    // Called only by the in-process SDL owner after a foreground trial is
    // closed and its native resources and content lease have been released.
    private void restoreTrialTask(int expectedTask) {
        runOnUiThread(() -> {
            if (abandoned || cancelled || !started || !left || isFinishing() || isDestroyed()
                    || trial == null || getTaskId() != expectedTask || hasWindowFocus()) return;
            try {
                android.app.ActivityManager manager =
                        (android.app.ActivityManager) getSystemService(ACTIVITY_SERVICE);
                if (manager == null) throw new IOException("任务管理器不可用");
                // AppTask is limited to tasks associated with this app. A
                // cross-app receiver task may not appear in that list; use
                // the normal reorder permission only for the captured task.
                android.app.ActivityManager.AppTask target = null;
                for (android.app.ActivityManager.AppTask task : manager.getAppTasks()) {
                    android.app.ActivityManager.RecentTaskInfo info = task.getTaskInfo();
                    if (info != null && info.id == expectedTask) {
                        if (target != null) throw new IOException("任务身份不唯一");
                        target = task;
                    }
                }
                if (target != null) target.moveToFront();
                else manager.moveTaskToFront(expectedTask, android.app.ActivityManager.MOVE_TASK_NO_USER_ACTION);
            } catch (Exception error) {
                // Never issue a successful receipt on a failed task transition.
                android.util.Log.e("PAL4Mods", "engine.return.task.failed", error);
            }
        });
    }

    private void release() {
        try { EngineSnapshotReader.release(this, nonce); }
        catch (IOException e) { android.util.Log.w("PAL4Mods","trial cleanup failed",e); }
    }

    @Override protected void onDestroy() {
        abandoned = true;
        if (started) dispatch(exit.abandon(), getTaskId());
        else if (trial != null) new Thread(this::release, "engine-cleanup").start();
        super.onDestroy();
    }
}
