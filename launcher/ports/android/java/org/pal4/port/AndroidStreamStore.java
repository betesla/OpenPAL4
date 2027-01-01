package org.pal4.port;

import android.content.ContentResolver;
import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.IOException;
import java.io.InputStream;
import java.nio.file.DirectoryStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HashMap;
import java.util.Iterator;
import java.util.LinkedHashMap;
import java.util.Map;

import static org.pal4.port.AndroidModFiles.*;

/** Private, content-addressed block cache. Names and lengths come only from
 * the native verifier's signed stream descriptors, never from a document URI. */
final class AndroidStreamStore {
    interface Progress {
        void update(int complete, int total) throws IOException;
    }

    private final Map<String, Integer> expected = new LinkedHashMap<>();

    void add(JSONObject sizes) throws IOException, JSONException {
        for (Iterator<String> it = sizes.keys(); it.hasNext();) {
            String hash = digest(it.next());
            long size = sizes.getLong(hash);
            require(size > 0 && size <= (8 << 20), "内容块长度不在允许范围内。");
            Integer prior = expected.put(hash, (int) size);
            require(prior == null || prior == size, "多个描述符的块长度不一致：" + hash);
        }
    }

    static long missingBytes(Path root,Map<String,Integer> parts) throws IOException {
        long missing=0;byte[] buffer=new byte[128 << 10];
        for(Map.Entry<String,Integer> part:parts.entrySet())
            if(!valid(root.resolve("store").resolve(part.getKey()),part.getKey(),part.getValue(),buffer))missing+=part.getValue();
        return missing;
    }

    long bytes() {
        long sum = 0;
        for (int size : expected.values()) sum += size;
        return sum;
    }

    int count() { return expected.size(); }
    Map<String,Integer> sizes() {return java.util.Collections.unmodifiableMap(new LinkedHashMap<>(expected));}

    private static boolean valid(Path file, String hash, int size, byte[] buffer) throws IOException {
        if (!Files.isRegularFile(file, NOFOLLOW) || Files.size(file) != size) return false;
        if (buffer == null) return true;
        try (InputStream input = Files.newInputStream(file, NOFOLLOW)) {
            return hash.equals(copy(input, null, size, buffer));
        }
    }

    void check(Path root, boolean full) throws IOException {
        if (expected.isEmpty()) return;
        Path store = root.resolve("store");
        require(Files.isDirectory(store, NOFOLLOW), "缺少外部内容，请选择此包的 store 目录。");
        byte[] buffer = full ? new byte[128 << 10] : null;
        for (Map.Entry<String, Integer> part : expected.entrySet()) {
            String hash = part.getKey();
            require(valid(store.resolve(hash), hash, part.getValue(), buffer),
                    "缺失或损坏的内容块：" + hash + "。请重新导入 store 目录。");
        }
    }

    private static final String[] COLUMNS = {Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME,
            Document.COLUMN_MIME_TYPE, Document.COLUMN_SIZE};

