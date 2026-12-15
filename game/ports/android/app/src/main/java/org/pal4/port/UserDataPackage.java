package org.pal4.port;

import android.content.Context;
import android.net.Uri;

import java.io.BufferedInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.nio.file.DirectoryStream;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.text.Normalizer;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.regex.Pattern;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/** Local-only reader for the shared OpenPAL4 data package; no APK signing or update coupling. */
final class UserDataPackage {
    private static final String MANIFEST = "manifest.tsv";
    private static final String HEADER = "OPENPAL4-DATA-1";
    private static final String PENDING = ".openpal4-data-import-pending";
    private static final long MAX_PAYLOAD = 32L << 30;
    private static final int MAX_MANIFEST = 8 << 20;
    private static final int MAX_FILES = 50000;
    private static final Pattern HASH = Pattern.compile("[0-9a-f]{64}");
    private static final Pattern SAVE = Pattern.compile("[0-9]{1,4}\\.(dat|png|bmp|jpg|jpeg)");
    private static final List<String> CPKS = Arrays.asList("2d.cpk", "database.cpk", "effect.cpk",
        "matfx.cpk", "palactor.cpk", "palobject.cpk", "palweapon.cpk", "scenedata.cpk",
        "script.cpk", "ui.cpk", "videoa.cpk", "videob.cpk");
    private static final List<String> DIRECTORIES = Arrays.asList("Common", "cursor", "Music", "PALWorld");
    private static final String SOUND_DIR = "PALSound";
    private static final String SOUND_CPK = "PALSound.cpk";
    private static final String UI = "mods/openpal4/gamedatas/ui/";
    private static final String LEGACY_UI = "ui/rmlui";
    private static final List<String> UI_MARKERS = Arrays.asList("manifest.json", "pal4.rcss",
        "catalog.txt", "sprites.txt", "sequences.txt", "font-metrics.txt", "layouts/MainWindow.rml");
    private static final List<String> UI_FOLDERS = Arrays.asList("layouts", "templates", "sprites",
        "sequences", "fonts", "buttons", "skins", "toolbar");
    private static final Pattern UI_MEMBER = Pattern.compile(".+\\.(json|txt|xml|rcss|rml|tga|ttf|seqimage)", Pattern.CASE_INSENSITIVE);
    private static final Pattern RESERVED_NAME = Pattern.compile(
        "(?i)(CON|PRN|AUX|NUL|COM[1-9\u00b9\u00b2\u00b3]|LPT[1-9\u00b9\u00b2\u00b3])");
    private static final Pattern EXECUTABLE_NAME = Pattern.compile("(?i).+\\.(exe|dll|bat|cmd|ps1|sh|apk|lnk)");

    interface Progress { void update(long done, long total); }

    static final class Result {
        int savedSlots, skippedSlots;
    }

    private static final class Entry {
        final String name, hash;
        final long size;
        final boolean save;
        Path target, staged;
        Entry(String name, String hash, long size) {
            this.name = name; this.hash = hash; this.size = size; this.save = name.startsWith("save/");
        }
        int slot() {
            int dot = name.indexOf('.');
            return Integer.parseInt(name.substring("save/".length(), dot));
        }
    }

    private UserDataPackage() {}

    static boolean isReady(Context context, String location) {
        try {
            return isReady(GameDataDirectory.open(context, location).toPath());
        } catch (IOException | RuntimeException error) {
            return false;
        }
    }

    static boolean isReady(Path data) throws IOException {
        if (Files.isSymbolicLink(data) || Files.isSymbolicLink(data.getParent()) ||
                Files.exists(data.getParent().resolve(PENDING), LinkOption.NOFOLLOW_LINKS)) return false;
        for (String cpk : CPKS) if (!nonemptyFile(existingChild(data, cpk))) return false;
        for (String dir : DIRECTORIES) if (!hasFile(existingChild(data, dir))) return false;
        return (nonemptyFile(existingChild(data, SOUND_CPK)) || hasFile(existingChild(data, SOUND_DIR)))
            && hasUi(data.getParent());
    }

