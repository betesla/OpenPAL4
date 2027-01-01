package org.pal4.port;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Iterator;
import java.util.Map;
import java.util.Set;
import java.util.TreeSet;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** Thin UI adapter. Package verification, resolution and VM activation live in the PC/VK host. */
final class AndroidPlan {
    private AndroidPlan() {}

    // Android org.json has no JSONObject.similar(). The native validator
    // admits exactly four fields; keys are unordered, array entries are not.
    static boolean sameWork(JSONObject left, JSONObject right) throws JSONException {
        if (left == null || right == null || left.length() != 4 || right.length() != 4) return false;
        if (!left.getString("id").equals(right.getString("id")) ||
            !left.getString("name").equals(right.getString("name"))) return false;
        for (String field : new String[]{"members", "families"}) {
            JSONArray a = left.getJSONArray(field), b = right.getJSONArray(field);
            if (a.length() != b.length()) return false;
            for (int i = 0; i < a.length(); ++i)
                if (!a.getString(i).equals(b.getString(i))) return false;
        }
        return true;
    }
    private static native byte[] nativeRequest(byte[] utf8);

    private static JSONObject call(String op, Object... args) throws IOException {
        try {
            System.loadLibrary("pal4_launcher");
            JSONObject request = new JSONObject().put("op",op);
            for (int i=0; i<args.length; i+=2) request.put((String)args[i],args[i+1]);
            byte[] reply = nativeRequest(request.toString().getBytes(StandardCharsets.UTF_8));
            if (reply == null) throw new IOException("MOD 主机未返回有效结果。");
            JSONObject result = new JSONObject(new String(reply,StandardCharsets.UTF_8));
            if (result.has("error")) throw new Diagnostic(result.getJSONObject("error"));
            return result.getJSONObject("data");
        } catch (JSONException | LinkageError e) {
            throw new IOException("MOD 主机：" + e.getMessage(),e);
        }
    }

    static JSONObject inspect(File archive, JSONObject trust) throws IOException {
        return call("inspect","path",archive.getAbsolutePath(),"trust",trust);
    }
    static JSONObject inspectDetails(File archive, JSONObject trust) throws IOException {
        return call("inspectDetails","path",archive.getAbsolutePath(),"trust",trust);
    }
    static JSONObject documents(File archive, JSONObject trust) throws IOException {
        return call("documents","path",archive.getAbsolutePath(),"trust",trust);
    }
    static JSONObject parse(String text) throws IOException { return call("parse","text",text); }
    static void verifyFeed(byte[] bytes,String signatureHex,String keyHex) throws IOException {
        // Strict decoding preserves the original UTF-8 bytes, including whitespace.
        String raw=StandardCharsets.UTF_8.newDecoder().decode(java.nio.ByteBuffer.wrap(bytes)).toString();
        call("verifyFeed","text",raw,"signature",signatureHex,"key",keyHex);
    }
    static String check(File directory) throws IOException {
        return AndroidModFiles.digest(call("check","path",directory.getAbsolutePath()).optString("lockSha256"));
    }
    static JSONArray trials(File directory) throws IOException {
        try { return call("trial-list", "path", directory.getAbsolutePath()).getJSONArray("trials"); }
        catch (JSONException e) { throw new IOException("无法读取已签名试玩入口", e); }
    }
    static void extractTrial(File directory,String nonce,String owner,String id) throws IOException {
        call("trial-extract","path",directory.getAbsolutePath(),"nonce",nonce,"owner",owner,"id",id);
    }
    static void extractTrialPreview(File directory,String nonce,String owner,String id) throws IOException {
        call("trial-extract","path",directory.getAbsolutePath(),"nonce",nonce,"owner",owner,"id",id,"preview",true);
    }
    static JSONObject blocks(File directory) throws IOException {
        try { return call("check", "path", directory.getAbsolutePath(), "blocksOnly", true).getJSONObject("blocks"); }
        catch (JSONException e) { throw new IOException("无法获取已签名内容块清单", e); }
    }
    static void mount(File root, JSONObject paths, JSONObject trust, JSONObject lock) throws IOException {
        call("mount","root",root.getAbsolutePath(),"paths",paths,"trust",trust,"lock",lock);
    }

    private static final class Diagnostic extends IOException {
        final String code, field, owner;
        final JSONObject details;
        Diagnostic(JSONObject error) {
            super(error.optString("package")+" "+error.optString("field")+"\n"+
                  error.optString("message")+" ["+error.optString("code")+"]"+
                  (error.has("details") ? "\n"+error.optString("details") : ""));
            code=error.optString("code"); field=error.optString("field"); owner=error.optString("package");
            details=error.optJSONObject("details")==null ? new JSONObject() : error.optJSONObject("details");
        }
    }

