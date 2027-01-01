package org.pal4.port;

import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayDeque;
import java.util.Map;
import java.util.Set;
import java.util.TreeMap;
import java.util.TreeSet;
import org.json.JSONException;
import org.json.JSONObject;

import static org.pal4.port.AndroidModFiles.*;

/** Local assemble.py directory. The untrusted index supplies no implicit keys. */
final class OfflineCollection {
    static final String CREDIT="PAL4 VK 社区移植（本地测试签名）";
    static final int COUNT=160;
    static final long BYTES=512L<<20;
    final Uri tree;
    final Map<String,Uri> archives;
    final Map<String,JSONObject> rows=new TreeMap<>();

    private OfflineCollection(Uri source,Map<String,Uri> files,JSONObject entries) throws IOException,JSONException {
        tree=source;archives=files;
        require(entries.length()>0 && entries.length()<=4096,"离线条目数无效");
        for(String name:keys(entries)) {
            id(name);
            JSONObject row=entries.getJSONObject(name),origin=row.getJSONObject("origin");
            require(name.equals(origin.getString("id")) && row.getLong("size")>0 &&
                    row.getLong("size")<=MAX_ARCHIVE && !row.getString("version").isEmpty(),"无效离线条目："+name);
            for(String field:new String[]{"name","version","author","sourceKey","sha256"})
                require(origin.get(field) instanceof String && !origin.getString(field).isEmpty(),"缺少来源："+name);
            digest(row.getString("digest"));digest(row.getString("key"));
            rows.put(name,row);
        }
    }

    private static Set<String> keys(JSONObject object) {
        Set<String> result=new TreeSet<>();
        if(object!=null)for(java.util.Iterator<String> i=object.keys();i.hasNext();)result.add(i.next());
        return result;
    }

    private static Map<String,Uri> children(Context app,Uri tree,String parent,boolean root) throws IOException {
        Uri query=DocumentsContract.buildChildDocumentsUriUsingTree(tree,parent);
        String[] projection={Document.COLUMN_DISPLAY_NAME,Document.COLUMN_DOCUMENT_ID,Document.COLUMN_MIME_TYPE};
        Map<String,Uri> files=new TreeMap<>();
        try(Cursor cursor=app.getContentResolver().query(query,projection,null,null,null)) {
            require(cursor!=null,"无法列出目录");
            while(cursor.moveToNext()) {
                String name=cursor.getString(0),value=cursor.getString(1);
                if(name==null || (root ? !name.equals("index.json") && !name.equals("packages")
                                       : !name.matches("[a-z][a-z0-9_.-]{0,95}\\.p4mod")))continue;
                require(value!=null && !parent.equals(value) && ("packages".equals(name)==Document.MIME_TYPE_DIR.equals(cursor.getString(2))),
                        "文件/目录类型错误："+name);
                require(files.size()<4096 && files.put(name,DocumentsContract.buildDocumentUriUsingTree(tree,value))==null,
                        "目录存在重名文件或条目过多："+name);
            }
        }
        return files;
    }

    static OfflineCollection open(Context app,Uri tree) throws IOException {
        require(tree!=null && "content".equals(tree.getScheme()) && DocumentsContract.isTreeUri(tree),"请选离线移植根目录");
        Map<String,Uri> root=children(app,tree,DocumentsContract.getTreeDocumentId(tree),true);
        require(root.size()==2,"请选择同时含 index.json 和 packages 的离线目录");
        try(InputStream stream=app.getContentResolver().openInputStream(root.get("index.json"))) {
            require(stream!=null,"无法打开目录索引");
            JSONObject entries=readJson(stream).getJSONObject("entries");
            return new OfflineCollection(tree,children(app,tree,DocumentsContract.getDocumentId(root.get("packages")),false),entries);
        }catch(JSONException bad){throw new IOException("离线索引格式无效",bad);}
    }

    static JSONObject required(JSONObject row,String field) throws JSONException {
        JSONObject req=row.has("requires")?row.getJSONObject("requires"):null;
        return req!=null && req.has(field)?req.getJSONObject(field):new JSONObject();
    }

    static Set<String> select(Map<String,JSONObject> entries,Set<String> wanted,Set<String> installed)
            throws IOException,JSONException {
        Set<String> picked=new TreeSet<>(wanted);
        require(!picked.isEmpty() && entries.keySet().containsAll(picked),"请先选择作品");
        ArrayDeque<String> pending=new ArrayDeque<>(picked);
        long total=0;
        while(!pending.isEmpty()) {
            String name=pending.removeFirst();
            JSONObject row=entries.get(name);
            long size=row.getLong("size");
            require(size>0 && size<=MAX_ARCHIVE && (total+=size)<=BYTES && picked.size()<=COUNT,
                    "本批含前置超过 160 包或 512 MiB，请分批选择；外部块不计入");
            for(String dependency:keys(required(row,"packages"))) {
                id(dependency);
                if(entries.containsKey(dependency)) {
                    if(installed.contains(dependency) &&
                            !row.optString("key").equals(entries.get(dependency).optString("key")))continue;
                    if(picked.add(dependency))pending.add(dependency);
                } else require(installed.contains(dependency),"请先安装目录外的前置："+dependency);
            }
        }
        for(String name:picked)for(String api:keys(required(entries.get(name),"interfaces"))) {
            Set<String> choices=new TreeSet<>();
            for(Map.Entry<String,JSONObject> entry:entries.entrySet()){
                JSONObject offers=entry.getValue().optJSONObject("provides");
                if(offers!=null && offers.has(api))choices.add(entry.getKey());
            }
            if(!choices.isEmpty() && java.util.Collections.disjoint(choices,picked) &&
                    java.util.Collections.disjoint(choices,installed))
                throw new IOException(name+" 需要另选一个接口提供者："+choices);
        }
        return picked;
    }

    static void verifyEntry(JSONObject row,JSONObject manifest) throws IOException,JSONException {
        JSONObject origin=row.getJSONObject("origin"),verified=manifest.getJSONObject("origin");
        for(String field:new String[]{"id","name","author","version","sourceKey","sha256"})
            require(origin.getString(field).equals(verified.getString(field)),"已签名来源与目录不符："+field);
        require("extension".equals(manifest.getString("role")) &&
                manifest.getString("author").equals(origin.getString("author")) &&
                manifest.getString("name").equals(origin.getString("name")) &&
                keys(row.optJSONObject("provides")).equals(keys(manifest.optJSONObject("provides"))),
                "角色、作者或接口声明不符："+origin.getString("id"));
        for(String field:new String[]{"packages","interfaces"}) {
            JSONObject hints=required(row,field),actual=required(manifest,field);
            require(keys(hints).equals(keys(actual)),"前置列表不符");
            for(String dep:keys(hints))require(hints.get(dep).equals(actual.get(dep)),"前置版本不符："+dep);
        }
    }

    String label(String id) {
        JSONObject row=rows.get(id),source=row.optJSONObject("origin");
        return source.optString("name")+" · "+source.optString("author")+" "+source.optString("version")+
               " → VK "+row.optString("version")+" · "+id;
    }
}
