package org.pal4.port;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.os.Bundle;
import android.os.SystemClock;
import android.util.Log;
import org.json.JSONObject;
import java.io.IOException;
import java.util.concurrent.atomic.AtomicBoolean;

/** Exercise an actual second APK and its native VM. Private test installation only. */
public final class ModEngineContract extends Instrumentation {
    private static final String TARGET="org.pal4.port.vkmods.slot";
    private void probe(AndroidLauncherActivity launcher,AndroidEngineSlots.Slot slot,boolean test) throws Exception {
        AtomicBoolean busy=new AtomicBoolean(true);
        runOnMainSync(()->launcher.engines.begin(slot,test));
        long deadline=SystemClock.elapsedRealtime()+120000;
        while (busy.get()) {
            if(SystemClock.elapsedRealtime()>deadline) throw new IOException("Engine handoff timeout");
            SystemClock.sleep(200);
            runOnMainSync(()->busy.set(launcher.engines.busy()));
        }
    }

    @Override public void onCreate(Bundle args){ super.onCreate(args); start(); }
    @Override public void onStart(){
        Bundle report=new Bundle();
        try {
            Context app=getTargetContext();
            if (!"org.pal4.port.vkmods".equals(app.getPackageName()))
                throw new IOException("Only for the private MOD test app");
            SharedPreferences prefs=app.getSharedPreferences("pal4_engine_binding",0);
            SharedPreferences trusted=app.getSharedPreferences("pal4_engine_slots",0);
            if (!prefs.getAll().isEmpty() || !trusted.getAll().isEmpty())
                throw new IOException("Use an isolated AVD with no engine choices");
            AndroidEngineSlots.Slot actual=AndroidEngineSlots.installed(app,TARGET);
            if(app.getPackageManager().checkSignatures(app.getPackageName(),TARGET)!=
                    android.content.pm.PackageManager.SIGNATURE_MATCH)
                throw new IOException("Test companion must use the same development signer");
            AndroidLauncherActivity launcher=(AndroidLauncherActivity)startActivitySync(
                new Intent(app,AndroidLauncherActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            try {
                AndroidMods.prepareLaunch(app,false);
                String lock=AndroidPlan.check(new java.io.File(app.getFilesDir(),"mods/live"));
                String branch=null;
                for(int i=0;i<2;i++){
                    probe(launcher,actual,true);
                    String binding=prefs.getString("current","");
                    if(binding.isEmpty() || !new JSONObject(binding).getString("package").equals(TARGET))
                        throw new IOException("Native trial did not promote companion engine, attempt "+i);
                    JSONObject identity=new JSONObject(binding);
                    String key=identity.getString("branch");
                    if(!lock.equals(identity.getString("lock")) || !key.matches("[0-9a-f]{64}") ||
                            (branch!=null && !key.equals(branch)))throw new IOException("Unstable engine branch identity");
                    branch=key;
                    // Force the second probe to republish instead of observing the first binding.
                    if(i==0 && !prefs.edit().remove("current").commit())throw new IOException("reset");
                }
                String before=prefs.getString("current","");
                AndroidEngineSlots.Slot mismatch=new AndroidEngineSlots.Slot(TARGET,actual.certificate,
                        actual.abi,actual.minVersion+1,actual.minVersion+1);
                probe(launcher,mismatch,true);
                if(!before.equals(prefs.getString("current","")))throw new IOException("bad trial displaced active engine");
                probe(launcher,mismatch,false);
                if(prefs.contains("current"))throw new IOException("stale identity failed to restore built-in engine");
                report.putString("real_engine_slot","PASS");
                report.putString("lock",lock);
                report.putString("branch",branch);
                report.putString("certificate",actual.certificate);
            } finally {
                runOnMainSync(launcher::finish);
                prefs.edit().clear().commit();
                trusted.edit().clear().commit();
            }
            finish(Activity.RESULT_OK,report);
        } catch(Throwable e){
            report.putString("failure",Log.getStackTraceString(e));
            finish(Activity.RESULT_CANCELED,report);
        }
    }
}