    static final class Conflict extends IOException {
        final String title, message;
        final String[] labels;
        final JSONObject[] profiles;
        // Populated only under the originating transaction lock; never an authorization.
        AndroidMods.State observed;
        Conflict(String title, String message, ArrayList<String> names, ArrayList<JSONObject> choices) {
            super(title+"："+message);
            this.title=title; this.message=message;
            labels=names.toArray(new String[0]); profiles=choices.toArray(new JSONObject[0]);
        }
    }

    // Only a deliberate toggle may remove the departing package's choices.
    // Imported profiles are always validated intact, as on PC.
    static void deselect(JSONObject profile,String id) throws JSONException {
        JSONArray enabled=profile.getJSONArray("enabled");
        for(int i=enabled.length()-1;i>=0;i--) if(id.equals(enabled.getString(i))) enabled.remove(i);
        JSONObject settings=profile.optJSONObject("settings");
        if(settings!=null) settings.remove(id);
        for(String section:new String[]{"providers","resources","resourceFamilies","replacements"}) {
            JSONObject map=profile.optJSONObject(section);
            if(map==null) continue;
            for(Iterator<String> it=map.keys();it.hasNext();) {
                String key=it.next(),value=map.optString(key);
                if(value.equals(id)||value.startsWith(id+"/")||
                        section.equals("replacements") && key.startsWith(id+"/")) it.remove();
            }
        }
        JSONObject orders=profile.optJSONObject("hookOrder");
        if(orders==null) return;
        for(Iterator<String> targets=orders.keys();targets.hasNext();) {
            String target=targets.next();
            if(target.startsWith(id+"/")) { targets.remove(); continue; }
            JSONObject phases=orders.getJSONObject(target);
            for(Iterator<String> it=phases.keys();it.hasNext();) {
                JSONArray handlers=phases.getJSONArray(it.next());
                for(int i=handlers.length()-1;i>=0;i--)
                    if(handlers.getString(i).startsWith(id+"/")) handlers.remove(i);
                if(handlers.length()==0) it.remove();
            }
            if(phases.length()==0) targets.remove();
        }
    }

    static JSONObject workFamilies(JSONObject declaration, Map<String,AndroidMods.Item> items)
            throws JSONException,IOException {
        JSONObject catalog=new JSONObject();
        for (String member : AndroidMods.members(declaration)) {
            AndroidMods.Item item=items.get(member);
            if(item==null || !item.verified) throw new IOException("作品分片缺失或未验签："+member);
            catalog.put(member,item.manifest);
        }
        return call("workFamilies","catalog",catalog,"work",declaration);
    }

    static void chooseFamilies(JSONObject profile,JSONObject selected) throws JSONException {
        if(!profile.has("resourceFamilies")) profile.put("resourceFamilies",new JSONObject());
        JSONObject families=profile.getJSONObject("resourceFamilies"), resources=profile.optJSONObject("resources");
        for(Iterator<String> it=selected.keys();it.hasNext();) {
            String prefix=it.next();
            if(resources!=null) for(Iterator<String> keys=resources.keys();keys.hasNext();)
                if(keys.next().startsWith(prefix)) keys.remove();
            for(Iterator<String> keys=families.keys();keys.hasNext();) {
                String old=keys.next();
                if(old.startsWith(prefix) || prefix.startsWith(old)) keys.remove();
            }
            families.put(prefix,selected.getString(prefix));
        }
    }

    static JSONObject resolve(Map<String,AndroidMods.Item> items,JSONObject profile) throws IOException {
        try {
            JSONObject catalog=new JSONObject();
            for(AndroidMods.Item item:items.values())
                if(item.verified && item.enabled) catalog.put(item.id,item.manifest);
            try { return call("plan","catalog",catalog,"profile",profile); }
            catch(Diagnostic error) { throw decisions(items,profile,error); }
        } catch(JSONException e) { throw new IOException("无法读取 MOD 配置："+e.getMessage(),e); }
    }

