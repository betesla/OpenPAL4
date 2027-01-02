package org.pal4.port;

import org.json.JSONObject;
import org.json.JSONException;
import java.nio.charset.StandardCharsets;

/** Owns the native LAN service across launcher configuration changes. */
final class LauncherLan implements AutoCloseable {
    static {
        System.loadLibrary("pal4_launcher");
    }
    private long handle;
    private static byte[] utf8(String s) {
        return s.getBytes(StandardCharsets.UTF_8);
    }
    private static native long create(byte[] root, byte[] privateDir, byte[] name);
    private static native void destroy(long handle);
    private static native byte[] snapshot(long handle);
    private static native void configure(long handle, boolean enabled, boolean share, boolean sync);
    private static native void command(long handle, int action, byte[] argument);
    LauncherLan(String root, String privateDir, String name) {
        handle = create(utf8(root), utf8(privateDir), utf8(name));
    }
    synchronized JSONObject state() {
        if (handle == 0)
            throw new IllegalStateException("局域网服务已关闭");
        try {
            return new JSONObject(new String(snapshot(handle), StandardCharsets.UTF_8));
        } catch (JSONException e) {
            throw new IllegalStateException("局域网状态无效", e);
        }
    }
    synchronized void configure(boolean on, boolean share, boolean sync) {
        if (handle != 0)
            configure(handle, on, share, sync);
    }
    synchronized void command(int action, String arg) {
        if (handle != 0)
            command(handle, action, utf8(arg == null ? "" : arg));
    }
    synchronized void pause() {
        command(8, "");
    }
    synchronized void resume() {
        command(9, "");
    }
    @Override
    public synchronized void close() {
        if (handle != 0) {
            destroy(handle);
            handle = 0;
        }
    }
}
