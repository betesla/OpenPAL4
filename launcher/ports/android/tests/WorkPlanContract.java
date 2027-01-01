package org.pal4.port;

import java.io.File;
import java.lang.reflect.Constructor;
import java.nio.file.Files;
import java.util.LinkedHashMap;
import java.util.Iterator;
import java.util.Map;
import org.json.JSONObject;

/** Private AVD contract: real archive verification, real UI choices and JNI plan, no player data. */
public final class WorkPlanContract {
    static JSONObject read(File root,String name)throws Exception {
        return new JSONObject(new String(Files.readAllBytes(new File(root,name).toPath()),"UTF-8"));
    }

    public static void main(String[] args)throws Exception {
        File root=new File(args[0]);
        JSONObject trust=read(root,"trust.json"), expected=read(root,"lock.json");
        JSONObject profile=read(root,"profile.json");
        JSONObject wanted=(JSONObject)profile.remove("resourceFamilies");
        Map<String,AndroidMods.Item> installed=new LinkedHashMap<>();
        // Keep the private application constructor private. Only create an item
        // after validating the original signed archive and its locked digest.
        Constructor<AndroidMods.Item> create=AndroidMods.Item.class.getDeclaredConstructor(
            JSONObject.class,JSONObject.class,String.class,boolean.class,JSONObject.class,String.class,AndroidStreamStore.class);
        create.setAccessible(true);
        for(Iterator<String> it=expected.getJSONObject("packages").keys();it.hasNext();) {
            String id=it.next();
            File path=new File(root,"library/"+id+".p4mod");
            JSONObject manifest=AndroidPlan.inspect(path,trust);
            String hash=expected.getJSONObject("packages").getJSONObject(id).getString("digest");
            if(!hash.equals(manifest.getString("digest")))throw new AssertionError("digest: "+id);
            JSONObject row=new JSONObject().put("id",id).put("version",manifest.getString("version"))
                .put("size",path.length()).put("sha256",hash);
            installed.put(id,create.newInstance(row,null,trust.getString(id),true,manifest,null,null));
        }
        try {
            AndroidPlan.resolve(installed,profile);
            throw new AssertionError("Expected player decision");
        } catch(AndroidPlan.Conflict decision) {
            for(JSONObject next:decision.profiles) {
                JSONObject selected=next.optJSONObject("resourceFamilies");
                if(selected==null || selected.length()!=wanted.length())continue;
                boolean matches=true;
                for(Iterator<String> it=wanted.keys();it.hasNext();) {
                    String prefix=it.next();
                    matches &= selected.getString(prefix).equals(wanted.getString(prefix));
                }
                if(!matches)continue;
                JSONObject actual=AndroidPlan.resolve(installed,next);
                if(!expected.toString().equals(actual.toString()))throw new AssertionError("PC/Android lock mismatch");
                for(Iterator<String> it=wanted.keys();it.hasNext();)AndroidPlan.deselect(next,wanted.getString(it.next()));
                if(selected.length()!=0)throw new AssertionError("retained a disabled family choice");
                System.out.println("PASS launcher JNI work families="+wanted.length()+" packages="+installed.size());
                return;
            }
            throw new AssertionError("Missing whole-work option");
        }
    }
}