    // Match the shared SDL resolver: a native mods layout takes precedence over a legacy UI.
    private static boolean hasUi(Path root) throws IOException {
        Path nativeUi = root.resolve(UI);
        Path ui = Files.isRegularFile(nativeUi.resolve("layouts/MainWindow.rml"))
            ? nativeUi : root.resolve(LEGACY_UI);
        Path checked = ui;
        while (!checked.equals(root)) {
            if (Files.isSymbolicLink(checked)) return false;
            checked = checked.getParent();
        }
        for (String marker : UI_MARKERS) {
            Path member = ui.resolve(marker);
            if (Files.isSymbolicLink(member.getParent()) || !Files.isRegularFile(member, LinkOption.NOFOLLOW_LINKS))
                return false;
            if (!marker.equals("font-metrics.txt") && Files.size(member) == 0) return false;
        }
        return true;
    }

    private static boolean nonemptyFile(Path path) throws IOException {
        return Files.isRegularFile(path, LinkOption.NOFOLLOW_LINKS) && Files.size(path) > 0;
    }

    private static boolean hasFile(Path path) throws IOException {
        if (!Files.isDirectory(path, LinkOption.NOFOLLOW_LINKS)) return false;
        try (java.util.stream.Stream<Path> files = Files.walk(path)) {
            return files.anyMatch(p -> Files.isRegularFile(p, LinkOption.NOFOLLOW_LINKS));
        }
    }

    static Result install(Context context, String location, Uri source, boolean wantSaves,
                          Progress progress) throws IOException {
        Path data = GameDataDirectory.open(context, location).toPath();
        try (InputStream stream = context.getContentResolver().openInputStream(source)) {
            if (stream == null) throw new IOException("无法打开所选文件");
            return install(data.getParent(), stream, wantSaves, progress);
        }
    }

    // The format places its small manifest first so SAF providers need not offer seeking
    // and importing doesn't copy a second multi-gigabyte ZIP to the app's cache.
    static synchronized Result install(Path root, InputStream stream, boolean wantSaves,
                                       Progress progress) throws IOException {
        if (Files.isSymbolicLink(root)) throw new IOException("资源位置不是普通目录");
        final byte[] buffer = new byte[256 * 1024];
        Result result = new Result();
        try (ZipInputStream zip = new ZipInputStream(new BufferedInputStream(stream, buffer.length),
                StandardCharsets.UTF_8)) {
            ZipEntry manifest = zip.getNextEntry();
            if (manifest == null || !MANIFEST.equals(manifest.getName()) ||
                    manifest.getMethod() != ZipEntry.STORED || manifest.getSize() < 0 ||
                    manifest.getSize() > MAX_MANIFEST) throw new IOException("不是支持的 PAL4 数据包");
            Map<String, Entry> entries = readManifest(zip, buffer);
            if (!entries.containsKey(UI + "layouts/MainWindow.rml") && !hasUi(root))
                throw new IOException("这个数据包缺少运行所需的界面文件。请用包含界面生成的新版制作器重新制作");
            long total = 0, required = 0;
            Map<Integer, List<Entry>> saveSlots = new LinkedHashMap<>();
            Map<Path, Map<String, Path>> lookup = new HashMap<>();
            for (Entry entry : entries.values()) {
                if (entry.size > MAX_PAYLOAD - total) throw new IOException("数据包超过大小限制");
                total += entry.size;
                if (entry.save) {
                    saveSlots.computeIfAbsent(entry.slot(), ignored -> new ArrayList<>()).add(entry);
                    continue;
                }
                entry.target = resolveExisting(root, entry.name, lookup);
                if (!Files.exists(entry.target, LinkOption.NOFOLLOW_LINKS)) {
                    required += entry.size;
                } else {
                    if (!Files.isRegularFile(entry.target, LinkOption.NOFOLLOW_LINKS) ||
                            Files.size(entry.target) != entry.size)
                        throw new IOException("已有资源不同，不会覆盖：" + entry.name);
                    try (InputStream existing = Files.newInputStream(entry.target)) {
                        checkBytes(existing, null, entry, buffer, 0, 0, (done, max) -> {});
                    }
                }
            }
            if (wantSaves) {
                Path saveDir = existingChild(root, "save");
                Set<Integer> occupied = occupiedSlots(saveDir);
                for (Map.Entry<Integer,List<Entry>> slot : saveSlots.entrySet()) {
                    if (occupied.contains(slot.getKey()) || slot.getValue().stream()
                            .noneMatch(e -> e.name.endsWith(".dat"))) {
                        result.skippedSlots++;
                        continue;
                    }
                    for (Entry entry : slot.getValue()) {
                        String ext = entry.name.substring(entry.name.lastIndexOf('.'));
                        entry.target = saveDir.resolve(slot.getKey() + ext);
                        required += entry.size;
                    }
                }
            }
            Path stage = root.resolve(".openpal4-data-stage");
            resetStage(stage);
            long available = root.toFile().getUsableSpace();
            if (required > available) throw new IOException("空间不足：还需要约 " +
                ((required - available + (1 << 20) - 1) >> 20) + " MB");
            Files.createDirectory(stage);
            try {
                long done = 0;
                progress.update(done, total);
                Set<String> seen = new HashSet<>();
                for (ZipEntry payload; (payload = zip.getNextEntry()) != null; ) {
                    String path = payload.getName();
                    Entry entry = entries.get(path);
                    if (entry == null || !seen.add(path) || payload.isDirectory() ||
                            payload.getMethod() != ZipEntry.STORED || payload.getSize() != entry.size)
                        throw new IOException("数据包内容与清单不符：" + path);
                    if (entry.target != null && !Files.exists(entry.target, LinkOption.NOFOLLOW_LINKS)) {
                        entry.staged = stage.resolve(Integer.toString(seen.size()));
                        try (OutputStream out = Files.newOutputStream(entry.staged, StandardOpenOption.CREATE_NEW)) {
                            checkBytes(zip, out, entry, buffer, done, total, progress);
                        }
                    } else {
                        checkBytes(zip, null, entry, buffer, done, total, progress);
                    }
                    done += entry.size;
                }
                if (seen.size() != entries.size()) throw new IOException("数据包缺少清单中的文件");
                Path marker = root.resolve(PENDING);
                if (Files.exists(marker, LinkOption.NOFOLLOW_LINKS)) {
                    if (!Files.isRegularFile(marker, LinkOption.NOFOLLOW_LINKS))
                        throw new IOException("导入标记无效");
                } else {
                    Files.createFile(marker);
                }
                for (Entry entry : entries.values()) if (!entry.save && entry.staged != null) publish(entry);
                Files.delete(marker);
                for (Map.Entry<Integer,List<Entry>> slot : saveSlots.entrySet()) {
                    List<Entry> files = slot.getValue();
                    if (files.get(0).target == null) continue;
                    if (occupiedSlots(files.get(0).target.getParent()).contains(slot.getKey())) {
                        result.skippedSlots++;
                        continue;
                    }
                    // Publish the actual native save last; do not replace any existing slot file.
                    for (Entry e : files) if (!e.name.endsWith(".dat")) publish(e);
                    for (Entry e : files) if (e.name.endsWith(".dat")) publish(e);
                    result.savedSlots++;
                }
                progress.update(total, total);
                return result;
            } finally {
                resetStage(stage);
            }
        }
    }

