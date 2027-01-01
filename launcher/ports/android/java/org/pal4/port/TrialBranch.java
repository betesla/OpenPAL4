package org.pal4.port;

import android.content.Context;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.security.SecureRandom;

/** Trial seed is copied once into a new app-private branch, never a player slot. */
final class TrialBranch {
    private TrialBranch() {}
    private static Path dir(Path parent,String name) throws IOException {
        Path p=parent.resolve(name);
        if(Files.notExists(p,LinkOption.NOFOLLOW_LINKS))try {Files.createDirectory(p);}catch(java.nio.file.FileAlreadyExistsException ignored){}
        if(Files.isSymbolicLink(p)||!Files.isDirectory(p,LinkOption.NOFOLLOW_LINKS))throw new IOException("试玩目录不安全");
        return p;
    }
    static final class Result {
        final String nonce;final Path root;final JSONObject descriptor;
        Result(String nonce,Path root,JSONObject descriptor){this.nonce=nonce;this.root=root;this.descriptor=descriptor;}
    }
    static Result prepare(Context context,String owner,String id) throws IOException {
        Path files=context.getFilesDir().toPath().toAbsolutePath().normalize();
        Path mods=dir(files,"mods"),live=mods.resolve("live");
        JSONArray rows=AndroidPlan.trials(live.toFile());JSONObject chosen=null;
        try {for(int i=0;i<rows.length();++i){JSONObject row=rows.getJSONObject(i);
            if(owner.equals(row.getString("package"))&&id.equals(row.getString("id"))){if(chosen!=null)throw new IOException("试玩入口重复");chosen=row;}}
        }catch(JSONException e){throw new IOException("试玩入口无效",e);}
        if(chosen==null)throw new IOException("当前方案没有此试玩入口");
        byte[] random=new byte[16];new SecureRandom().nextBytes(random);StringBuilder token=new StringBuilder(32);
        for(byte b:random)token.append(String.format(java.util.Locale.ROOT,"%02x",b&255));
        Path play=dir(mods,"play"),trials=dir(play,"trial"),branch=trials.resolve(token.toString());
        Files.createDirectory(branch);boolean success=false;
        try {
            Path saves=dir(branch,"save");AndroidPlan.extractTrial(live.toFile(),token.toString(),owner,id);
            Path slot=saves.resolve("0.dat");checkHeader(slot);
            success=true;return new Result(token.toString(),branch,chosen);
        } finally {
            if(!success){Files.deleteIfExists(branch.resolve("save").resolve("0.dat"));Files.deleteIfExists(branch.resolve("save"));Files.deleteIfExists(branch);}
        }
    }
    static android.graphics.Bitmap preview(Context context,String owner,String id,String expectedDigest) throws IOException {
        Path files=context.getFilesDir().toPath().toAbsolutePath().normalize();
        Path mods=dir(files,"mods"),live=mods.resolve("live"),trials=dir(dir(mods,"play"),"trial");
        try {
            JSONArray selected=AndroidPlan.trials(live.toFile());boolean matches=false;
            for(int i=0;i<selected.length();i++){JSONObject row=selected.getJSONObject(i);if(owner.equals(row.getString("package")) && id.equals(row.getString("id")) && expectedDigest.equals(row.getString("digest")))matches=true;}
            if(!matches)throw new IOException("预览对应的方案已变化。");
        }catch(JSONException e){throw new IOException("预览入口无效。",e);}
        byte[] random=new byte[16];new SecureRandom().nextBytes(random);StringBuilder token=new StringBuilder(32);
        for(byte b:random)token.append(String.format(java.util.Locale.ROOT,"%02x",b&255));
        Path branch=trials.resolve(token.toString());Files.createDirectory(branch);
        try {
            dir(branch,"save");AndroidPlan.extractTrialPreview(live.toFile(),token.toString(),owner,id);
            Path image=branch.resolve("preview.png");
            if(Files.isSymbolicLink(image)||!Files.isRegularFile(image,LinkOption.NOFOLLOW_LINKS)||Files.size(image)>8L*1024*1024)throw new IOException("试玩预览无效");
            android.graphics.BitmapFactory.Options options=new android.graphics.BitmapFactory.Options();options.inJustDecodeBounds=true;
            android.graphics.BitmapFactory.decodeFile(image.toString(),options);
            if(options.outWidth<=0||options.outHeight<=0||options.outWidth>4096||options.outHeight>4096 || (long)options.outWidth*options.outHeight>16000000L || !"image/png".equals(options.outMimeType))throw new IOException("试玩预览尺寸无效");
            options.inJustDecodeBounds=false;options.inSampleSize=4;
            android.graphics.Bitmap bitmap=android.graphics.BitmapFactory.decodeFile(image.toString(),options);
            if(bitmap==null)throw new IOException("无法读取试玩预览");return bitmap;
        } finally {Files.deleteIfExists(branch.resolve("preview.png"));Files.deleteIfExists(branch.resolve("save"));Files.deleteIfExists(branch);}
    }
    static void checkHeader(Path file) throws IOException {
        if(Files.isSymbolicLink(file)||!Files.isRegularFile(file,LinkOption.NOFOLLOW_LINKS))throw new IOException("试玩档不是普通文件");
        long size=Files.size(file);if(size<56||size>64L*1024*1024)throw new IOException("试玩档长度无效");
        try(InputStream in=Files.newInputStream(file,LinkOption.NOFOLLOW_LINKS)){
            byte[] first=new byte[4];if(in.read(first)!=4)throw new IOException("试玩档头截断");
            int marker=ByteBuffer.wrap(first).order(ByteOrder.LITTLE_ENDIAN).getInt();
            if(marker<0||marker>4096||4L+marker+52>size)throw new IOException("试玩档标记无效");
            long remaining=marker;while(remaining>0){long n=in.skip(remaining);if(n<=0)throw new IOException("试玩档截断");remaining-=n;}
            byte[] header=new byte[52];int off=0,n;while(off<header.length && (n=in.read(header,off,header.length-off))>0)off+=n;
            if(off!=52||ByteBuffer.wrap(header).order(ByteOrder.LITTLE_ENDIAN).getInt(48)!=1)throw new IOException("试玩档版本无效");
        }
    }
}
