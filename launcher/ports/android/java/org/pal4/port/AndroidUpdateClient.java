package org.pal4.port;

import android.content.Context;
import android.content.IntentSender;
import android.content.pm.PackageInstaller;
import android.os.Build;
import android.util.Log;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InterruptedIOException;
import java.io.OutputStream;
import java.net.URL;
import java.net.SocketTimeoutException;
import java.util.function.BooleanSupplier;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.function.IntConsumer;

import javax.net.ssl.HttpsURLConnection;

final class AndroidUpdateClient {
    private static final int MAX_INDEX_BYTES = 4096;
    private static final class NativeManifest {
        static { System.loadLibrary("pal4_launcher"); }
        static native byte[][] parse(byte[] json) throws IOException;
    }

    static final class UpdateInfo {
        final int versionCode;
        final String versionName;
        final String fileName;
        final long size;
        final String sha256;
        final String releaseNotes;
        final String coreVersion;
        private final String tag;

        private UpdateInfo(int versionCode, String versionName, String fileName, long size, String sha256,
                           String tag, String releaseNotes, String coreVersion) {
            this.versionCode = versionCode;
            this.versionName = versionName;
            this.fileName = fileName;
            this.size = size;
            this.sha256 = sha256;
            this.releaseNotes = releaseNotes;
            this.coreVersion = coreVersion;
            this.tag = tag;
        }

        boolean isNewerThan(int installedVersionCode) {
            return versionCode > installedVersionCode;
        }
    }

    private AndroidUpdateClient() {}

    interface Attempt<T> { T run(String source) throws IOException; }

    private static void active(BooleanSupplier cancelled) throws InterruptedIOException {
        if (cancelled.getAsBoolean() || Thread.currentThread().isInterrupted())
            throw new InterruptedIOException("更新已取消。");
    }

    // Parsing and integrity checks belong inside each attempt. An HTTP timeout
    // is recoverable, whereas a cancelled request must never start a new one.
    static <T> T firstVerified(String[] sources, BooleanSupplier cancelled, Attempt<T> attempt) throws IOException {
        IOException failure = new IOException("未配置更新源。");
        for (String source : sources) {
            active(cancelled);
            try {
                return attempt.run(source);
            } catch (IOException error) {
                active(cancelled);
                if (error instanceof InterruptedIOException && !(error instanceof SocketTimeoutException)) throw error;
                failure = error;
            }
        }
        throw failure;
    }

    static UpdateInfo check(BooleanSupplier cancelled) throws IOException {
        if (!BuildConfig.ONLINE_UPDATES) throw new IOException("未配置在线更新。");
        UpdateInfo update = firstVerified(UpdateSources.manifests("android-release"), cancelled,
            source -> parseIndex(text(open(source, false, cancelled), MAX_INDEX_BYTES)));
        active(cancelled);
        String notes = AndroidUpdateNotes.forUpgrade(BuildConfig.VERSION_CODE, update.versionCode,
            update.versionName, update.releaseNotes, () ->
                firstVerified(UpdateSources.notes(), cancelled, source -> text(open(source, true, cancelled), 512 * 1024)));
        active(cancelled);
        return new UpdateInfo(update.versionCode, update.versionName, update.fileName, update.size,
            update.sha256, update.tag, notes, update.coreVersion);
    }

    static UpdateInfo parseIndex(String json) throws IOException {
        byte[] bytes = json.getBytes(StandardCharsets.UTF_8);
        if (bytes.length > MAX_INDEX_BYTES) throw new IOException("更新清单过大。");
        try {
            byte[][] fields = NativeManifest.parse(bytes);
            if (fields == null || fields.length != 8) throw new IOException("更新清单解析结果无效。");
            String[] value = new String[fields.length];
            for (int i = 0; i < fields.length; ++i) value[i] = new String(fields[i], StandardCharsets.UTF_8);
            return new UpdateInfo(Integer.parseInt(value[0]), value[1], value[2], Long.parseLong(value[3]),
                                  value[5], value[4], value[6], value[7]);
        } catch (LinkageError | NumberFormatException error) {
            throw new IOException("无法加载安卓更新清单校验器。", error);
        }
    }

    static boolean trustedRedirect(URL source, URL target) {
        if (!"https".equals(source.getProtocol()) || !"https".equals(target.getProtocol()) ||
            target.getUserInfo() != null || target.getRef() != null ||
            (target.getPort() != -1 && target.getPort() != 443)) return false;
        String cdn;
        if ("cnb.cool".equalsIgnoreCase(source.getHost())) cdn = "asset.cnb.cool";
        else if ("github.com".equalsIgnoreCase(source.getHost())) cdn = "release-assets.githubusercontent.com";
        else return false;
        return cdn.equalsIgnoreCase(target.getAuthority()) || (cdn + ":443").equalsIgnoreCase(target.getAuthority());
    }

