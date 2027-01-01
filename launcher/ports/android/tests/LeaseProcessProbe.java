package org.pal4.port;
import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.nio.channels.FileChannel;
import java.nio.channels.FileLock;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
/** Launched only by the isolated instrumentation sandbox under its own UID. */
public final class LeaseProcessProbe {
    public static void main(String[] args) throws Exception {
        try(FileChannel channel=FileChannel.open(java.nio.file.Paths.get(args[0]),StandardOpenOption.READ,StandardOpenOption.WRITE);
            FileLock lock=channel.lock(0,Long.MAX_VALUE,true)){
            if(!lock.isShared())throw new IllegalStateException("shared lock unavailable");
            System.out.println("LOCKED");System.out.flush();System.in.read();
        }
    }
}