    // Accept the selected store directory or its immediate parent. Never
    // recurse through arbitrary folders or turn document IDs into file paths.
    private static String browse(ContentResolver resolver, Uri tree, String folder,
                                 Map<String, Integer> wanted, Map<String, Uri> found) throws IOException {
        String store = null;
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, folder);
        try (Cursor cursor = resolver.query(children, COLUMNS, null, null, null)) {
            require(cursor != null, "无法读取所选目录。");
            while (cursor.moveToNext()) {
                String name = cursor.getString(1);
                if (name == null) continue;
                String id = cursor.getString(0);
                if (Document.MIME_TYPE_DIR.equals(cursor.getString(2))) {
                    if ("store".equals(name)) {
                        require(store == null && id != null && !id.equals(folder), "内容目录不明确。");
                        store = id;
                    }
                    continue;
                }
                Integer expected = wanted.get(name);
                if (expected == null) continue;
                require(id != null && !found.containsKey(name), "内容块重名或无法读取：" + name);
                require(cursor.isNull(3) || cursor.getLong(3) < 0 || cursor.getLong(3) == expected,
                        "内容块长度不符：" + name);
                found.put(name, DocumentsContract.buildDocumentUriUsingTree(tree, id));
            }
        }
        return store;
    }

    static void requireSpace(long available, long missing) throws IOException {
        require(missing <= available, "存储空间不足：需 " + missing + " 字节，可用 " + available
                + " 字节。请释放空间后重试；已验证的内容块会保留。");
    }

    // Count each missing digest once. Existing corrupt bytes cannot be reclaimed
    // until a verified replacement is ready. Treat a later write error separately.
    private Map<String,Integer> missing(Path store, byte[] buffer, Progress progress) throws IOException {
        Map<String,Integer> pending = new LinkedHashMap<>();
        long bytes = 0;
        int complete = 0;
        for (Map.Entry<String,Integer> part : expected.entrySet()) {
            progress.update(complete, count());
            String hash = part.getKey();
            if (valid(store.resolve(hash), hash, part.getValue(), buffer)) {
                complete++;
            } else {
                pending.put(hash, part.getValue());
                bytes += part.getValue();
            }
        }
        requireSpace(store.toFile().getUsableSpace(), bytes);
        progress.update(complete, count());
        return pending;
    }

    // The URL map is authenticated and matched against the signed descriptor by the caller.
    void importHttps(Path root, JSONObject urls, Progress progress) throws IOException, JSONException {
        require(urls.length()==expected.size(),"签名块索引与包不一致。");
        Map<String,java.net.URL> sources = new HashMap<>();
        for (Map.Entry<String,Integer> part : expected.entrySet()) {
            String hash = part.getKey();
            JSONObject entry = urls.getJSONObject(hash);
            Object size = entry.get("size");
            require(entry.length()==2 && (size instanceof Integer || size instanceof Long)
                    && entry.getLong("size")==part.getValue() && entry.get("url") instanceof String,
                    "签名块长度或来源不符："+hash);
            java.net.URL url = new java.net.URL(entry.getString("url"));
            require("https".equalsIgnoreCase(url.getProtocol()) && url.getUserInfo()==null && url.getRef()==null
                    && !url.getHost().isEmpty(),"只允许无凭据的 HTTPS 块地址。");
            sources.put(hash, url);
        }
        Path store = directory(root,"store");
        byte[] buffer = new byte[128 << 10];
        Map<String,Integer> missing = missing(store,buffer,progress);
        int complete = count() - missing.size();
        for(Map.Entry<String,Integer> part:missing.entrySet()) {
            progress.update(complete,count());
            String hash=part.getKey();
            int size=part.getValue();
            java.net.URL url = sources.get(hash);
            Path target=store.resolve(hash);
            require(Files.notExists(target,NOFOLLOW)||Files.isRegularFile(target,NOFOLLOW),"内容块路径异常："+hash);
            Path pending=Files.createTempFile(store,".part-",".tmp");
            try {
                javax.net.ssl.HttpsURLConnection connection=(javax.net.ssl.HttpsURLConnection)url.openConnection();
                connection.setInstanceFollowRedirects(false);connection.setConnectTimeout(15000);connection.setReadTimeout(30000);
                try {
                    require(connection.getResponseCode()==200,"块下载失败，稍后重试。");
                    long declared=connection.getContentLengthLong();require(declared<0 || declared==size,"块下载长度不符。");
                    try(InputStream input=connection.getInputStream()){
                        String actual=copy(input,pending,size,buffer);
                        require(Files.size(pending)==size && actual.equals(hash),"块下载摘要不符："+hash);
                    }
                } finally {connection.disconnect();}
                progress.update(complete,count());
                publish(pending,target);progress.update(++complete,count());
            } finally {discard(pending);}
        }
    }

    void importTree(Context context, Path root, Uri tree, Progress progress) throws IOException {
        require(!expected.isEmpty(), "所选包没有外部内容块。");
        require(tree != null && "content".equals(tree.getScheme()) && DocumentsContract.isTreeUri(tree),
                "请选择外部内容目录。");
        Path store = directory(root, "store");
        try (DirectoryStream<Path> temps = Files.newDirectoryStream(store, ".part-*.tmp")) {
            for (Path temp : temps) if (Files.isRegularFile(temp, NOFOLLOW)) discard(temp);
        }
        byte[] buffer = new byte[128 << 10];
        Map<String,Integer> missing = missing(store, buffer, progress);
        int complete = count() - missing.size();
        if (missing.isEmpty()) return;
        ContentResolver resolver = context.getContentResolver();
        Map<String, Uri> sources = new HashMap<>();
        String nested = browse(resolver, tree, DocumentsContract.getTreeDocumentId(tree), missing, sources);
        if (nested != null && sources.isEmpty()) browse(resolver, tree, nested, missing, sources);
        for (String hash : missing.keySet()) require(sources.containsKey(hash), "所选目录缺少内容块：" + hash);
        for (Map.Entry<String, Integer> part : missing.entrySet()) {
            progress.update(complete, count());
            String hash = part.getKey();
            Path target = store.resolve(hash);
            require(Files.notExists(target, NOFOLLOW) || Files.isRegularFile(target, NOFOLLOW),
                    "私有内容块路径异常：" + hash);
            Path pending = Files.createTempFile(store, ".part-", ".tmp");
            try {
                try (InputStream input = resolver.openInputStream(sources.get(hash))) {
                    require(input != null, "无法打开内容块：" + hash);
                    String actual = copy(input, pending, part.getValue(), buffer);
                    require(Files.size(pending) == part.getValue() && actual.equals(hash), "内容块摘要或长度不符：" + hash);
                }
                publish(pending, target);
                complete++;
            } finally { discard(pending); }
        }
        progress.update(complete, count());
    }
}