    // A process killed during verification can leave scratch files on the selected volume.
    // Only remove numeric regular files created by this importer; never follow a link.
    private static void resetStage(Path stage) throws IOException {
        if (!Files.exists(stage, LinkOption.NOFOLLOW_LINKS)) return;
        if (!Files.isDirectory(stage, LinkOption.NOFOLLOW_LINKS)) throw new IOException("暂存位置无效");
        try (DirectoryStream<Path> files = Files.newDirectoryStream(stage)) {
            for (Path file : files) {
                if (!file.getFileName().toString().matches("[0-9]{1,6}") ||
                        !Files.isRegularFile(file, LinkOption.NOFOLLOW_LINKS))
                    throw new IOException("暂存目录含意外文件");
                Files.delete(file);
            }
        }
        Files.delete(stage);
    }

    private static void publish(Entry e) throws IOException {
        if (e.staged == null) throw new IOException("暂存内容缺失：" + e.name);
        Files.createDirectories(e.target.getParent());
        Files.move(e.staged, e.target);
    }

    private static Set<Integer> occupiedSlots(Path directory) throws IOException {
        Set<Integer> occupied = new HashSet<>();
        if (!Files.exists(directory, LinkOption.NOFOLLOW_LINKS)) return occupied;
        if (!Files.isDirectory(directory, LinkOption.NOFOLLOW_LINKS))
            throw new IOException("存档位置不是普通目录");
        try (DirectoryStream<Path> paths = Files.newDirectoryStream(directory)) {
            for (Path path : paths) {
                String name = path.getFileName().toString().toLowerCase(Locale.ROOT);
                if (SAVE.matcher(name).matches()) occupied.add(Integer.parseInt(name.substring(0, name.indexOf('.'))));
            }
        }
        return occupied;
    }

