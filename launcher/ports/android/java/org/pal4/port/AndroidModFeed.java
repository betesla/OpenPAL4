package org.pal4.port;

import android.content.Context;
import android.net.Uri;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.InterruptedIOException;
import java.io.OutputStream;
import java.net.URL;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
import java.util.Arrays;
import java.util.Comparator;
import javax.net.ssl.HttpsURLConnection;

import static org.pal4.port.AndroidModFiles.*;

/** PC detached update feed. Worker thread only; the result is an uncommitted preview. */
final class AndroidModFeed {
    private AndroidModFeed() {}
    private static final int MAX_FEED = 1 << 20;
    private static final int BLOCK = 64 << 10;

    interface Trust { String lookup(String id); }

    static final class Feed {
        final String id, version, hash, key;
        final URL url;
        final long size;

        private Feed(String name, String signer, JSONObject json) throws IOException, JSONException {
            id = name;
            key = signer;
            Object declared = json.get("size");
            require(declared instanceof Integer || declared instanceof Long, "更新包大小必须为整数。");
            size = ((Number) declared).longValue();
            require(size > 0 && size <= MAX_ARCHIVE, "更新包大小无效或超过 64 MiB。");
            version = text(json, "version");
            hash = digest(text(json, "sha256"));
            String target = text(json, "url");
            require(target.startsWith("https://") && target.length() <= 8192, "更新包需要 HTTPS 地址。");
            url = https(new URL(target));
        }
    }

    private static String text(JSONObject json, String name) throws JSONException, IOException {
        Object value = json.get(name);
        require(value instanceof String && !((String) value).isEmpty(), "更新清单字段无效：" + name);
        return (String) value;
    }

    private static byte[] read(Context app, Uri uri, int limit) throws IOException {
        require(uri != null && "content".equals(uri.getScheme()), "请从文件选择器选择清单和签名。");
        try (InputStream in = app.getContentResolver().openInputStream(uri)) {
            require(in != null, "无法读取所选更新文件。");
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buffer = new byte[8192];
            for (int n; (n = in.read(buffer)) != -1;) {
                require(n > 0 && n <= limit - out.size(), "所选更新文件过大或读取失败。");
                out.write(buffer, 0, n);
            }
            return out.toByteArray();
        } catch (SecurityException denied) {
            throw new IOException("更新文件读取权限已失效，请重新选择。", denied);
        }
    }

    static Feed checked(byte[] raw, byte[] signature, Trust trusted) throws IOException {
        require(raw.length > 0 && raw.length <= MAX_FEED && signature.length == 64,
                "更新清单最大 1 MiB，分离签名必须为 64 字节原始数据。");
        try {
            // Do not use a feed-supplied public key. Read only the identity
            // from strictly parsed JSON to select an independently pinned key.
            StandardCharsets.UTF_8.newDecoder().decode(ByteBuffer.wrap(raw));
            JSONObject json = readJson(new ByteArrayInputStream(raw));
            String name = id(text(json, "id"));
            String key = trusted.lookup(name);
            require(key != null && key.matches("[0-9a-fA-F]{64}"), "请先单独核对并信任此 MOD 的公钥：" + name);
            StringBuilder hex = new StringBuilder(128);
            for (byte b : signature) hex.append(Integer.toHexString((b & 255) | 256).substring(1));
            AndroidPlan.verifyFeed(raw, hex.toString(), key);
            // Nothing controls a network request or cache path until verified.
            return new Feed(name, key, json);
        } catch (JSONException | IllegalArgumentException error) {
            throw new IOException("更新清单 JSON 无效。", error);
        }
    }

    static synchronized AndroidMods.Preview fetch(Context app, Uri feed, Uri signature, AndroidMods.State state)
            throws IOException {
        Feed selected = checked(read(app, feed, MAX_FEED), read(app, signature, 64), name -> {
            AndroidMods.Info item = state.installed.get(name);
            if (item == null) item = state.catalog.get(name);
            return item == null ? state.trustedKeys.get(name) : item.key;
        });
        Path root = directory(app.getCacheDir().toPath(), "pal4-mod-feed");
        Path file = download(root, selected);
        AndroidMods.Preview preview = AndroidMods.previewFile(app, file.toFile());
        if (!selected.id.equals(preview.id) || !selected.version.equals(preview.version)
                || !selected.key.equalsIgnoreCase(preview.key) || !selected.hash.equals(preview.sha256)
                || selected.size != preview.size) {
            AndroidMods.cancel(preview);
            throw new IOException("签名清单与验签后的 MOD 身份、版本或内容不符。");
        }
        return preview;
    }

    private static URL https(URL url) throws IOException {
        require("https".equals(url.getProtocol()) && !url.getHost().isEmpty() && url.getUserInfo() == null
                        && url.toExternalForm().length() <= 8192,
                "下载和重定向必须使用不含用户信息的 HTTPS 地址。");
        return url;
    }

