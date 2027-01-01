package org.pal4.port;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.ResolveInfo;
import android.net.Uri;
import android.widget.Toast;
import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.UUID;
import org.json.JSONObject;
import org.pal4.port.AndroidEngineSlots.Slot;

/** No writable shared directory or platform library loading. A pin is promoted
 * only after the selected app has returned a matching native session receipt. */
final class EngineHandoff {
    static final String ACTION="org.pal4.port.ENGINE_SLOT_V1";
    static final String V2="org.pal4.port.ENGINE_SLOT_V2";
    static final int REQUEST=53;
    private final Activity owner;
    private boolean preparing;
    private Slot pending;
    private String nonce,lock;
    private boolean probe;

    private final Runnable refresh;
    private String mode, expected;
    EngineHandoff(Activity owner) { this(owner,()->{}); }
    EngineHandoff(Activity owner,Runnable refresh) { this.owner=owner; this.refresh=refresh; }
    boolean selected(){return !state().getString("current","").isEmpty();}

    private boolean switchPin(String next,String previous) {
        SharedPreferences prefs=state();
        String old=prefs.getString("current",null),back=prefs.getString("previous",null);
        if(prefs.edit().putString("current",next).putString("previous",previous).commit())return true;
        // SharedPreferences updates its in-memory map even on a failed disk write.
        prefs.edit().putString("current",old).putString("previous",back).commit();
        return false;
    }

    private SharedPreferences state() {
        return owner.getSharedPreferences("pal4_engine_binding",Context.MODE_PRIVATE);
    }

    private String pin(Slot slot,String branch)throws Exception {
        return new JSONObject().put("package",slot.packageName).put("certificate",slot.certificate)
                .put("lock",lock).put("branch",branch).put("abi",slot.abi).put("version",slot.minVersion).toString();
    }

    private Slot unpack(String value)throws Exception {
        JSONObject item=new JSONObject(value);
        long version=item.getLong("version");
        return new Slot(item.getString("package"),item.getString("certificate"),
                        item.getString("abi"),version,version);
    }

    private void notifyUser(String message) {
        if(!owner.isFinishing() && !owner.isDestroyed())
            Toast.makeText(owner,message,Toast.LENGTH_LONG).show();
    }

    boolean busy() { return preparing || pending!=null; }

    void menu(Runnable install) {
        if (busy()) { notifyUser("正在验证引擎，请稍候"); return; }
        ArrayList<String> labels=new ArrayList<>();
        ArrayList<Runnable> commands=new ArrayList<>();
        String current=state().getString("current","");
        String previous=state().getString("previous","");
        String active="内置引擎";
        try { if(!current.isEmpty())active=unpack(current).packageName; }
        catch(Exception e){ active="配置损坏，请回到内置引擎"; }
        labels.add("使用内置引擎");
        commands.add(()->{
            if (!current.isEmpty() && !switchPin(null,current))
                notifyUser("引擎配置保存失败");
            else { refresh.run();notifyUser("已选择内置引擎"); }
        });
        if (!previous.isEmpty() && !previous.equals(current)) {
            labels.add("回退并重新验证上一引擎");
            commands.add(()->{
                try { begin(unpack(previous),"probe",previous); } catch(Exception e) { notifyUser(e.getMessage()); }
            });
        }
        for(ResolveInfo info:owner.getPackageManager().queryIntentActivities(new Intent(ACTION),0)){
            if(info.activityInfo==null || !AndroidEngineSlots.ENTRY.equals(info.activityInfo.name))continue;
            String name=info.activityInfo.packageName;
            if(name.equals(owner.getPackageName()) || name.equals("org.pal4.port"))continue;
            labels.add("验证并选择  "+name);
            commands.add(()->confirm(name));
        }
        labels.add("从本地 APK 更新当前应用");
        commands.add(install);
        new AlertDialog.Builder(owner).setTitle("引擎 · "+active)
            .setItems(labels.toArray(new String[0]),(d,i)->commands.get(i).run())
            .setNegativeButton("取消",null).show();
    }

    private void confirm(String name) {
        try {
            Slot slot=AndroidEngineSlots.installed(owner,name);
            new AlertDialog.Builder(owner).setTitle("信任独立引擎并试启？")
                .setMessage(name+" · "+slot.minVersion+" · ABI "+slot.abi+
                    "\n证书 SHA-256\n"+slot.certificate+
                    "\n请核对发布者指纹。对方可读取已启用的包和配置，不能读取本应用的存档。"+
                    "游戏素材需在目标应用单独导入。试启通过后才切换。")
                .setPositiveButton("信任并验证",(d,i)->begin(slot,true))
                .setNegativeButton("取消",null).show();
        } catch(IOException e) { notifyUser(e.getMessage()); }
    }

    boolean playSelected() { return playSelected(false); }
    boolean playSelected(boolean resume) {
        if(busy()){ notifyUser("正在等待引擎回执"); return true; }
        String current=state().getString("current","");
        if(current.isEmpty())return false;
        try { begin(unpack(current),resume?"continue":"play",current); }
        catch(Exception e) { failed(e.getMessage(),false); }
        return true;
    }

