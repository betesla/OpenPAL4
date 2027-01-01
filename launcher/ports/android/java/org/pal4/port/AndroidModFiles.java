package org.pal4.port;

import android.content.Context;
import android.util.JsonReader;
import android.util.JsonToken;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.StringReader;
import java.nio.charset.StandardCharsets;
import java.nio.file.DirectoryStream;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;

/** Private storage primitives; never resolve a package-supplied path. */
final class AndroidModFiles {
    static final LinkOption NOFOLLOW = LinkOption.NOFOLLOW_LINKS;
    static final int MAX_ARCHIVE = 64 << 20;
    static final int MAX_JSON = 8 << 20;

    private AndroidModFiles() {}

    static void require(boolean ok, String reason) throws IOException {
        if (!ok) throw new IOException(reason);
    }

    static String id(String text) throws IOException {
        require(text != null && text.matches("[a-z][a-z0-9._-]{0,95}") && !text.contains("..") && !text.endsWith("."),
                "无效的 MOD 标识：" + text);
        return text;
    }

    static String digest(String text) throws IOException {
        require(text.matches("[0-9a-f]{64}"), "无效的 SHA-256 摘要。");
        return text;
    }

    static String fingerprint(String key) throws IOException {
        require(key.matches("[0-9a-fA-F]{64}"), "请提供 64 位十六进制 Ed25519 公钥。");
        byte[] bytes = new byte[32];
        for (int i = 0; i < bytes.length; i++)
            bytes[i] = (byte) Integer.parseInt(key.substring(i * 2, i * 2 + 2), 16);
        return copy(new ByteArrayInputStream(bytes), null, bytes.length);
    }

    static JSONObject readJson(Path file) throws IOException, JSONException {
        regular(file);
        try (InputStream stream = Files.newInputStream(file, NOFOLLOW)) { return readJson(stream); }
    }

    static JSONObject readJson(InputStream stream) throws IOException, JSONException {
        ByteArrayOutputStream text = new ByteArrayOutputStream();
        byte[] buffer = new byte[16384];
        for (int n; (n = stream.read(buffer)) != -1;) {
            require(n > 0 && text.size() + n <= MAX_JSON, "MOD 配置过大或读取中断。");
            text.write(buffer, 0, n);
        }
        // Reject duplicate keys and trailing garbage before JSONObject parses
        // numeric values. Never silently normalize a damaged selection.
        String raw = new String(text.toByteArray(), StandardCharsets.UTF_8);
        try (JsonReader reader = new JsonReader(new StringReader(raw))) {
            checkJson(reader, 0);
            require(reader.peek() == JsonToken.END_DOCUMENT, "MOD 配置末尾多出数据。");
        }
        return new JSONObject(raw);
    }

    static void checkJson(JsonReader reader, int depth) throws IOException {
        require(depth <= 64, "MOD 配置嵌套过深。");
        if (reader.peek() == JsonToken.BEGIN_OBJECT) {
            reader.beginObject();
            java.util.Set<String> keys = new java.util.HashSet<>();
            while (reader.hasNext()) {
                require(keys.add(reader.nextName()), "MOD 配置字段重复。");
                checkJson(reader, depth + 1);
            }
            reader.endObject();
        } else if (reader.peek() == JsonToken.BEGIN_ARRAY) {
            reader.beginArray();
            while (reader.hasNext()) checkJson(reader, depth + 1);
            reader.endArray();
        } else reader.skipValue();
    }

    static void seed(Context context, Path target, String asset) throws IOException {
        if (!Files.notExists(target, NOFOLLOW)) { regular(target); return; }
        Path pending = Files.createTempFile(target.getParent(), "seed-", ".tmp");
        try {
            try (InputStream input = context.getAssets().open(asset)) {
                copy(input, pending, 128 << 20);
            }
            publish(pending, target);
        } finally { discard(pending); }
    }

    // Only used on generated live/safe generations, never on the save root.
    static void dropGeneration(Path path) throws IOException {
        if (Files.isDirectory(path, NOFOLLOW)) {
            try (DirectoryStream<Path> entries = Files.newDirectoryStream(path)) {
                for (Path child : entries) dropGeneration(child);
            }
        }
        Files.deleteIfExists(path);
    }

