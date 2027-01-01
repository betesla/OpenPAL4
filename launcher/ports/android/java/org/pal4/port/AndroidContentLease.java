package org.pal4.port;

import android.content.Context;
import java.io.IOException;
import java.nio.channels.FileChannel;
import java.nio.channels.FileLock;
import java.nio.channels.OverlappingFileLockException;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
import java.util.HashMap;
import java.util.Map;

/** Cross-process MOD store lease, with in-process shared-reader aggregation. */
final class AndroidContentLease implements AutoCloseable {
    private static final Map<Path,Shared> READERS=new HashMap<>();
    private static final class Shared {final FileChannel channel;final FileLock lock;int count=1;Shared(FileChannel c,FileLock l){channel=c;lock=l;}}
    private final Path path;private final Shared shared;private final FileChannel channel;private final FileLock lock;private boolean closed;
    private AndroidContentLease(Path path,Shared shared,FileChannel channel,FileLock lock){this.path=path;this.shared=shared;this.channel=channel;this.lock=lock;}
    private static synchronized AndroidContentLease acquire(Context context,boolean read) throws IOException {
        Path root=context.getFilesDir().toPath().resolve("mods").toAbsolutePath().normalize();
        if(Files.isSymbolicLink(root)||!Files.isDirectory(root,LinkOption.NOFOLLOW_LINKS))throw new IOException("MOD 内容目录无效。");
        Path file=root.resolve(".content-lease");if(Files.isSymbolicLink(file))throw new IOException("MOD 租约路径无效。");
        Shared existing=READERS.get(file);
        if(existing!=null){
            if(!read)throw new IOException("游戏或导出正在使用 MOD 内容库。");
            existing.count++;return new AndroidContentLease(file,existing,null,null);
        }
        FileChannel channel=FileChannel.open(file,StandardOpenOption.CREATE,StandardOpenOption.READ,StandardOpenOption.WRITE,LinkOption.NOFOLLOW_LINKS);
        try {
            FileLock lock=channel.tryLock(0,Long.MAX_VALUE,read);
            if(lock==null || (read && !lock.isShared())){if(lock!=null)lock.release();throw new IOException("MOD 内容库正被使用或不支持共享租约。");}
            if(read){Shared shared=new Shared(channel,lock);READERS.put(file,shared);return new AndroidContentLease(file,shared,null,null);}
            return new AndroidContentLease(file,null,channel,lock);
        }catch(OverlappingFileLockException e){try{channel.close();}catch(IOException ignored){}throw new IOException("MOD 内容库正被使用。",e);}
         catch(IOException | RuntimeException e){try{channel.close();}catch(IOException ignored){}throw e;}
    }
    static AndroidContentLease player(Context context) throws IOException {return acquire(context,true);}
    static AndroidContentLease exclusive(Context context) throws IOException {return acquire(context,false);}
    @Override public void close() throws IOException {
        synchronized(AndroidContentLease.class){
            if(closed)return;closed=true;
            if(shared!=null){
                if(--shared.count==0){READERS.remove(path);try{shared.lock.release();}finally{shared.channel.close();}}
            }else try{lock.release();}finally{channel.close();}
        }
    }
}
