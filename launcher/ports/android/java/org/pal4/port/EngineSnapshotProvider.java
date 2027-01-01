package org.pal4.port;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.net.Uri;
import android.os.Binder;
import android.os.ParcelFileDescriptor;
import android.os.SystemClock;

import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.channels.Channels;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
import java.nio.file.attribute.BasicFileAttributes;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import org.json.JSONObject;
import org.json.JSONException;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Iterator;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/** Temporary, UID-bound read-only transfer of an already prepared MOD lock. */
public final class EngineSnapshotProvider extends ContentProvider {
    private static final long TTL_MS=2*60*1000L, MAX_TOTAL=512L*1024*1024, MAX_PACKAGE=64L*1024*1024, MAX_JSON=4L*1024*1024;
    private static final int MAX_PACKAGES=512, MAX_BLOCKS=8192;
    private static final long MAX_BLOCK=8L*1024*1024;
    private static final Map<String,Lease> LEASES=new HashMap<>();
    private static final class Lease {
        final String target; final int uid; final long expiry; final Path directory,zip; final Uri uri;
        Lease(String target,int uid,long expiry,Path directory,Uri uri){this.target=target;this.uid=uid;this.expiry=expiry;this.directory=directory;this.zip=directory.resolve("snapshot.zip");this.uri=uri;}
    }
    private static final class Member {
        final Path path; final String name; final long limit;
        Member(Path path,String name,long limit){this.path=path;this.name=name;this.limit=limit;}
    }
    private static Uri uri(Context context,String nonce){
        return new Uri.Builder().scheme("content").authority(context.getPackageName()+".engine.snapshot")
            .appendPath("v1").appendPath(nonce).build();
    }
    private static void nonce(String value) throws IOException {
        if(value==null || !value.matches("[0-9a-f]{32}"))throw new IOException("无效的一次性交接标识");
    }
    private static void directory(Path path) throws IOException {
        if(Files.isSymbolicLink(path) || !Files.isDirectory(path,LinkOption.NOFOLLOW_LINKS))throw new IOException("交接目录无效或为符号链接");
    }
    private static void regular(Path path,long max) throws IOException {
        if(Files.isSymbolicLink(path) || !Files.isRegularFile(path,LinkOption.NOFOLLOW_LINKS) || Files.size(path)>max)
            throw new IOException("交接文件无效、过大或为符号链接");
    }
    private static void remove(Lease lease) {
        try {Files.deleteIfExists(lease.zip);}catch(IOException ignored){}
        try {Files.deleteIfExists(lease.directory);}catch(IOException ignored){}
    }
    private static void expire(Context context) {
        long now=SystemClock.elapsedRealtime();
        java.util.Iterator<Map.Entry<String,Lease>> it=LEASES.entrySet().iterator();
        while(it.hasNext()) {Lease lease=it.next().getValue();if(now>=lease.expiry){
            context.revokeUriPermission(lease.uri,android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION);remove(lease);it.remove();}}
    }
    /** Call on a worker thread, after independent target certificate/ABI checks. */
    static Uri issue(Context context,String targetPackage,String nonce,File modsLive) throws IOException {
        nonce(nonce);
        if(context==null || targetPackage==null || modsLive==null)throw new IOException("交接参数缺失");
        Context app=context.getApplicationContext();
        try(AndroidContentLease contentGuard=AndroidContentLease.player(app)) {
        final int uid;
        try { uid=app.getPackageManager().getApplicationInfo(targetPackage,0).uid; }
        catch(PackageManager.NameNotFoundException e){throw new IOException("目标引擎未安装",e);}
        if(uid==android.os.Process.myUid() && (app.getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE)==0)
            throw new IOException("同应用交接仅限调试测试");
        Path live=modsLive.toPath().toAbsolutePath().normalize();
        Path expected=app.getFilesDir().toPath().toAbsolutePath().normalize().resolve("mods").resolve("live");
        if(!live.equals(expected))throw new IOException("只能交接本应用已准备的 MOD 快照");
        directory(app.getFilesDir().toPath());directory(expected.getParent());directory(live);
        Path library=live.resolve("library");directory(library);
        List<Member> members=new ArrayList<>();
        for(String name:new String[]{"profile.json","trust.json","lock.json","profile.lock"}){
            Path path=live.resolve(name);
            if(name.equals("profile.lock") && !Files.exists(path,LinkOption.NOFOLLOW_LINKS))continue;
            regular(path,MAX_JSON);members.add(new Member(path,name,MAX_JSON));
        }
        try(java.nio.file.DirectoryStream<Path> entries=Files.newDirectoryStream(library)){
            for(Path file:entries){
                String name=file.getFileName().toString();
                if(!name.matches("[a-z0-9][a-z0-9._-]{0,95}\\.p4mod") || name.contains(".."))throw new IOException("交接包名称无效");
                regular(file,MAX_PACKAGE);members.add(new Member(file,"library/"+name,MAX_PACKAGE));
                if(members.size()>MAX_PACKAGES+4)throw new IOException("交接包数量过多");
            }
        }
        if(members.size()<=4 && !Files.exists(live.resolve("profile.lock"),LinkOption.NOFOLLOW_LINKS)){
            if(members.size()<=3)throw new IOException("交接包为空");
        }else if(members.size()<=4)throw new IOException("交接包为空");
        // Native planner verifies signatures and lock, selecting only winning resources.
        JSONObject blocks=AndroidPlan.blocks(live.toFile());
        if(blocks.length()>MAX_BLOCKS)throw new IOException("交接内容块数量超过上限");
        if(blocks.length()>0){
            Path store=expected.getParent().resolve("store");directory(store);
            try {
                for(Iterator<String> it=blocks.keys();it.hasNext();){
                    String hash=it.next(); long size=blocks.getLong(hash);
                    if(!hash.matches("[0-9a-f]{64}") || size<=0 || size>MAX_BLOCK)
                        throw new IOException("签名内容块描述无效");
                    Path block=store.resolve(hash);regular(block,MAX_BLOCK);
                    if(Files.size(block)!=size)throw new IOException("内容块长度不符："+hash);
                    members.add(new Member(block,"store/"+hash,size));
                }
            }catch(JSONException e){throw new IOException("签名内容块清单无效",e);}
        }
        members.sort((a,b)->a.name.compareTo(b.name));
        synchronized(LEASES){expire(app);if(LEASES.containsKey(nonce))throw new IOException("交接标识已使用");
            Path cache=app.getCacheDir().toPath();directory(cache);
            Path temp=Files.createTempDirectory(cache,"engine-snapshot-");
            Lease lease=new Lease(targetPackage,uid,SystemClock.elapsedRealtime()+TTL_MS,temp,uri(app,nonce));
            try {
                long total=0;
                try(OutputStream output=Files.newOutputStream(lease.zip,StandardOpenOption.CREATE_NEW,StandardOpenOption.WRITE);
                    ZipOutputStream zip=new ZipOutputStream(output)){
                    byte[] buffer=new byte[65536];
                    for(Member member:members){
                        regular(member.path,member.limit);
                        BasicFileAttributes before=Files.readAttributes(member.path,BasicFileAttributes.class,LinkOption.NOFOLLOW_LINKS);
                        zip.putNextEntry(new ZipEntry(member.name));long size=0;
                        MessageDigest digest=member.name.startsWith("store/") ? sha256() : null;
                        try(InputStream input=Channels.newInputStream(Files.newByteChannel(member.path,StandardOpenOption.READ,LinkOption.NOFOLLOW_LINKS))){
                            int n;while((n=input.read(buffer))!=-1){size+=n;total+=n;if(size>member.limit || total>MAX_TOTAL)throw new IOException("交接内容超过上限");if(digest!=null)digest.update(buffer,0,n);zip.write(buffer,0,n);}
                        }
                        zip.closeEntry();
                        if(digest!=null && (size!=member.limit || !hex(digest.digest()).equals(member.name.substring(6))))
                            throw new IOException("内容块摘要不符："+member.name);
                        BasicFileAttributes after=Files.readAttributes(member.path,BasicFileAttributes.class,LinkOption.NOFOLLOW_LINKS);
                        if(size!=before.size() || before.size()!=after.size() || !before.lastModifiedTime().equals(after.lastModifiedTime()) ||
                           (before.fileKey()!=null && !before.fileKey().equals(after.fileKey())))throw new IOException("交接时 MOD 文件已改变，请重试");
                    }
                }
                LEASES.put(nonce,lease);
                app.grantUriPermission(targetPackage,lease.uri,android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION);
                return lease.uri;
            } catch(IOException | RuntimeException error){
                LEASES.remove(nonce);
                app.revokeUriPermission(lease.uri,android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION);
                remove(lease);throw error;
            }
        }
        }
    }
    private static MessageDigest sha256() throws IOException {
        try{return MessageDigest.getInstance("SHA-256");}catch(NoSuchAlgorithmException e){throw new IOException("SHA-256 不可用",e);}
    }
    private static String hex(byte[] bytes){StringBuilder out=new StringBuilder(bytes.length*2);for(byte b:bytes)out.append(String.format(java.util.Locale.ROOT,"%02x",b & 255));return out.toString();}
    static void revoke(Context context,String nonce) {
        if(context==null || nonce==null)return;
        synchronized(LEASES){Lease lease=LEASES.remove(nonce);if(lease!=null){
            context.getApplicationContext().revokeUriPermission(lease.uri,android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION);remove(lease);}}
    }
    @Override public boolean onCreate(){return true;}
    @Override public ParcelFileDescriptor openFile(Uri uri,String mode) throws FileNotFoundException {
        if(!"r".equals(mode) || uri==null || getContext()==null || !"content".equals(uri.getScheme()) ||
           !(getContext().getPackageName()+".engine.snapshot").equals(uri.getAuthority()) ||
           uri.getPathSegments().size()!=2 || !"v1".equals(uri.getPathSegments().get(0)))throw new FileNotFoundException("无效交接请求");
        String token=uri.getLastPathSegment();
        synchronized(LEASES){
            expire(getContext());Lease lease=LEASES.get(token);
            if(lease==null || Binder.getCallingUid()!=lease.uid || !lease.uri.equals(uri))throw new FileNotFoundException("交接无权或已过期");
            try {
                if(getContext().getPackageManager().getApplicationInfo(lease.target,0).uid!=lease.uid)
                    throw new FileNotFoundException("目标引擎身份已变化");
                return ParcelFileDescriptor.open(lease.zip.toFile(),ParcelFileDescriptor.MODE_READ_ONLY);
            } catch(PackageManager.NameNotFoundException e){throw new FileNotFoundException("目标引擎已卸载");}
        }
    }
    @Override public String getType(Uri uri){return "application/zip";}
    @Override public Cursor query(Uri uri,String[] projection,String selection,String[] args,String order){return null;}
    @Override public Uri insert(Uri uri,ContentValues values){throw new UnsupportedOperationException("只读");}
    @Override public int update(Uri uri,ContentValues values,String where,String[] args){throw new UnsupportedOperationException("只读");}
    @Override public int delete(Uri uri,String where,String[] args){throw new UnsupportedOperationException("只读");}
}