    private static HttpsURLConnection connect(URL url, long offset) throws IOException {
        for (int hop = 0; hop <= 5; ++hop) {
            HttpsURLConnection connection = (HttpsURLConnection) https(url).openConnection();
            boolean keep = false;
            try {
                connection.setInstanceFollowRedirects(false);
                connection.setUseCaches(false);
                connection.setConnectTimeout(15000);
                connection.setReadTimeout(30000);
                connection.setRequestProperty("Accept-Encoding", "identity");
                if (offset > 0) connection.setRequestProperty("Range", "bytes=" + offset + "-");
                int code = connection.getResponseCode();
                if (code != 301 && code != 302 && code != 303 && code != 307 && code != 308) {
                    keep = true;
                    return connection;
                }
                String location = connection.getHeaderField("Location");
                require(location != null && !location.isEmpty(), "下载重定向缺少地址。");
                url = https(new URL(url, location));
            } finally {
                if (!keep) connection.disconnect();
            }
        }
        throw new IOException("下载重定向次数过多。");
    }

    // A 200 response to a Range request replaces the prefix. A malformed
    // partial response must never be appended to a previous session.
    static long startAt(int status, String range, long offset, long size) throws IOException {
        if (status == 200) return 0;
        if (status == 206 && ("bytes " + offset + "-" + (size - 1) + "/" + size).equals(range))
            return offset;
        if (offset > 0 && (status == 206 || status == 416)) return -1;
        throw new IOException("下载响应无效，HTTP " + status);
    }

    static void receive(InputStream in, OutputStream out, long remaining) throws IOException {
        byte[] buffer = new byte[BLOCK];
        for (int n; (n = in.read(buffer)) != -1;) {
            if (Thread.currentThread().isInterrupted()) throw new InterruptedIOException("下载已暂停。");
            require(n > 0 && n <= remaining, "下载数据超过清单声明的大小。");
            out.write(buffer, 0, n);
            remaining -= n;
        }
        require(remaining == 0, "下载中断，重新选择相同清单可继续。");
    }

    private static boolean matches(Path file, Feed feed) throws IOException {
        if (Files.size(file) != feed.size) return false;
        try (InputStream in = Files.newInputStream(file, NOFOLLOW)) {
            return feed.hash.equals(copy(in, null, MAX_ARCHIVE));
        }
    }

    private static Path download(Path cache, Feed feed) throws IOException {
        Path partial = cache.resolve(feed.hash + ".part");
        // Retain at most two other entries. A complete entry can satisfy a
        // retry offline, but only after both the feed and cached bytes verify.
        File[] entries = cache.toFile().listFiles(file -> file.getName().matches("[0-9a-f]{64}\\.part")
                && !file.toPath().equals(partial) && Files.isRegularFile(file.toPath(), NOFOLLOW));
        require(entries != null, "无法读取 MOD 下载缓存。");
        Arrays.sort(entries, Comparator.comparingLong(File::lastModified));
        for (int i = 0; i < entries.length - 2; ++i) Files.deleteIfExists(entries[i].toPath());
        long offset = 0;
        if (!Files.notExists(partial, NOFOLLOW)) {
            regular(partial);
            if (matches(partial, feed)) return partial;
            offset = Files.size(partial);
            if (offset >= feed.size) {
                Files.delete(partial);
                offset = 0;
            }
        }
        for (;;) {
            require(cache.toFile().getUsableSpace() >= feed.size - offset, "MOD 下载缓存剩余空间不足。");
            HttpsURLConnection connection = connect(feed.url, offset);
            try {
                long start = startAt(connection.getResponseCode(), connection.getHeaderField("Content-Range"),
                        offset, feed.size);
                if (start < 0) { offset = 0; continue; }
                long length = connection.getContentLengthLong();
                require(length < 0 || length <= feed.size - start, "更新包响应长度超出声明。");
                String encoding = connection.getContentEncoding();
                require(encoding == null || "identity".equalsIgnoreCase(encoding), "更新包不允许额外内容编码。");
                try (InputStream in = connection.getInputStream();
                     OutputStream out = Files.newOutputStream(partial, NOFOLLOW, StandardOpenOption.CREATE,
                             StandardOpenOption.WRITE, start > 0 ? StandardOpenOption.APPEND
                                                               : StandardOpenOption.TRUNCATE_EXISTING)) {
                    receive(in, out, feed.size - start);
                }
            } finally {
                connection.disconnect();
            }
            if (matches(partial, feed)) return partial;
            Files.deleteIfExists(partial);
            throw new IOException("下载完成，但更新包 SHA-256 校验失败。");
        }
    }
}
