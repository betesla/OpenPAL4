package org.pal4.port;
import android.app.Instrumentation;
import android.content.Context;
import android.content.ContextWrapper;
import android.os.Bundle;
import java.io.BufferedReader;
import java.io.File;
import java.io.InputStreamReader;
import java.nio.file.Files;
import java.nio.file.Path;
import org.json.JSONObject;

/** P8 isolated instrumentation: never opens the target application's player saves. */
public final class ModContentP8Contract extends Instrumentation {
    @Override public void onCreate(Bundle args){super.onCreate(args);start();}
    @Override public void onStart(){
        Bundle result=new Bundle();Process child=null;
        try {
            Context target=getTargetContext();
            if(!"org.pal4.port.vkmods.p8".equals(target.getPackageName()))throw new AssertionError("wrong target");
            Path sandbox=Files.createTempDirectory(target.getCacheDir().toPath(),"p8-content-contract-");
            Path files=Files.createDirectory(sandbox.resolve("files")),cache=Files.createDirectory(sandbox.resolve("cache"));
            Context isolated=new ContextWrapper(target){@Override public File getFilesDir(){return files.toFile();}@Override public File getCacheDir(){return cache.toFile();}};
            AndroidMods.initialize(isolated);
            Path snapshot=Files.createDirectory(sandbox.resolve("snapshot"));AndroidContentSnapshotContract.run(snapshot);
            Path store=files.resolve("mods/store");Files.createDirectories(store);
            String orphan="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";Path orphanFile=store.resolve(orphan);Files.write(orphanFile,new byte[]{1,2,3});
            JSONObject before=AndroidMods.collectUnusedBlocks(isolated,true);
            if(before.getJSONArray("files").length()!=1 || !Files.exists(orphanFile))throw new AssertionError("dry run changed cache");
            try(AndroidContentLease reader=AndroidContentLease.player(isolated);AndroidContentLease nested=AndroidContentLease.player(isolated)) {
                try{AndroidMods.collectUnusedBlocks(isolated,false);throw new AssertionError("collector ignored player lease");}
                catch(java.io.IOException expected) {if(!Files.exists(orphanFile))throw new AssertionError("lease lost cache");}
            }
            // Exercise kernel locking in a genuinely distinct app_process, not just JVM overlap detection.
            Path lock=files.resolve("mods/.content-lease");
            ProcessBuilder process=new ProcessBuilder("/system/bin/app_process","/system/bin","org.pal4.port.LeaseProcessProbe",lock.toString());
            process.environment().put("CLASSPATH",getContext().getPackageCodePath());process.redirectErrorStream(true);child=process.start();
            BufferedReader output=new BufferedReader(new InputStreamReader(child.getInputStream(),java.nio.charset.StandardCharsets.UTF_8));
            long until=android.os.SystemClock.elapsedRealtime()+10000;
            while(!output.ready() && child.isAlive() && android.os.SystemClock.elapsedRealtime()<until)Thread.sleep(25);
            if(!output.ready() || !"LOCKED".equals(output.readLine()))throw new AssertionError("cross-process reader did not lock");
            try{AndroidMods.collectUnusedBlocks(isolated,false);throw new AssertionError("cross-process reader not protected");}
            catch(java.io.IOException expected){if(!Files.exists(orphanFile))throw new AssertionError("cross-process lease lost cache");}
            child.getOutputStream().write(1);child.getOutputStream().flush();
            if(!child.waitFor(10,java.util.concurrent.TimeUnit.SECONDS) || child.exitValue()!=0)throw new AssertionError("reader did not terminate");child=null;
            JSONObject removed=AndroidMods.collectUnusedBlocks(isolated,false);
            if(removed.getJSONArray("files").length()!=1 || Files.exists(orphanFile))throw new AssertionError("unreferenced block not collected");
            result.putString("receipt","PASS p8 immutable=ok shared=ok crossprocess=ok gc=ok");finish(-1,result);
        }catch(Throwable failure){if(child!=null)child.destroyForcibly();result.putString("failure",android.util.Log.getStackTraceString(failure));finish(0,result);}
    }
}