    private static HttpsURLConnection open(String address, boolean history, BooleanSupplier cancelled) throws IOException {
        URL url = new URL(address);
        for (;;) {
            active(cancelled);
            if (!"https".equals(url.getProtocol())) throw new IOException("拒绝非 HTTPS 更新地址。");
            HttpsURLConnection connection = connect(url);
            if (history) {
                connection.setConnectTimeout(3000);
                connection.setReadTimeout(4000);
            }
            boolean handover = false;
            try {
                int status = connection.getResponseCode();
                if (status == 200) {
                    handover = true;
                    return connection;
                }
                if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
                    String location = connection.getHeaderField("Location");
                    if (location == null) throw new IOException("更新重定向缺少目标。");
                    URL next = new URL(url, location);
                    // A CDN cannot redirect again, even to another official source.
                    if (!trustedRedirect(url, next)) throw new IOException("更新重定向到不受信任的地址。");
                    url = next;
                    continue;
                }
                throw new IOException("更新请求失败（HTTP " + status + "）。");
            } finally {
                if (!handover) connection.disconnect();
            }
        }
    }

    private static String text(HttpsURLConnection connection, int maxBytes) throws IOException {
        try (InputStream input = response(connection, maxBytes);
             ByteArrayOutputStream bytes = new ByteArrayOutputStream()) {
            byte[] buffer = new byte[4096];
            for (int count; (count = input.read(buffer)) != -1; ) {
                if (bytes.size() + count > maxBytes) throw new IOException("更新元数据过大。");
                bytes.write(buffer, 0, count);
            }
            return StandardCharsets.UTF_8.newDecoder().decode(java.nio.ByteBuffer.wrap(bytes.toByteArray())).toString();
        } finally {
            connection.disconnect();
        }
    }

    static int download(Context context, UpdateInfo update, IntConsumer progress,
                        BooleanSupplier cancelled) throws IOException {
        return firstVerified(UpdateSources.assets(update.tag, update.fileName), cancelled, source -> {
            progress.accept(0);
            return downloadFrom(context, update, progress, cancelled, source);
        });
    }

    private static int downloadFrom(Context context, UpdateInfo update, IntConsumer progress,
                                    BooleanSupplier cancelled, String source) throws IOException {
        PackageInstaller installer = context.getPackageManager().getPackageInstaller();
        PackageInstaller.SessionParams params =
            new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
        params.setAppPackageName(context.getPackageName());
        params.setSize(update.size);
        if (Build.VERSION.SDK_INT >= 31) {
            params.setRequireUserAction(PackageInstaller.SessionParams.USER_ACTION_REQUIRED);
        }

        int sessionId = installer.createSession(params);
        boolean verified = false;
        try {
            HttpsURLConnection connection = open(source, false, cancelled);
            try (InputStream input = response(connection, update.size);
                 PackageInstaller.Session session = installer.openSession(sessionId);
                 OutputStream output = session.openWrite("base.apk", 0, update.size)) {
                transfer(input, output, update.size, update.sha256, progress, cancelled);
                session.fsync(output);
            } finally {
                connection.disconnect();
            }
            active(cancelled);
            progress.accept(100);
            verified = true;
            return sessionId;
        } finally {
            if (!verified) abandon(context, sessionId);
        }
    }

    static void transfer(InputStream input, OutputStream output, long size, String checksum,
                         IntConsumer progress, BooleanSupplier cancelled) throws IOException {
        MessageDigest digest = sha256();
        byte[] buffer = new byte[128 * 1024];
        long written = 0;
        long lastProgress = System.nanoTime();
        for (int count; (count = input.read(buffer)) != -1; ) {
            active(cancelled);
            written += count;
            if (written > size) throw new IOException("更新包大小与清单不符。");
            output.write(buffer, 0, count);
            digest.update(buffer, 0, count);
            long now = System.nanoTime();
            if (now - lastProgress >= 150_000_000L) {
                progress.accept((int) Math.min(99, written * 100 / size));
                lastProgress = now;
            }
        }
        if (written != size) throw new IOException("更新包下载不完整。");
        if (!checksum.equalsIgnoreCase(hex(digest.digest()))) {
            throw new IOException("更新包 SHA-256 校验失败。");
        }
    }

    static void commit(Context context, int sessionId, IntentSender callback) throws IOException {
        try (PackageInstaller.Session session =
                 context.getPackageManager().getPackageInstaller().openSession(sessionId)) {
            session.commit(callback);
        }
    }

    static void abandon(Context context, int sessionId) {
        try {
            context.getPackageManager().getPackageInstaller().abandonSession(sessionId);
        } catch (RuntimeException error) {
            Log.d("PAL4", "Update session already closed: " + sessionId, error);
        }
    }

    private static HttpsURLConnection connect(URL url) throws IOException {
        HttpsURLConnection connection = (HttpsURLConnection) url.openConnection();
        connection.setConnectTimeout(10000);
        connection.setReadTimeout(30000);
        connection.setInstanceFollowRedirects(false);
        connection.setUseCaches(false);
        connection.setRequestProperty("Accept-Encoding", "identity");
        return connection;
    }

    private static InputStream response(HttpsURLConnection connection, long maxSize) throws IOException {
        int status = connection.getResponseCode();
        if (status != 200) throw new IOException("更新服务器返回 HTTP " + status + "。");
        if (connection.getContentLengthLong() > maxSize) throw new IOException("更新文件大小超出清单限制。");
        return connection.getInputStream();
    }

    private static MessageDigest sha256() {
        try {
            return MessageDigest.getInstance("SHA-256");
        } catch (NoSuchAlgorithmException error) {
            throw new AssertionError(error);
        }
    }

    private static String hex(byte[] bytes) {
        StringBuilder result = new StringBuilder(bytes.length * 2);
        for (byte value : bytes) {
            result.append(Character.forDigit((value & 0xff) >>> 4, 16));
            result.append(Character.forDigit(value & 0xf, 16));
        }
        return result.toString();
    }
}
