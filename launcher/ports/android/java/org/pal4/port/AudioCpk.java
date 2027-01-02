package org.pal4.port;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Path;
import java.util.List;
import java.util.function.BooleanSupplier;

/** Narrow Android binding for the shared Steam audio archive catalog and builder. */
final class AudioCpk {
    static { System.loadLibrary("pal4_launcher"); }
    private AudioCpk() {}

    private static native byte[] nativeExpectedDigest(int kind) throws IOException;
    private static native byte[] nativeBuild(int kind, byte[][] inputs, byte[] output,
                                             BooleanSupplier cancellation) throws IOException;

    static String expectedDigest(int kind) throws IOException {
        return new String(nativeExpectedDigest(kind), StandardCharsets.US_ASCII);
    }

    static String build(int kind, List<Path> inputs, Path output, BooleanSupplier cancellation) throws IOException {
        byte[][] paths = new byte[inputs.size()][];
        for (int i = 0; i < inputs.size(); i++)
            paths[i] = inputs.get(i).toAbsolutePath().toString().getBytes(StandardCharsets.UTF_8);
        return new String(nativeBuild(kind, paths, output.toAbsolutePath().toString().getBytes(StandardCharsets.UTF_8),
            cancellation), StandardCharsets.US_ASCII);
    }

}