    // The game only starts after this returns. A process death between the
    // two renames can be recovered using the previous directory on next launch.
    static void activate(Path pending, Path destination) throws IOException {
        Path previous = destination.resolveSibling("." + destination.getFileName() + "-previous");
        if (Files.notExists(destination, NOFOLLOW) && Files.isDirectory(previous, NOFOLLOW))
            publish(previous, destination);
        dropGeneration(previous);
        boolean replace = !Files.notExists(destination, NOFOLLOW);
        if (replace) {
            require(Files.isDirectory(destination, NOFOLLOW), "启动目录无效。");
            publish(destination, previous);
        }
        try { publish(pending, destination); }
        catch (IOException failure) {
            if (replace) publish(previous, destination);
            throw failure;
        }
        try { dropGeneration(previous); } catch (IOException ignored) { }
    }

    static void writeJson(Path target, JSONObject json) throws IOException {
        Path pending = Files.createTempFile(target.getParent(), "settings-", ".tmp");
        try {
            try (FileOutputStream out = new FileOutputStream(pending.toFile())) {
                byte[] data = json.toString().getBytes(StandardCharsets.UTF_8);
                require(data.length <= MAX_JSON, "MOD 配置过大。");
                out.write(data);
                out.getFD().sync();
            }
            publish(pending, target);
        } finally {
            discard(pending);
        }
    }

    static Path directory(Path parent, String name) throws IOException {
        Path path = parent.resolve(name);
        if (Files.notExists(path, NOFOLLOW)) Files.createDirectory(path);
        if (!Files.isDirectory(path, NOFOLLOW)) throw new IOException("私有 MOD 目录无效：" + name);
        return path;
    }

    static void regular(Path path) throws IOException {
        if (!Files.isRegularFile(path, NOFOLLOW)) throw new IOException("MOD 文件缺失或路径无效：" + path.getFileName());
    }

    /** Immutable content-addressed archive snapshot; copy is the portable fallback. */
    static boolean snapshotArchive(Path source,Path destination) throws IOException {
        regular(source);
        require(Files.notExists(destination,NOFOLLOW),"快照文件已存在。");
        try {Files.createLink(destination,source);return true;}
        catch(UnsupportedOperationException | SecurityException | IOException unsupported){
            // Never fall back across an already-created entry or a link.
            require(Files.notExists(destination,NOFOLLOW),"快照目标已变化。");
            Files.copy(source,destination,NOFOLLOW);
            return false;
        }
    }

    static void publish(Path source, Path target) throws IOException {
        Files.move(source, target, StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
    }

    static void discard(Path file) {
        try { Files.deleteIfExists(file); } catch (IOException | SecurityException ignored) {
            // Unreferenced staging or superseded blobs never control mounting.
        }
    }

    static String copy(InputStream input, Path file, int limit) throws IOException {
        return copy(input, file, limit, new byte[Math.min(limit, 128 << 10)]);
    }

    static String copy(InputStream input, Path file, int limit, byte[] buffer) throws IOException {
        MessageDigest digest;
        try { digest = MessageDigest.getInstance("SHA-256"); }
        catch (NoSuchAlgorithmException impossible) { throw new AssertionError(impossible); }
        try (FileOutputStream out = file == null ? null : new FileOutputStream(file.toFile())) {
            long bytes = 0;
            for (int n; (n = input.read(buffer)) != -1;) {
                if (n <= 0 || (bytes += n) > limit) throw new IOException("MOD 文件过大或读取中断。");
                if (out != null) out.write(buffer, 0, n);
                digest.update(buffer, 0, n);
            }
            if (bytes == 0) throw new IOException("MOD 文件为空。");
            if (out != null) out.getFD().sync();
            byte[] raw = digest.digest();
            StringBuilder result = new StringBuilder(64);
            for (byte value : raw) result.append(Integer.toHexString((value & 255) | 256).substring(1));
            return result.toString();
        }
    }
}
