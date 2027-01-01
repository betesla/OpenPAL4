package org.pal4.port;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.nio.file.attribute.BasicFileAttributes;
import java.security.MessageDigest;
import java.util.Locale;
import java.util.UUID;

/** Receiver-private copy-on-write save tree. A trial never acquires a campaign.
 * The caller supplies no directory names, save bytes, or generation numbers. */
final class EngineCampaign {
    private final Path directory, work;
    private final String expected;
    private static final LinkOption NOFOLLOW=LinkOption.NOFOLLOW_LINKS;

    static String digest(String... fields) throws Exception {
        MessageDigest hash=MessageDigest.getInstance("SHA-256");
        for(String field:fields) {
            byte[] value=field.getBytes(StandardCharsets.UTF_8);
            for(int n=24;n>=0;n-=8)hash.update((byte)(value.length>>>n));
            hash.update(value);
        }
        StringBuilder s=new StringBuilder();
        for(byte b:hash.digest())s.append(String.format(Locale.ROOT,"%02x",b&255));
        return s.toString();
    }

    private static Path folder(Path path,boolean create) throws IOException {
        if(create && Files.notExists(path,NOFOLLOW))Files.createDirectory(path);
        if(!Files.isDirectory(path,NOFOLLOW) || !path.toRealPath().equals(path))
            throw new IOException("不是本地私有分支目录");
        return path;
    }
    private static String head(Path dir) throws IOException {
        Path file=dir.resolve("HEAD");
        if(Files.notExists(file,NOFOLLOW))return "";
        if(!Files.isRegularFile(file,NOFOLLOW) || Files.size(file)>65)
            throw new IOException("引擎分支指针损坏");
        String data=new String(Files.readAllBytes(file),StandardCharsets.US_ASCII);
        if(!data.matches("[0-9a-f]{32}(\\n[0-9a-f]{32})?"))
            throw new IOException("无效引擎分支代号");
        return data;
    }

    // Same limits apply to both the checkout and the tree being published.
    private static void scan(Path src,Path target) throws IOException {
        Files.walkFileTree(src,new SimpleFileVisitor<Path>(){
            int entries;
            long bytes;
            void count(Path file)throws IOException {
                if(++entries>8192 || src.relativize(file).getNameCount()>24)
                    throw new IOException("引擎存档文件过多或层级过深");
            }
            @Override public FileVisitResult preVisitDirectory(Path dir,BasicFileAttributes attrs)throws IOException{
                count(dir);
                if(target!=null && !dir.equals(src))Files.createDirectory(target.resolve(src.relativize(dir)));
                return FileVisitResult.CONTINUE;
            }
            @Override public FileVisitResult visitFile(Path file,BasicFileAttributes attrs)throws IOException {
                count(file);
                if(!attrs.isRegularFile() || attrs.size()>(512L<<20)-bytes)
                    throw new IOException("引擎存档含链接、特殊文件或总量超限");
                bytes+=attrs.size();
                if(target!=null)Files.copy(file,target.resolve(src.relativize(file)),NOFOLLOW);
                return FileVisitResult.CONTINUE;
            }
        });
    }
    private static void discard(Path path) throws IOException {
        Files.walkFileTree(path,new SimpleFileVisitor<Path>(){
            @Override public FileVisitResult visitFile(Path file,BasicFileAttributes attrs)throws IOException {
                Files.delete(file);return FileVisitResult.CONTINUE;
            }
            @Override public FileVisitResult postVisitDirectory(Path dir,IOException e)throws IOException {
                if(e!=null)throw e;
                Files.delete(dir);return FileVisitResult.CONTINUE;
            }
        });
    }

    static synchronized EngineCampaign checkout(Path snapshot,String identity)throws IOException {
        if(!identity.matches("[0-9a-f]{64}") || !snapshot.getFileName().toString().matches("[0-9a-f]{32}")
                || !snapshot.getParent().getFileName().toString().equals("trial"))
            throw new IOException("引擎分支标识无效");
        Path mods=folder(snapshot.getParent().getParent(),false);
        Path root=folder(mods.resolve("engine-campaigns"),true);
        Path dir=folder(root.resolve(identity),true);
        String previous=head(dir);
        Path stage=Files.createDirectory(folder(snapshot,false).resolve("save"));
        if(!previous.isEmpty())scan(folder(dir.resolve(previous.substring(0,32)),false),stage);
        return new EngineCampaign(dir,stage,previous);
    }
    private EngineCampaign(Path dir,Path stage,String previous) {
        directory=dir;work=stage;expected=previous;
    }
    void commit()throws IOException {
        synchronized(EngineCampaign.class) {
            if(!head(folder(directory,false)).equals(expected))throw new IOException("分支已更新，请重新启动");
            scan(folder(work,false),null);
            String id=UUID.randomUUID().toString().replace("-","");
            Path published=directory.resolve(id);
            Path pending=directory.resolve("pending-"+id);
            String next=id+(expected.isEmpty()?"":"\n"+expected.substring(0,32));
            Files.write(pending,next.getBytes(StandardCharsets.US_ASCII),StandardOpenOption.CREATE_NEW,
                    StandardOpenOption.WRITE,StandardOpenOption.SYNC);
            try {
                Files.move(work,published,StandardCopyOption.ATOMIC_MOVE);
                try {
                    Files.move(pending,directory.resolve("HEAD"),StandardCopyOption.ATOMIC_MOVE,
                            StandardCopyOption.REPLACE_EXISTING);
                } catch(IOException e) {
                    try { discard(published); } catch(IOException ignored) {}
                    throw e;
                }
            } finally {
                try { Files.deleteIfExists(pending); } catch(IOException ignored) {}
            }
            if(expected.length()==65 && !expected.substring(33).equals(expected.substring(0,32)))
                try { discard(directory.resolve(expected.substring(33))); } catch(IOException ignored) {}
        }
    }
}
