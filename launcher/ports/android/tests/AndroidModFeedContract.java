package org.pal4.port;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;

/** No network, installation or private key. Exact PC signing format, including the final LF. */
public final class AndroidModFeedContract {
    private AndroidModFeedContract() {}
    private static final String KEY = "31b5e2db05e50887c64b7e7918320d4087d439c0af2db4437010852baa27e591";
    private static final String SIG = "1db4518006a1b2ef332f8a8da3644e197c54de9ba08a58a85ed39c703500481b"
            + "df77ba696d320d9429a64ec89aaf9cb66f1ecdc7d22239394aca82e6325cf102";
    private static final String JSON = "{\"id\":\"demo.feed\",\"version\":\"1.2.3\",\"size\":3,"
            + "\"sha256\":\"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\","
            + "\"url\":\"https://example.invalid/demo.p4mod\"}\n";
    private interface Check { void run() throws IOException; }

    private static void reject(Check operation) {
        try { operation.run(); }
        catch (IOException expected) { return; }
        throw new AssertionError("invalid feed operation accepted");
    }

    public static void run() throws IOException {
        byte[] raw = JSON.getBytes(StandardCharsets.UTF_8);
        byte[] signature = new byte[64];
        for (int i = 0; i < signature.length; ++i)
            signature[i] = (byte) Integer.parseInt(SIG.substring(i*2, i*2+2), 16);
        AndroidModFeed.Trust pinned = id -> "demo.feed".equals(id) ? KEY : null;
        AndroidModFeed.Feed verified = AndroidModFeed.checked(raw, signature, pinned);
        if (!verified.id.equals("demo.feed") || !verified.version.equals("1.2.3") || verified.size != 3)
            throw new AssertionError("signed feed fields");
        reject(() -> AndroidModFeed.checked(Arrays.copyOf(raw, raw.length-1), signature, pinned));
        reject(() -> AndroidModFeed.checked(raw, signature, id -> null));
        reject(() -> AndroidModFeed.checked(raw, SIG.getBytes(StandardCharsets.US_ASCII), pinned));
        reject(() -> AndroidModFeed.checked(new byte[(1 << 20)+1], signature, pinned));
        byte[] broken = signature.clone();
        broken[17] ^= 1;
        reject(() -> AndroidModFeed.checked(raw, broken, pinned));
        if (AndroidModFeed.startAt(206, "bytes 1-2/3", 1, 3) != 1 ||
            AndroidModFeed.startAt(206, "bytes 2-2/3", 1, 3) != -1 ||
            AndroidModFeed.startAt(416, null, 1, 3) != -1 ||
            AndroidModFeed.startAt(200, null, 1, 3) != 0)
            throw new AssertionError("unsafe resume offset");
        reject(() -> AndroidModFeed.startAt(404, null, 0, 3));
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        reject(() -> AndroidModFeed.receive(new ByteArrayInputStream(new byte[]{1}), out, 3));
        AndroidModFeed.receive(new ByteArrayInputStream(new byte[]{2,3}), out, 2);
        if (!Arrays.equals(out.toByteArray(), new byte[]{1,2,3})) throw new AssertionError("lost partial");
        reject(() -> AndroidModFeed.receive(new ByteArrayInputStream(new byte[]{4,5}), out, 1));
        if (out.size() != 3) throw new AssertionError("overrun");
    }
}