    private void failed(String reason,boolean testing) {
        android.util.Log.w("PAL4Mods",(testing?"engine.probe.failed: ":"engine.play.failed: ")+reason);
        if(!testing && !state().edit().remove("current").commit()){
            notifyUser("引擎验证失败，无法保存回退选择："+reason);
            return;
        }
        refresh.run();
        notifyUser((testing?"试启失败，保留原引擎：":"启动失败，已切回内置引擎：")+reason);
    }

    void begin(Slot slot,boolean testing) {
        begin(slot,testing?"probe":"play",testing?"":state().getString("current",""));
    }

    private void begin(Slot slot,String operation,String binding) {
        boolean testing="probe".equals(operation);
        if(busy())return;
        preparing=true;
        String token=UUID.randomUUID().toString().replace("-","");
        Context app=owner.getApplicationContext();
        new Thread(()->{
            boolean verified=false;
            try {
                AndroidEngineSlots.verify(app,slot);
                verified=true;
                AndroidMods.prepareLaunch(app,false);
                File live=new File(app.getFilesDir(),"mods/live");
                String digest=AndroidPlan.check(live);
                JSONObject bindingData=binding.isEmpty()?new JSONObject():new JSONObject(binding);
                String branch=bindingData.optString("branch","");
                if(!binding.isEmpty() && (!digest.equals(bindingData.optString("lock","")) ||
                        !branch.matches("[0-9a-f]{64}")))
                    throw new IOException("请恢复对应 MOD 配置或重新验证当前引擎，原分支未变");
                if(!testing && branch.isEmpty())throw new IOException("请先试启验证此配置");
                Uri uri=EngineSnapshotProvider.issue(app,slot.packageName,token,live);
                Intent request=new Intent(V2,uri).putExtra("mode",operation).putExtra("branch",branch)
                    .setComponent(new ComponentName(slot.packageName,AndroidEngineSlots.ENTRY))
                    .putExtra("nonce",token).putExtra("lock",digest).putExtra("probe",testing);
                owner.runOnUiThread(()->{
                    preparing=false;
                    try {
                        if(owner.isDestroyed() || owner.isFinishing())throw new IOException("启动器已关闭");
                        AndroidEngineSlots.verify(app,slot);
                        pending=slot; mode=operation; expected=branch; nonce=token; lock=digest; probe=testing;
                        owner.startActivityForResult(request,REQUEST);
                    } catch(Exception e) {
                        pending=null;
                        EngineSnapshotProvider.revoke(app,token);
                        try { AndroidEngineSlots.verify(app,slot); notifyUser("未启动，保留原选择："+e.getMessage()); }
                        catch(IOException stale){failed(stale.getMessage(),testing);}
                    }
                });
            } catch(Exception e) {
                EngineSnapshotProvider.revoke(app,token);
                boolean invalid=!verified;
                owner.runOnUiThread(()->{
                    preparing=false;
                    if(invalid)failed(e.getMessage(),testing);
                    else notifyUser("交接未提交："+e.getMessage());
                });
            }
        },"engine-handoff").start();
    }

    void complete(int result,Intent data) {
        if(pending==null)return;
        try {
            AndroidEngineSlots.verify(owner,pending);
            if(result!=Activity.RESULT_OK || data==null || data.getBooleanExtra("probe",!probe)!=probe
                    || !nonce.equals(data.getStringExtra("nonce"))
                    || !lock.equals(data.getStringExtra("lock")))
                throw new IOException(data!=null && data.hasExtra("reason")?
                                      data.getStringExtra("reason"):"未收到有效引擎回执");
            String branch=data.getStringExtra("branch");
            if(!mode.equals(data.getStringExtra("mode")) || branch==null || !branch.matches("[0-9a-f]{64}")
                    || (!expected.isEmpty() && !branch.equals(expected)))throw new IOException("引擎模式或分支回执不一致");
            if(probe){
                AndroidEngineSlots.trust(owner,pending);
                String next=pin(pending,branch),current=state().getString("current","");
                if(!next.equals(current) && !switchPin(next,current))throw new IOException("选择未保存");
                notifyUser("验证成功，已选择 "+pending.packageName);
                android.util.Log.i("PAL4Mods","engine.probe.ready package="+pending.packageName+" lock="+lock);
            } else {
                android.util.Log.i("PAL4Mods","engine.play.ready mode="+mode+" package="+pending.packageName+
                        " lock="+lock+" branch="+branch);
            }
        } catch(Exception e) {
            android.util.Log.w("PAL4Mods","engine.handoff.failed mode="+mode+" package="+pending.packageName);
            try { AndroidEngineSlots.verify(owner,pending);notifyUser("交接未确认，保留原选择："+e.getMessage()); }
            catch(IOException stale) { failed(stale.getMessage(),probe); }
        }
        finally {
            EngineSnapshotProvider.revoke(owner,nonce);
            pending=null; nonce=null; lock=null; refresh.run();
        }
    }
}