    // Evaluate only direct siblings with exactly the same signed alternatives. A
    // shared directory alone is not permission to rewrite explicit choices.
    static Set<String> resourcePeers(JSONObject profile,JSONObject files,String key,Set<String> candidates)
            throws JSONException {
        int slash=key.lastIndexOf('/');
        JSONObject pinned=profile.optJSONObject("resources"), families=profile.optJSONObject("resourceFamilies");
        if(slash<0 || candidates.size()<2 || candidates.size()>16 || (pinned!=null&&pinned.has(key)))
            return java.util.Collections.emptySet();
        String prefix=key.substring(0,slash+1);
        if(families!=null) for(Iterator<String> it=families.keys();it.hasNext();)
            if(prefix.startsWith(it.next()))return java.util.Collections.emptySet();
        Set<String> keys=new TreeSet<>();
        JSONObject seed=files.getJSONObject(candidates.iterator().next());
        for(Iterator<String> it=seed.keys();it.hasNext();) {
            String other=it.next();
            if(other.startsWith(prefix) && other.lastIndexOf('/')==slash && (pinned==null||!pinned.has(other)))
                keys.add(other);
        }
        for(Iterator<String> it=files.keys();it.hasNext();) {
            String owner=it.next();
            JSONObject supplied=files.getJSONObject(owner);
            boolean wanted=candidates.contains(owner);
            for(Iterator<String> scan=keys.iterator();scan.hasNext();)
                if(supplied.has(scan.next())!=wanted)scan.remove();
        }
        return keys.contains(key) && keys.size()>1 && keys.size()<=512 ? keys : java.util.Collections.emptySet();
    }

    private static String display(AndroidMods.Item item,String candidate) {
        JSONObject work=item.manifest.optJSONObject("work");
        String name=work==null?item.name:work.optString("name",item.name);
        name=name.replaceAll("\\s+"," ").trim();
        if(name.length()>80)name=name.substring(0,80)+"…";
        return name+" · "+candidate+" ("+item.version+")";
    }

    static JSONObject reopen(JSONObject profile,String section,String key) throws JSONException {
        if(!("providers".equals(section)||"replacements".equals(section)||"resources".equals(section))
                || !profile.getJSONObject(section).has(key))throw new JSONException("该选择已失效，请刷新。");
        JSONObject copy=new JSONObject(profile.toString());
        JSONObject group=copy.getJSONObject(section);
        group.remove(key);
        if(group.length()==0)copy.remove(section);
        return copy;
    }

