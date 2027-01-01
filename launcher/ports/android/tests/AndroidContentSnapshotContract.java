package org.pal4.port;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.util.Arrays;
/** Invoke only with an empty caller-owned test directory, never player data. */
final class AndroidContentSnapshotContract {
    static void run(Path empty) throws IOException {
        if(!Files.isDirectory(empty))throw new IOException("Expected empty sandbox");
        try(java.util.stream.Stream<Path> files=Files.list(empty)){if(files.findAny().isPresent())throw new IOException("Expected empty sandbox");}
        Path source=empty.resolve("content"),snapshot=empty.resolve("snapshot"),incoming=empty.resolve("incoming");
        byte[] first={1,2,3},second={4,5,6};Files.write(source,first);
        AndroidModFiles.snapshotArchive(source,snapshot);
        Files.write(incoming,second);Files.move(incoming,source,StandardCopyOption.ATOMIC_MOVE,StandardCopyOption.REPLACE_EXISTING);
        if(!Arrays.equals(Files.readAllBytes(snapshot),first) || !Arrays.equals(Files.readAllBytes(source),second))throw new IOException("Immutable snapshot was changed by replacement");
        boolean rejected=false;try{AndroidModFiles.snapshotArchive(source,snapshot);}catch(IOException expected){rejected=true;}
        if(!rejected || !Arrays.equals(Files.readAllBytes(snapshot),first))throw new IOException("Existing snapshot was overwritten");
    }
}