    private static Map<String, Entry> readManifest(InputStream stream, byte[] buffer) throws IOException {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        for (int n; (n = stream.read(buffer)) != -1; ) {
            if (n > MAX_MANIFEST - bytes.size()) throw new IOException("数据包清单过大");
            bytes.write(buffer, 0, n);
        }
        String document = StandardCharsets.UTF_8.newDecoder().decode(ByteBuffer.wrap(bytes.toByteArray())).toString();
        String[] lines = document.split("\n", -1);
        if (lines.length < 3 || lines.length > MAX_FILES + 2 ||
            !HEADER.equals(lines[0]) || !lines[lines.length - 1].isEmpty()) throw new IOException("数据包版本或清单格式不正确");
        Map<String, Entry> entries = new LinkedHashMap<>();
        Map<String, String> aliases = new LinkedHashMap<>();
        Set<String> saveAliases = new HashSet<>();
        Set<String> resourceKinds = new HashSet<>();
        for (int i = 1; i < lines.length - 1; i++) {
            String[] columns = lines[i].split("\t", -1);
            if (columns.length != 3 || !columns[0].matches("0|[1-9][0-9]{0,18}") ||
                !HASH.matcher(columns[1]).matches()) throw new IOException("数据包清单格式不正确");
            String path = columns[2];
            String kind = validatePath(path);
            long size;
            try { size = Long.parseLong(columns[0]); }
            catch (NumberFormatException error) { throw new IOException("数据包清单大小无效", error); }
            if (entries.containsKey(path)) throw new IOException("数据包含重复路径：" + path);
            String prefix = "";
            for (String part : path.split("/")) {
                prefix += (prefix.isEmpty() ? "" : "/") + part;
                String old = aliases.putIfAbsent(fold(prefix), prefix);
                if (old != null && !old.equals(prefix)) throw new IOException("数据包含大小写冲突：" + path);
                if (!prefix.equals(path) && entries.containsKey(prefix))
                    throw new IOException("数据包路径与目录冲突：" + path);
            }
            // If the file appears after a path beneath it, catch that direction too.
            Entry entry = new Entry(path, columns[1], size);
            if (entry.save) {
                if (size > (64L << 20) || !saveAliases.add(entry.slot() + path.substring(path.lastIndexOf('.'))))
                    throw new IOException("存档大小无效或槽位重复：" + path);
            } else {
                if ((path.endsWith(".cpk") || (path.startsWith(UI) && UI_MARKERS.contains(kind)
                        && !kind.equals("font-metrics.txt"))) && size == 0)
                    throw new IOException("资源文件为空：" + path);
                resourceKinds.add(kind);
            }
            entries.put(path, entry);
        }
        for (String path : entries.keySet()) {
            int slash = path.lastIndexOf('/');
            while (slash > 0) {
                if (entries.containsKey(path.substring(0, slash))) throw new IOException("数据包路径与目录冲突：" + path);
                slash = path.lastIndexOf('/', slash - 1);
            }
        }
        if (!resourceKinds.containsAll(CPKS) || !resourceKinds.containsAll(DIRECTORIES) ||
            !(resourceKinds.contains(SOUND_DIR) || resourceKinds.contains(SOUND_CPK)))
            throw new IOException("数据包缺少必要游戏资源");
        if (entries.keySet().stream().anyMatch(path -> path.startsWith(UI))) {
            for (String marker : UI_MARKERS) if (!entries.containsKey(UI + marker))
                throw new IOException("数据包界面文件不完整。请用新版制作器重新制作");
        }
        return entries;
    }

