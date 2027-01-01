package org.pal4.port;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;

/** Lightweight launcher probe only; the game validates the complete archive on load. */
final class BackgroundSave {
    private static final byte[] FLAG = "GA_SERIALIZE_FLAG".getBytes(StandardCharsets.US_ASCII);

    private BackgroundSave() {}

    // The resolver supplies an opaque SHA-256 identity, never a path.
    // Only the game may initialize a campaign (including its config files).
    static File activeRoot(File root, String key) throws IOException {
        if (key.isEmpty()) return root;
        if (!key.matches("[0-9a-f]{64}")) throw new IOException("无效存档分支");
        File folder = new File(new File(root.getCanonicalFile(), ".pal4-profiles"), key);
        File saves = new File(folder, "save");
        if (!saves.isDirectory() || !saves.equals(saves.getCanonicalFile()))
            throw new IOException("请先启动一次当前玩法以建立独立存档");
        return folder;
    }

    static boolean available(File root) {
        File checkpoint = new File(root, ".resume/save/0.dat");
        if (!checkpoint.isFile()) return false;
        try (RandomAccessFile input = new RandomAccessFile(checkpoint, "r")) {
            long start = 0, end = input.length();
            // P4LAY001 embeds the base after five bounded UTF-8 fields. This
            // probe only decides whether to offer Continue; native checks CRC.
            if (input.readLong() == 0x50344c4159303031L) {
                if (end > (64L << 20)) return false;
                for (int i = 0; i < 5; ++i) {
                    long n = Integer.toUnsignedLong(Integer.reverseBytes(input.readInt()));
                    if (n > 256 || input.getFilePointer() + n + 4 > end) return false;
                    input.seek(input.getFilePointer() + n);
                }
                long size = Integer.toUnsignedLong(Integer.reverseBytes(input.readInt()));
                start = input.getFilePointer();
                if (start + size + 16 > end) return false;
                end = start + size;
            } else input.seek(0);
            long length = Integer.toUnsignedLong(Integer.reverseBytes(input.readInt()));
            long offset = start + 4L + length + 52;
            if (offset + 4 + FLAG.length > end) return false;
            input.seek(offset);
            if (Integer.reverseBytes(input.readInt()) != FLAG.length) return false;
            byte[] marker = new byte[FLAG.length];
            input.readFully(marker);
            return Arrays.equals(FLAG, marker);
        } catch (IOException unavailable) {
            return false;
        }
    }
}
