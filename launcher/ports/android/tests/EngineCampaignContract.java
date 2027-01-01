package org.pal4.port;

import java.io.IOException;
import java.nio.file.*;
import java.nio.file.attribute.BasicFileAttributes;
import java.util.UUID;

/** No Android, APK, real saves, or game data. Compile together with EngineCampaign.java. */
public final class EngineCampaignContract {
    private static Path trial;
    private static Path snapshot()throws IOException {
        return Files.createDirectory(trial.resolve(UUID.randomUUID().toString().replace("-","")));
    }
    private interface Action {void run()throws Exception;}
    private static void reject(Action f)throws Exception{
        try { f.run(); }catch(IOException expected){return;}
        throw new AssertionError("invalid campaign accepted");
    }
    private static void check(boolean condition) {
        if(!condition)throw new AssertionError();
    }
    private static Path slot(Path root){return root.resolve("save/.resume/save/0.dat");}
    private static void run(Path root)throws Exception {
        trial=Files.createDirectory(root.resolve("trial"));
        String a=EngineCampaign.digest("slot-v2","ab","c","same-lock");
        String b=EngineCampaign.digest("slot-v2","a","bc","same-lock");
        check(!a.equals(b));
        check(!a.equals(EngineCampaign.digest("slot-v2","ab","c","new-lock")));
        reject(()->EngineCampaign.checkout(snapshot(),"../outside"));
        Path first=snapshot();
        EngineCampaign tx=EngineCampaign.checkout(first,a);
        Files.createDirectories(slot(first).getParent());
        Files.write(slot(first),new byte[]{11});
        tx.commit();
        Path dir=root.resolve("engine-campaigns").resolve(a);
        byte[] stable=Files.readAllBytes(dir.resolve("HEAD"));
        Path abandoned=snapshot();
        EngineCampaign.checkout(abandoned,a);
        Files.write(slot(abandoned),new byte[]{99});
        check(java.util.Arrays.equals(stable,Files.readAllBytes(dir.resolve("HEAD"))));
        Path other=snapshot();
        EngineCampaign.checkout(other,b);
        check(!Files.exists(slot(other)));
        Path second=snapshot(),late=snapshot();
        EngineCampaign tx2=EngineCampaign.checkout(second,a), stale=EngineCampaign.checkout(late,a);
        check(Files.readAllBytes(slot(second))[0]==11);
        Files.write(slot(second),new byte[]{22});
        tx2.commit();
        reject(stale::commit);
        Path bad=snapshot();
        EngineCampaign invalid=EngineCampaign.checkout(bad,a);
        Path deep=bad.resolve("save");
        for(int i=0;i<26;i++)deep=Files.createDirectory(deep.resolve("d"));
        reject(invalid::commit);
        Path again=snapshot();
        EngineCampaign tx3=EngineCampaign.checkout(again,a);
        check(Files.readAllBytes(slot(again))[0]==22);
        tx3.commit();
        int generations=0;
        try(DirectoryStream<Path> list=Files.newDirectoryStream(dir)){
            for(Path p:list)if(Files.isDirectory(p))generations++;
        }
        check(generations==2);
        Files.write(dir.resolve("HEAD"),new byte[]{'.','.'});
        reject(()->EngineCampaign.checkout(snapshot(),a));
    }
    public static void main(String[] ignored)throws Exception {
        Path root=Files.createTempDirectory("pal4-engine-contract").toRealPath();
        try {run(root);System.out.println("engine campaign PASS");}
        finally {
            Files.walkFileTree(root,new SimpleFileVisitor<Path>(){
                @Override public FileVisitResult visitFile(Path file,BasicFileAttributes attrs)throws IOException {
                    Files.delete(file);return FileVisitResult.CONTINUE;
                }
                @Override public FileVisitResult postVisitDirectory(Path dir,IOException e)throws IOException {
                    if(e!=null)throw e;
                    Files.delete(dir);return FileVisitResult.CONTINUE;
                }
            });
        }
    }
}