    private static IOException decisions(Map<String,AndroidMods.Item> items,JSONObject profile,Diagnostic error)
            throws JSONException,IOException {
        ArrayList<String> labels=new ArrayList<>();
        ArrayList<JSONObject> choices=new ArrayList<>();
        JSONArray candidates=error.details.optJSONArray("candidates");
        String title=switch(error.code) {
            case "resource.choice" -> "资源冲突 · 选择生效来源";
            case "provider.choice" -> "接口冲突 · 选择提供者";
            case "replacement.choice" -> "函数冲突 · 选择替换实现";
            default -> "";
        };
        if(!title.isEmpty() && candidates!=null && error.field.contains(".")) {
            int dot=error.field.indexOf('.');
            String section=error.field.substring(0,dot), key=error.field.substring(dot+1);
            if(key.isEmpty() || !(error.code.equals("resource.choice") && section.equals("resources")
                    || error.code.equals("provider.choice") && section.equals("providers")
                    || error.code.equals("replacement.choice") && section.equals("replacements")))return error;
            StringBuilder summary=new StringBuilder("目标：").append(key);
            Set<String> owners=new TreeSet<>();
            boolean hasWork=false;
            for(int i=0;i<candidates.length();i++){
                String candidate=candidates.getString(i), owner=candidate.split("/",2)[0];
                AndroidMods.Item item=items.get(owner);
                if(item==null||!item.enabled||!item.verified)return error;
                summary.append('\n').append(display(item,candidate));
                hasWork|=item.manifest.has("work");
                owners.add(owner);
            }
            if(!error.details.isNull("requested"))
                summary.append("\n原选择已不可用：").append(error.details.optString("requested"));
            Set<String> peers=java.util.Collections.emptySet();
            if(!hasWork && section.equals("resources")){
                JSONObject files=new JSONObject();
                for(AndroidMods.Item item:items.values())if(item.enabled && item.verified){
                    JSONObject resources=item.manifest.optJSONObject("resources");
                    if(resources!=null)files.put(item.id,resources);
                }
                peers=resourcePeers(profile,files,key,owners);
            }
            for(int i=0;i<candidates.length();i++) {
                String winner=candidates.getString(i);
                AndroidMods.Item item=items.get(winner.split("/",2)[0]);
                JSONObject next=new JSONObject(profile.toString());
                JSONObject work=item==null?null:item.manifest.optJSONObject("work");
                if (work!=null && section.equals("resources")) {
                    JSONObject group=workFamilies(work,items);
                    boolean covers=false;
                    for(Iterator<String> it=group.keys();it.hasNext();) covers|=key.startsWith(it.next());
                    if(covers) {
                        chooseFamilies(next,group);
                        labels.add("整套 · "+display(item,winner)+"（替换整套目录的旧选择）");
                        choices.add(next);
                        continue;
                    }
                }
                if(!next.has(section)) next.put(section,new JSONObject());
                JSONObject map=next.getJSONObject(section);
                map.put(key,winner);
                labels.add("仅此项 · "+display(item,winner));
                choices.add(next);
            }
            if(!peers.isEmpty()){
                summary.append("\n同目录只含相同竞争方的未选项；已指定的来源不变。");
                for(String owner:owners){
                    JSONObject next=new JSONObject(profile.toString());
                    if(!next.has("resources"))next.put("resources",new JSONObject());
                    JSONObject map=next.getJSONObject("resources");
                    for(String path:peers)map.put(path,owner);
                    labels.add("同目录 "+peers.size()+" 项 · "+display(items.get(owner),owner));
                    choices.add(next);
                }
            }
            if(!choices.isEmpty()) return new Conflict(title,summary+"\n只决定生效来源，不停用其他包。",labels,choices);
        }
        if(error.code.equals("package.conflict")) {
            String other=error.details.optString("other");
            for(String id:new String[]{error.owner,other}) {
                AndroidMods.Item item=items.get(id);
                if(item==null||!item.enabled||!item.verified)return error;
            }
            for(String id:new String[]{error.owner,other}) {
                if(id.equals(profile.getString("base"))||!items.containsKey(id)) continue;
                String keep=id.equals(other)?error.owner:other;
                Set<String> group=AndroidMods.members(items.get(id));
                if(group.contains(keep)||group.contains(profile.getString("base"))||!group.contains(id))continue;
                for(String member:group){
                    AndroidMods.Item item=items.get(member);
                    if(item==null||!item.enabled||!item.verified||!group.equals(AndroidMods.members(item)))return error;
                }
                JSONObject next=new JSONObject(profile.toString());
                for(String member:group)deselect(next,member);
                labels.add("保留 "+display(items.get(keep),keep)+"；停用 "+String.join("、",group));choices.add(next);
            }
            if(!choices.isEmpty()) return new Conflict("作品互斥","不能同时启用：\n"+display(items.get(error.owner),error.owner)
                    +"\n"+display(items.get(other),other)+"\n移除停用包的当前设置及绑定，不卸载或删除存档。",labels,choices);
        }
        if(error.code.equals("dependency.missing") || error.code.equals("provider.missing")) {
            String need=error.field.replaceFirst("^requires\\.(packages|interfaces)\\.","");
            // Inspect only verified installed records; the shared native plan is still
            // authoritative for ranges, conflict decisions and complete works.
            ArrayList<String> ids=new ArrayList<>(items.keySet());
            java.util.Collections.sort(ids);
            java.util.HashSet<String> seen=new java.util.HashSet<>();
            JSONArray active=profile.getJSONArray("enabled");
            java.util.HashSet<String> selected=new java.util.HashSet<>();
            for(int i=0;i<active.length();i++) selected.add(active.getString(i));
            selected.add(profile.getString("base"));
            for(String id:ids) {
                AndroidMods.Item item=items.get(id);
                if(selected.contains(id)||!item.verified||"base".equals(item.manifest.optString("role"))) continue;
                JSONObject offers=item.manifest.optJSONObject("provides");
                if(error.code.equals("dependency.missing") ? !need.equals(id) : offers==null||!offers.has(need)) continue;
                ArrayList<String> members=new ArrayList<>(AndroidMods.members(item));
                java.util.Collections.sort(members);
                boolean valid=!members.isEmpty();
                JSONObject work=item.manifest.optJSONObject("work");
                for(String member:members) {
                    AndroidMods.Item part=items.get(member);
                    if(part==null||!part.verified || (work!=null &&
                       !sameWork(work, part.manifest.optJSONObject("work")))) {valid=false;break;}
                }
                if(!valid) continue;
                ArrayList<String> missing=new ArrayList<>();
                for(String member:members) if(!selected.contains(member)) missing.add(member);
                if(missing.isEmpty() || !seen.add(String.join("\n",missing))) continue;
                JSONObject next=new JSONObject(profile.toString());
                for(String member:missing) next.getJSONArray("enabled").put(member);
                labels.add("同时启用 "+item.name+" · "+String.join("、",missing)); choices.add(next);
            }
            if(!choices.isEmpty()) return new Conflict("需要额外依赖",error.owner+" → "+need,labels,choices);
            return new IOException("请先安装兼容的依赖或接口提供者："+need+"\n"+error.getMessage(),error);
        }
        return error;
    }
}