    private static String validatePath(String path) throws IOException {
        String[] parts = path.split("/", -1);
        if (path.getBytes(StandardCharsets.UTF_8).length > 1024 ||
            !Normalizer.isNormalized(path, Normalizer.Form.NFC) || parts.length < 2) throw new IOException("数据包路径无效");
        for (String p : parts) {
            String base = p.indexOf('.') < 0 ? p : p.substring(0, p.indexOf('.'));
            if (RESERVED_NAME.matcher(base).matches() || p.isEmpty() || p.equals(".") || p.equals("..") || p.endsWith(".") ||
                p.endsWith(" ") || p.getBytes(StandardCharsets.UTF_8).length > 255 ||
                p.chars().anyMatch(c -> Character.isISOControl(c) || "\\:*?\"<>|".indexOf(c) >= 0))
                throw new IOException("数据包路径无效：" + path);
        }
        if (parts[0].equals("save") && parts.length == 2 && SAVE.matcher(parts[1]).matches()) return "save";
        if (parts[0].equals("gamedata")) {
            if (parts.length == 2 && (CPKS.contains(parts[1]) || SOUND_CPK.equals(parts[1]))) return parts[1];
            if (parts.length > 2 && (DIRECTORIES.contains(parts[1]) || SOUND_DIR.equals(parts[1])) &&
                !EXECUTABLE_NAME.matcher(parts[parts.length - 1]).matches()) return parts[1];
        }
        if (path.startsWith(UI)) {
            String member = path.substring(UI.length());
            if (UI_MEMBER.matcher(member).matches()) {
                int sep = member.indexOf('/');
                if (sep < 0 || UI_FOLDERS.contains(member.substring(0, sep))) return member;
            }
        }
        throw new IOException("数据包含未知文件：" + path);
    }

    private static Path resolveExisting(Path root, String name, Map<Path, Map<String, Path>> lookup)
            throws IOException {
        Path path = root;
        for (String component : name.split("/")) {
            Map<String, Path> children = lookup.get(path);
            if (children == null) {
                children = new HashMap<>();
                if (Files.exists(path, LinkOption.NOFOLLOW_LINKS)) {
                    if (!Files.isDirectory(path, LinkOption.NOFOLLOW_LINKS))
                        throw new IOException("已有资源目录不正确：" + path.getFileName());
                    try (DirectoryStream<Path> paths = Files.newDirectoryStream(path)) {
                        for (Path child : paths) {
                            String key = fold(child.getFileName().toString());
                            if (children.containsKey(key)) children.put(key, null);
                            else children.put(key, child);
                        }
                    }
                }
                lookup.put(path, children);
            }
            String key = fold(component);
            if (!children.containsKey(key)) {
                path = path.resolve(component);
                continue;
            }
            Path candidate = children.get(key);
            if (candidate == null) throw new IOException("已有资源路径大小写重复：" + component);
            if (Files.isSymbolicLink(candidate)) throw new IOException("资源不能使用链接：" + component);
            path = candidate;
        }
        return path;
    }

    private static String fold(String name) {
        return Normalizer.normalize(name, Normalizer.Form.NFC).toUpperCase(Locale.ROOT).toLowerCase(Locale.ROOT);
    }

    private static Path existingChild(Path parent, String name) throws IOException {
        Path exact = parent.resolve(name);
        if (!Files.exists(parent, LinkOption.NOFOLLOW_LINKS)) return exact;
        if (!Files.isDirectory(parent, LinkOption.NOFOLLOW_LINKS))
            throw new IOException("已有资源目录不正确：" + parent.getFileName());
        Path found = null;
        try (DirectoryStream<Path> candidates = Files.newDirectoryStream(parent)) {
            String key = fold(name);
            for (Path file : candidates) {
                if (!key.equals(fold(file.getFileName().toString()))) continue;
                if (found != null) throw new IOException("已有资源路径大小写重复：" + name);
                found = file;
            }
        }
        if (found != null && Files.isSymbolicLink(found)) throw new IOException("资源不能使用链接：" + name);
        return found != null ? found : exact;
    }

    private static void checkBytes(InputStream stream, OutputStream out, Entry entry, byte[] buffer,
                                   long done, long total, Progress progress) throws IOException {
        MessageDigest digest;
        try { digest = MessageDigest.getInstance("SHA-256"); }
        catch (NoSuchAlgorithmException impossible) { throw new IllegalStateException(impossible); }
        long count = 0;
        for (int n; (n = stream.read(buffer)) != -1; ) {
            if (n > entry.size - count) throw new IOException("资源大小校验失败：" + entry.name);
            digest.update(buffer, 0, n);
            if (out != null) out.write(buffer, 0, n);
            count += n;
            if (total > 0) progress.update(done + count, total);
        }
        byte[] actual = digest.digest();
        StringBuilder hex = new StringBuilder(64);
        for (byte b : actual) {
            hex.append(Character.forDigit((b & 0xf0) >> 4, 16));
            hex.append(Character.forDigit(b & 0xf, 16));
        }
        if (count != entry.size || !entry.hash.contentEquals(hex))
            throw new IOException("资源校验失败，不会替换现有文件：" + entry.name);
    }
}
