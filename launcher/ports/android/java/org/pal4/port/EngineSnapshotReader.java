package org.pal4.port;

import android.content.Context;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.content.pm.ProviderInfo;
import android.net.Uri;

import java.io.File;
import java.io.FilterInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.FileVisitResult;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.SimpleFileVisitor;
import java.nio.file.StandardOpenOption;
import java.nio.file.attribute.BasicFileAttributes;
import java.util.HashSet;
import java.util.Set;
import org.json.JSONObject;
import org.json.JSONException;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Iterator;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/** Receives a read-only engine snapshot into a new, disposable private folder. */
final class EngineSnapshotReader {
    private static final long MAX_TOTAL=512L*1024*1024, MAX_ARCHIVE=520L*1024*1024;
    private static final long MAX_PACKAGE=64L*1024*1024, MAX_JSON=4L*1024*1024;
    private static final int MAX_PACKAGES=512, MAX_BLOCKS=8192;
    private static final long MAX_BLOCK=8L*1024*1024;
    private static final String MARKER=".engine-snapshot-owned";
    private EngineSnapshotReader() {}
    private static void token(String nonce) throws IOException {
        if(nonce==null || !nonce.matches("[0-9a-f]{32}"))throw new IOException("无效的引擎交接标识");
    }
    private static void ensureDirectory(Path path,boolean create) throws IOException {
        if(create && !Files.exists(path,LinkOption.NOFOLLOW_LINKS)) {
            try { Files.createDirectory(path); }
            catch(java.nio.file.FileAlreadyExistsException ignored) { /* validate below */ }
        }
        if(Files.isSymbolicLink(path) || !Files.isDirectory(path,LinkOption.NOFOLLOW_LINKS))
            throw new IOException("引擎交接目录无效或为符号链接");
    }
    private static Path trial(Context context,boolean create) throws IOException {
        Path files=context.getFilesDir().toPath().toAbsolutePath().normalize();ensureDirectory(files,false);
        Path mods=files.resolve("mods");ensureDirectory(mods,create);
        Path trial=mods.resolve("trial");ensureDirectory(trial,create);return trial;
    }
    private static void source(Context context,String sourcePackage,Uri uri,String nonce) throws IOException {
        if(sourcePackage==null || !sourcePackage.matches("[A-Za-z][A-Za-z0-9_]*(\\.[A-Za-z][A-Za-z0-9_]*)+"))
            throw new IOException("引擎交接来源包名无效");
        Uri expected=new Uri.Builder().scheme("content").authority(sourcePackage+".engine.snapshot")
            .appendPath("v1").appendPath(nonce).build();
        if(uri==null || !expected.equals(uri))throw new IOException("引擎交接 URI 不匹配");
        if(sourcePackage.equals(context.getPackageName()) &&
           (context.getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE)==0)
            throw new IOException("同应用交接仅限调试测试");
        try {
            PackageManager pm=context.getPackageManager();
            ApplicationInfo app=pm.getApplicationInfo(sourcePackage,0);
            if(app.uid==android.os.Process.myUid() &&
               (context.getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE)==0)
                throw new IOException("同 UID 交接仅限调试测试");
            ProviderInfo provider=pm.resolveContentProvider(expected.getAuthority(),0);
            if(provider==null || !sourcePackage.equals(provider.packageName) || provider.applicationInfo==null ||
               provider.applicationInfo.uid!=app.uid || !provider.grantUriPermissions || provider.exported)
                throw new IOException("引擎交接 provider 身份或权限不匹配");
        }catch(PackageManager.NameNotFoundException | SecurityException e){throw new IOException("无法核验交接来源",e);}
    }
    private static final class Limited extends FilterInputStream {
        private long count;
        Limited(InputStream source){super(source);}
        private void add(long n) throws IOException {if(n>0 && (count+=n)>MAX_ARCHIVE)throw new IOException("压缩快照超过上限");}
        @Override public int read() throws IOException {int value=super.read();if(value>=0)add(1);return value;}
        @Override public int read(byte[] data,int offset,int length) throws IOException {
            int n=in.read(data,offset,length);add(n);return n;
        }
    }
    /** Does not verify signatures or locks. Caller must run AndroidPlan.check on the result. */
    static File receive(Context context,String sourcePackage,Uri uri,String nonce) throws IOException {
        if(context==null)throw new IOException("引擎交接上下文缺失");
        token(nonce);source(context,sourcePackage,uri,nonce);
        Path parent=trial(context,true),destination=parent.resolve(nonce);
        // createDirectory is atomic: never overlay an existing session.
        try {Files.createDirectory(destination);}catch(java.nio.file.FileAlreadyExistsException e){throw new IOException("引擎交接目录已存在",e);}
        boolean complete=false,marked=false;
        try {
            Files.write(destination.resolve(MARKER),nonce.getBytes(StandardCharsets.US_ASCII),StandardOpenOption.CREATE_NEW,StandardOpenOption.WRITE);
            marked=true;
            Path library=destination.resolve("library");Files.createDirectory(library);
            Path store=destination.resolve("store");Files.createDirectory(store);
            Set<String> seen=new HashSet<>(), receivedBlocks=new HashSet<>();int packages=0;long total=0;
            InputStream source;
            try {source=context.getContentResolver().openInputStream(uri);}
            catch(SecurityException e){throw new IOException("没有交接读取授权",e);}
            if(source==null)throw new IOException("无法读取引擎交接流");
            try(ZipInputStream zip=new ZipInputStream(new Limited(source))){
                byte[] buffer=new byte[65536];ZipEntry entry;
                while((entry=zip.getNextEntry())!=null){
                    String name=entry.getName();long limit;Path output;
                    if(entry.isDirectory() || !seen.add(name))throw new IOException("交接归档包含重复项或目录项");
                    if(name.equals("profile.json") || name.equals("trust.json") || name.equals("lock.json") || name.equals("profile.lock")){
                        limit=MAX_JSON;output=destination.resolve(name);
                    }else if(name.matches("library/[a-z0-9][a-z0-9._-]{0,95}\\.p4mod") && !name.contains("..")){
                        if(++packages>MAX_PACKAGES)throw new IOException("交接包数量过多");
                        limit=MAX_PACKAGE;output=library.resolve(name.substring("library/".length()));
                    }else if(name.matches("store/[0-9a-f]{64}")){
                        if(receivedBlocks.size()>=MAX_BLOCKS)throw new IOException("交接内容块数量过多");
                        receivedBlocks.add(name.substring(6));limit=MAX_BLOCK;output=store.resolve(name.substring(6));
                    }else throw new IOException("交接归档包含非允许文件");
                    long size=0;MessageDigest digest=name.startsWith("store/") ? sha256() : null;
                    try(OutputStream out=Files.newOutputStream(output,StandardOpenOption.CREATE_NEW,StandardOpenOption.WRITE,LinkOption.NOFOLLOW_LINKS)){
                        int n;while((n=zip.read(buffer))!=-1){size+=n;total+=n;
                            if(size>limit || total>MAX_TOTAL)throw new IOException("解压快照超过上限");if(digest!=null)digest.update(buffer,0,n);out.write(buffer,0,n);}
                    }
                    if(digest!=null && (size==0 || !hex(digest.digest()).equals(name.substring(6))))
                        throw new IOException("交接内容块摘要不符："+name);
                    zip.closeEntry();
                }
            }
            if(packages==0 || !seen.contains("profile.json") || !seen.contains("trust.json") || !seen.contains("lock.json"))
                throw new IOException("引擎交接缺少必需文件");
            // Recompute the authoritative set from the signed packages and locked winners.
            JSONObject expected=AndroidPlan.blocks(destination.toFile());
            if(expected.length()!=receivedBlocks.size() || expected.length()>MAX_BLOCKS)
                throw new IOException("交接内容块与已签名胜者清单不符");
            try {
                for(Iterator<String> it=expected.keys();it.hasNext();){
                    String hash=it.next();long size=expected.getLong(hash);
                    if(!hash.matches("[0-9a-f]{64}") || size<=0 || size>MAX_BLOCK ||
                       !receivedBlocks.contains(hash) || Files.size(store.resolve(hash))!=size)
                        throw new IOException("交接内容块缺失或长度不符："+hash);
                }
            }catch(JSONException e){throw new IOException("签名内容块清单无效",e);}
            complete=true;return destination.toFile();
        } finally {
            if(!complete){
                if(marked)deleteOwned(destination,nonce);
                else {
                    if(Files.isSymbolicLink(destination))throw new IOException("拒绝清理链接目录");
                    Files.deleteIfExists(destination.resolve(MARKER));
                    Files.deleteIfExists(destination);
                }
            }
        }
    }
    private static MessageDigest sha256() throws IOException {
        try{return MessageDigest.getInstance("SHA-256");}catch(NoSuchAlgorithmException e){throw new IOException("SHA-256 不可用",e);}
    }
    private static String hex(byte[] bytes){StringBuilder out=new StringBuilder(bytes.length*2);for(byte b:bytes)out.append(String.format(java.util.Locale.ROOT,"%02x",b & 255));return out.toString();}
    private static void deleteOwned(Path destination,String nonce) throws IOException {
        if(Files.isSymbolicLink(destination) || !Files.isDirectory(destination,LinkOption.NOFOLLOW_LINKS))
            throw new IOException("拒绝清理非自有引擎交接目录");
        Path marker=destination.resolve(MARKER);
        if(Files.isSymbolicLink(marker) || !Files.isRegularFile(marker,LinkOption.NOFOLLOW_LINKS) ||
           Files.size(marker)!=32 || !nonce.equals(new String(Files.readAllBytes(marker),StandardCharsets.US_ASCII)))
            throw new IOException("拒绝清理未标记的引擎目录");
        Files.walkFileTree(destination,new SimpleFileVisitor<Path>(){
            @Override public FileVisitResult visitFile(Path file,BasicFileAttributes attrs) throws IOException {Files.delete(file);return FileVisitResult.CONTINUE;}
            @Override public FileVisitResult postVisitDirectory(Path dir,IOException error) throws IOException {
                if(error!=null)throw error;Files.delete(dir);return FileVisitResult.CONTINUE;}
        });
    }
    /** Deletes only the nonce's owned snapshot, never the app's saves or game data. */
    static void release(Context context,String nonce) throws IOException {
        if(context==null)throw new IOException("引擎交接上下文缺失");
        token(nonce);Path parent=trial(context,false),destination=parent.resolve(nonce);
        if(!Files.exists(destination,LinkOption.NOFOLLOW_LINKS))return;
        deleteOwned(destination,nonce);
    }
}
