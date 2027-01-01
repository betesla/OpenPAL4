package org.pal4.port;
import android.app.Instrumentation;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Iterator;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import org.json.JSONObject;

/** Explicitly isolated, debuggable test package; never accepts arbitrary paths. */
public final class ReplaySetup extends Instrumentation {
 private Bundle args;
 @Override public void onCreate(Bundle args){super.onCreate(args);this.args=args;start();}
 @Override public void onStart(){Bundle result=new Bundle();
  try {
   Context app=getTargetContext();String pkg=app.getPackageName();
   if(!pkg.equals("org.pal4.port.vkmods.library") || (app.getApplicationInfo().flags & android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE)==0)
    throw new IllegalStateException("Dedicated debuggable P10 lab APK required");
   if("stageui".equals(args.getString("run"))){
    Path files=app.getFilesDir().toPath();
    Path base=app.getExternalFilesDir(null).toPath().resolve("PAL4/ui");
    Files.createDirectories(base);
    String hash=AndroidModFiles.digest(args.getString("hash"));
    Path out=base.resolve("rmlui");
    if(!Files.exists(out)){
     Path temp=Files.createTempDirectory(base,"staging-");
     try(ZipInputStream zip=new ZipInputStream(Files.newInputStream(files.resolve(hash+".zip")))){
      ZipEntry index=zip.getNextEntry();
      if(index==null || !"deployment.json".equals(index.getName()) ||
         !hash.equals(AndroidModFiles.copy(zip,temp.resolve("deployment.json"),4<<20)))
          throw new IllegalStateException("UI catalog mismatch");
      JSONObject members=AndroidModFiles.readJson(temp.resolve("deployment.json")).getJSONObject("members");
      int count=members.length();
      for(ZipEntry entry;(entry=zip.getNextEntry())!=null;){
       String path=entry.getName();
       Path target=temp.resolve(path).normalize();
       if(!target.startsWith(temp) || target.equals(temp) || path.contains("..") ||
          Files.exists(target) || !members.has(path))throw new IllegalStateException("Bad UI member");
       Files.createDirectories(target.getParent());
       if(!members.getString(path).equals(AndroidModFiles.copy(zip,target,64<<20)))
           throw new IllegalStateException("UI checksum mismatch: "+path);
       members.remove(path);
      }
      if(count==0 || members.length()!=0)throw new IllegalStateException("Incomplete UI");
     }
     Files.move(temp,out);
    }
    try(java.io.InputStream source=Files.newInputStream(out.resolve("deployment.json"))){
     if(!hash.equals(AndroidModFiles.copy(source,null,4<<20)))throw new IllegalStateException("UI changed");
    }
    result.putString("receipt","PASS verified UI "+hash);
    finish(-1,result);return;
   }
   if("provision".equals(args.getString("run"))){
    // The app, not adb shell, must own every directory on scoped storage.
    Path root=app.getExternalFilesDir(null).toPath().resolve("PAL4");
    Files.createDirectory(root);
    for(String dir:new String[]{"save","gamedata/Common","gamedata/cursor","gamedata/Music",
            "gamedata/PALWorld/CombatWorld","gamedata/PALSound"})Files.createDirectories(root.resolve(dir));
    result.putString("receipt","PASS private directories prepared");
    finish(-1,result);return;
   }
   String run=args.getString("run");if(run==null || !run.matches("[0-9a-f]{32}"))throw new IllegalStateException("Invalid run");
   Path transfers=AndroidModFiles.directory(app.getFilesDir().toPath(),"replay-input");
   Path stage=AndroidModFiles.directory(transfers,run);
   Path game=app.getExternalFilesDir(null).toPath().resolve("PAL4/gamedata");
   result.putString("data",game+" directory="+Files.isDirectory(game)+" read="+Files.isReadable(game)+
       " write="+Files.isWritable(game)+" CPK="+Files.isReadable(game.resolve("database.cpk")));
   Path marker=stage.resolve("fixture.json");JSONObject spec=AndroidModFiles.readJson(marker);
   JSONObject trust=spec.getJSONObject("trust"),profile=spec.getJSONObject("profile");
   // This host may opt into retiring just its transient copies. A UUID from a
   // previous run cannot authorize a new one. Keep inputs, slots and receipts.
   boolean consume=run.equals(spec.optString("consumeUploads","")) &&
           run.matches("[0-9a-f]{12}4[0-9a-f]{3}[89ab][0-9a-f]{15}");
   long consumed=0;
   if(spec.optBoolean("route",false)){
    Path out=app.getFilesDir().toPath().resolve("vk-routes").resolve(run);
    Files.createDirectories(out.resolve("save"));
    for(String name:new String[]{"inputs.txt","waypoints.txt","0.dat"}){
     Path source=stage.resolve(name);
     AndroidModFiles.regular(source);
     Files.copy(source,out.resolve(name.equals("0.dat")?"save/0.dat":name));
    }
   }
   AndroidMods.State state=AndroidMods.initialize(app);
   String base=profile.getString("base");
   if(!state.installed.containsKey(base) || !state.installed.get(base).key.equals(trust.getString(base)))
      throw new IllegalStateException("Bundled base does not match fixture signer");
   String expected=spec.getString("baseHash");
   AndroidMods.Item installed=state.installed.get(base);
   if(!expected.equals(installed.sha256)){
    if(!installed.system || !installed.verified)throw new IllegalStateException("Not a verified lab base");
    AndroidMods.Preview update=AndroidMods.preview(app,base,null);
    try{
     if(!update.system || !update.sha256.equals(expected) || !update.key.equals(installed.key))
       throw new IllegalStateException("Fixture does not match the APK's built-in base");
     // Use the manager's normal transactional upgrade and rollback history.
     state=AndroidMods.confirm(app,update);
     if(!state.installed.get(base).verified || !expected.equals(state.installed.get(base).sha256))
       throw new IllegalStateException("Base upgrade was not committed");
     result.putString("baseUpgrade",installed.version+" -> "+update.version);
    }finally{AndroidMods.cancel(update);}
   }
   for(Iterator<String> it=trust.keys();it.hasNext();){String id=it.next();if(!id.equals(base))AndroidMods.trust(app,id,trust.getString(id));}
   // Stage the lab's offline blocks. Never overwrite a repository object.
   // The normal manager still verifies each descriptor and the complete batch.
   JSONObject blocks=spec.getJSONObject("blocks");
   if(blocks.length()>0){
    Path cache=AndroidModFiles.directory(app.getFilesDir().toPath().resolve("mods"),"store");
    for(Iterator<String> it=blocks.keys();it.hasNext();){
     String hash=AndroidModFiles.digest(it.next());
     Path src=stage.resolve(hash),target=cache.resolve(hash);
     int size=blocks.getInt(hash);
     if(size<1 || size>(8<<20))throw new IllegalStateException("Block size mismatch");
     if(Files.exists(target)){
      AndroidModFiles.regular(target);
      try(java.io.InputStream existing=Files.newInputStream(target)){
       if(Files.size(target)!=size || !hash.equals(AndroidModFiles.copy(existing,null,8<<20)))
        throw new IllegalStateException("Existing block is corrupt");
      }
      continue;
     }
     AndroidModFiles.regular(src);
     if(Files.size(src)!=size)throw new IllegalStateException("Block size mismatch");
     Path pending=Files.createTempFile(cache,"incoming-",".part");
     try(java.io.InputStream input=Files.newInputStream(src)){
      if(!hash.equals(AndroidModFiles.copy(input,pending,size)))throw new IllegalStateException("Block hash mismatch");
      Files.move(pending,target);
     }finally{Files.deleteIfExists(pending);}
     // A verified permanent copy now exists. Don't accumulate a second
     // complete texture/animation library in the instrumentation inbox.
     if(consume){Files.delete(src);consumed+=size;}
    }
   }
   ArrayList<AndroidMods.Preview> batch=new ArrayList<>();
   for(Iterator<String> it=trust.keys();it.hasNext();){String id=it.next();if(id.equals(base))continue;
    AndroidModFiles.id(id);Path path=stage.resolve(id+".p4mod");AndroidModFiles.regular(path);
    AndroidMods.Preview preview=AndroidMods.previewFile(app,path.toFile());
    if(!preview.id.equals(id))throw new IllegalStateException("fixture owner mismatch");batch.add(preview);
   }
   if(!batch.isEmpty())AndroidMods.confirmBatch(app,batch);
   state=AndroidMods.apply(app,profile);AndroidMods.prepareLaunch(app,false);
   Path live=app.getFilesDir().toPath().resolve("mods/live");
   String lock=AndroidPlan.check(live.toFile());
   if(!state.profile.toString().equals(profile.toString()))throw new IllegalStateException("profile mismatch");
   if(consume){
    for(AndroidMods.Preview preview:batch){
     AndroidMods.Item item=state.installed.get(preview.id);
     if(item==null || !item.verified || !item.sha256.equals(preview.sha256))continue;
     Path file=stage.resolve(preview.id+".p4mod");
     AndroidModFiles.regular(file);
     long bytes=Files.size(file);
     if(bytes<1 || bytes>Integer.MAX_VALUE)continue;
     try(java.io.InputStream source=Files.newInputStream(file)){
      if(!item.sha256.equals(AndroidModFiles.copy(source,null,(int)bytes)))continue;
     }
     Files.delete(file);consumed+=bytes;
    }
    result.putString("consumedUploadBytes",Long.toString(consumed));
   }
   result.putString("receipt","PASS replay prepared lock="+lock);result.putString("lock",lock);
   finish(-1,result);
  }catch(Throwable failure){result.putString("failure",android.util.Log.getStackTraceString(failure));finish(0,result);}
 }
}
