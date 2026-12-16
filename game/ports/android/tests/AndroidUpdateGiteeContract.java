package org.pal4.port;

import java.net.URL;

public final class AndroidUpdateGiteeContract {
    private static final String REPO = "owner/repo";
    private static final String FILE = "OpenPAL4-Android-0.1.5-arm64-update.apk";

    private static void check(boolean expected, String address, String repo, String name) throws Exception {
        if (AndroidUpdateClient.trustedAttachmentRedirect(new URL(address), repo, name) != expected) {
            throw new AssertionError(address);
        }
    }

    private static void index() throws Exception {
        String hash = "a".repeat(64);
        AndroidUpdateClient.UpdateInfo update = AndroidUpdateClient.validateIndex(REPO, 6, "0.1.5", FILE, 100, hash, "android-v0.1.5-c6");
        if (update.versionCode != 6 || !update.versionName.equals("0.1.5") || !update.releaseNotes.isEmpty())
            throw new AssertionError("legacy index");
        String notes = "修复战斗音乐\n- 改善稳定性\t<纯文本>";
        AndroidUpdateClient.UpdateInfo withNotes = AndroidUpdateClient.validateIndex(
            REPO, 6, "0.1.5", FILE, 100, hash, "android-v0.1.5-c6", notes);
        if (!withNotes.releaseNotes.equals(notes)) throw new AssertionError("release notes changed");
        String boundary = "更".repeat(1200);
        if (!AndroidUpdateClient.validateIndex(REPO, 6, "0.1.5", FILE, 100, hash,
                "android-v0.1.5-c6", boundary).releaseNotes.equals(boundary))
            throw new AssertionError("release notes limit");
        for (Object invalid : new Object[] {null, 12, true, new Object(), "x".repeat(1201),
                "a" + (char) 0 + "b", "a" + (char) 127 + "b"}) {
            try {
                AndroidUpdateClient.validateIndex(REPO, 6, "0.1.5", FILE, 100, hash,
                    "android-v0.1.5-c6", invalid);
                throw new AssertionError("invalid release notes accepted");
            } catch (java.io.IOException expected) { }
        }
        for (int i = 0; i < 5; i++) {
            try {
                AndroidUpdateClient.validateIndex(REPO, i == 0 ? 7 : 6, "0.1.5", i == 1 ? "../bad.apk" : FILE,
                    i == 2 ? 0 : 100, i == 3 ? "bad" : hash, i == 4 ? "../evil" : "android-v0.1.5-c6");
                throw new AssertionError("invalid index accepted");
            } catch (java.io.IOException expected) { }
        }
        String raw = "https://raw.giteeusercontent.com/owner/repo/raw/android-update/latest.json?signature=example";
        if (!AndroidUpdateClient.trustedIndexRedirect(new URL(raw), REPO) ||
            AndroidUpdateClient.trustedIndexRedirect(new URL(raw.replace("raw.giteeusercontent.com", "evil.example")), REPO) ||
            AndroidUpdateClient.trustedIndexRedirect(new URL(raw.replace("android-update", "main")), REPO) ||
            AndroidUpdateClient.trustedIndexRedirect(new URL(raw.replace("https:", "http:")), REPO))
            throw new AssertionError("raw redirect trust");
    }

    public static void main(String[] args) throws Exception {
        index();
        if (!AndroidUpdateRestart.matches(100, 200, 6, 6) ||
            AndroidUpdateRestart.matches(100, 200, 6, 5) ||
            AndroidUpdateRestart.matches(100, 200, 6, 7) ||
            AndroidUpdateRestart.matches(100, 200, 0, 0) ||
            AndroidUpdateRestart.matches(0, 200, 6, 6) ||
            AndroidUpdateRestart.matches(200, 100, 6, 6) ||
            AndroidUpdateRestart.matches(100, 100 + 31 * 60_000, 6, 6))
            throw new AssertionError("restart must match the recent requested update");
        check(true, "https://gitee.com/owner/repo/attach_files/123/download/" + FILE, REPO, FILE);
        check(true, "https://foruda.gitee.com/attach_file/123/" + FILE + "?token=example", REPO, FILE);
        check(true, "https://foruda.gitee.com/attach_file/123/latest.json", REPO, "latest.json");
        check(true, "https://foruda.gitee.com/attach_file/1796547838807691833/openpal4-android-0.1.6-arm64-update.apk?token=example",
            "betesla/OpenPAL4", "OpenPAL4-Android-0.1.6-arm64-update.apk");
        check(false, "https://foruda.gitee.com/ATTACH_FILE/123/" + FILE, REPO, FILE);
        check(false, "https://foruda.gitee.com/attach_file/123/" + FILE + ".zip", REPO, FILE);
        check(false, "http://foruda.gitee.com/attach_file/123/" + FILE, REPO, FILE);
        check(false, "https://foruda.gitee.com.evil.example/attach_file/123/" + FILE, REPO, FILE);
        check(false, "https://evil.example/attach_file/123/" + FILE, REPO, FILE);
        check(false, "https://foruda.gitee.com:8443/attach_file/123/" + FILE, REPO, FILE);
        check(false, "https://user@foruda.gitee.com/attach_file/123/" + FILE, REPO, FILE);
        check(false, "https://foruda.gitee.com/attach_file/123/" + FILE + "#fragment", REPO, FILE);
        check(false, "https://gitee.com/other/repo/attach_files/123/download/" + FILE, REPO, FILE);
        check(false, "https://gitee.com/owner/repo/attach_files/123/download/" + FILE + "?other=1", REPO, FILE);
        check(false, "https://foruda.gitee.com/attach_file/123/another.apk", REPO, FILE);
        check(false, "https://gitee.com/owner/repo/sign_in", REPO, FILE);
        check(false, "https://foruda.gitee.com/attach_file/123/%2e%2e/" + FILE, REPO, FILE);
        try {
            AndroidUpdateClient.check();
            throw new AssertionError("Empty configuration unexpectedly made a request");
        } catch (java.io.IOException error) {
            if (!error.getMessage().contains("Gitee") || !error.getMessage().contains("未配置")) throw error;
        }
        System.out.println("Gitee update index/tag/URL/no-source contract: PASS");
    }
}
