package org.pal4.port;
import android.app.Instrumentation;
import android.content.Context;
import android.content.ContextWrapper;
import android.os.Bundle;
import java.io.File;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import org.json.JSONObject;

/** Instrumentation only against a private test APK and fresh sandbox. */
public final class WardrobeContract extends Instrumentation {
 @Override public void onCreate(Bundle args){super.onCreate(args);start();}
 private JSONObject json(String name) throws Exception{
  try(InputStream in=getContext().getAssets().open(name)){return AndroidModFiles.readJson(in);}
 }
 private void roster(Context target,String name) throws Exception{
  Path sandbox=Files.createTempDirectory(target.getCacheDir().toPath(),"roster-");
  Path files=Files.createDirectory(sandbox.resolve("files")),cache=Files.createDirectory(sandbox.resolve("cache"));
  Context ctx=new ContextWrapper(target){
   @Override public File getFilesDir(){return files.toFile();}
   @Override public File getCacheDir(){return cache.toFile();}
  };
  AndroidMods.initialize(ctx);
  JSONObject trust=json(name+"/trust.json"),profile=json(name+"/profile.json");
  java.util.List<AndroidMods.Preview> batch=new java.util.ArrayList<>();
  for(java.util.Iterator<String> it=trust.keys();it.hasNext();){
   String key=it.next();
   if(key.equals("pal4.base"))continue;
   AndroidMods.trust(ctx,key,trust.getString(key));
  }
  // Every trust change advances the configuration epoch. Preview the entire
  // batch against the same epoch, exactly as the interactive manager does.
  for(java.util.Iterator<String> it=trust.keys();it.hasNext();){
   String key=it.next();
   if(key.equals("pal4.base"))continue;
   Path pack=cache.resolve(key+".p4mod");
   try(InputStream in=getContext().getAssets().open(name+"/"+pack.getFileName())){
    AndroidModFiles.copy(in,pack,AndroidModFiles.MAX_ARCHIVE);
   }
   batch.add(AndroidMods.previewFile(ctx,pack.toFile()));
  }
  AndroidMods.confirmBatch(ctx,batch);
  Path live=files.resolve("mods/live");
  AndroidMods.prepareLaunch(ctx,false);
  String before=AndroidPlan.check(live.toFile());
  if(name.equals("badfive")){
   try{ AndroidMods.apply(ctx,profile);throw new AssertionError("accepted invalid roster"); }
   catch(java.io.IOException rejected){ /* Also check the precise failure code on both native CLIs. */ }
   AndroidMods.prepareLaunch(ctx,false);
   if(!before.equals(AndroidPlan.check(live.toFile())))throw new AssertionError("changed lock after rejection");
  }else{
   AndroidMods.apply(ctx,profile);
   AndroidMods.prepareLaunch(ctx,false);
   String expected=json(name+"/apply.json").getString("lockSha256");
   String actual=AndroidPlan.check(live.toFile());
   if(!expected.equals(actual))throw new AssertionError(name+" digest "+actual+" expected "+expected);
  }
 }
 @Override public void onStart(){Bundle result=new Bundle();
  try {
   Context target=getTargetContext();
   if(!target.getPackageName().equals("org.pal4.port.vkmods.p9"))throw new AssertionError("private P9 target required");
   Path sandbox=Files.createTempDirectory(target.getCacheDir().toPath(),"wardrobe-contract-");
   Path files=Files.createDirectory(sandbox.resolve("files")),cache=Files.createDirectory(sandbox.resolve("cache"));
   Context isolated=new ContextWrapper(target){@Override public File getFilesDir(){return files.toFile();}@Override public File getCacheDir(){return cache.toFile();}};
   AndroidMods.initialize(isolated);
   JSONObject fixture;
   try(InputStream in=getContext().getAssets().open("receipt.json")){fixture=AndroidModFiles.readJson(in);}
   String id=fixture.getString("id"),signer=fixture.getString("signer"),digest=fixture.getString("digest"),key=fixture.getString("resource");
   Path archive=cache.resolve("fixture.p4mod");
   try(InputStream in=getContext().getAssets().open("fixture.p4mod")){AndroidModFiles.copy(in,archive,AndroidModFiles.MAX_ARCHIVE);}
   AndroidMods.trust(isolated,id,signer);
   AndroidMods.Preview candidate=AndroidMods.previewFile(isolated,archive.toFile());
   AndroidMods.State state=AndroidMods.confirm(isolated,candidate);
   if(state.installed.get(id).enabled)throw new AssertionError("import enabled code");
   JSONObject preview=AndroidMods.wardrobePreview(isolated,id);
   String actor=key.split("/")[2];
   if(!digest.equals(preview.getString("digest")))throw new AssertionError("wrong digest");
   try{AndroidMods.wardrobeAuthorize(isolated,id,actor,"body","0".repeat(64),new org.json.JSONArray().put(key));throw new AssertionError("stale approval accepted");}
   catch(java.io.IOException expected){}
   AndroidMods.wardrobeAuthorize(isolated,id,actor,"body",digest,new org.json.JSONArray().put(key));
   AndroidMods.prepareLaunch(isolated,false);
   Path live=files.resolve("mods/live"),wardrobe=live.resolve("wardrobe");
   JSONObject active=AndroidModFiles.readJson(wardrobe.resolve("active.json"));
   Path revision=wardrobe.resolve("revisions").resolve(active.getString("revision"));
   JSONObject grants=AndroidModFiles.readJson(revision.resolve("grant.json"));
   if(!key.equals(grants.getJSONArray("selections").getJSONObject(0).getString("resource")))throw new AssertionError("wrong selection");
   // inspect accepts installed archives under mods/store, never nested
   // wardrobe generations. Check that the snapshot is exactly the signed
   // input already inspected by the native installer and preview verifier.
   Path selected=revision.resolve("library").resolve(id+".p4mod");
   if(!signer.equals(AndroidModFiles.readJson(revision.resolve("trust.json")).getString(id)) ||
      !java.util.Arrays.equals(Files.readAllBytes(selected),Files.readAllBytes(archive)))
    throw new AssertionError("snapshot differs from the verified signed archive");
   AndroidMods.wardrobeRevoke(isolated);AndroidMods.prepareLaunch(isolated,false);
   if(!AndroidModFiles.readJson(live.resolve("wardrobe/active.json")).isNull("revision"))throw new AssertionError("revoke failed");
   if(java.util.Arrays.asList(getContext().getAssets().list("")).contains("five")){
    for(String name:new String[]{"five","six","badfive"})roster(target,name);
    result.putString("roster","five six invalid retained");
   }
   result.putString("receipt","PASS wardrobe signed disabled grant snapshot revoke");finish(-1,result);
  }catch(Throwable failure){result.putString("failure",android.util.Log.getStackTraceString(failure));finish(0,result);}
 }
}
