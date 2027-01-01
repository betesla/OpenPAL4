package org.pal4.port;

import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageInfo;
import android.content.pm.PackageInstaller;
import android.content.pm.PackageManager;
import android.content.pm.Signature;
import android.net.Uri;
import android.os.Build;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.security.MessageDigest;
import java.util.Arrays;

/** Explicit local system-APK installation, never a native library loader. */
final class AndroidEngineInstaller {
    static final String PACKAGE = "org.pal4.port.vkmods";
    static final String ACTION = "org.pal4.port.vkmods.ENGINE_INSTALL_RESULT";
    private static final long MAX = 512L * 1024 * 1024;
    static final class Prepared {
        final int session; final long version; final String sha256;
        Prepared(int session,long version,String sha256){this.session=session;this.version=version;this.sha256=sha256;}
    }
    private static Signature[] signers(PackageInfo p) throws IOException {
        Signature[] result=Build.VERSION.SDK_INT>=28 && p.signingInfo!=null ? p.signingInfo.getApkContentsSigners() : p.signatures;
        if(result==null || result.length!=1)throw new IOException("引擎 APK 必须使用唯一签名证书");return result;
    }
    static long code(PackageInfo p){return Build.VERSION.SDK_INT>=28?p.getLongVersionCode():p.versionCode;}
    static byte[] signer(PackageInfo p) throws IOException {
        if(p==null)throw new IOException("无法读取 APK 签名");
        return signers(p)[0].toByteArray();
    }
    // Shared by the production installer and read-only instrumentation. The
    // system installer still performs the authoritative APK signature check.
    static void validateIdentity(String installedPackage,byte[] installedSigner,long installedVersion,
                                 String candidatePackage,byte[] candidateSigner,long candidateVersion) throws IOException {
        if(!PACKAGE.equals(installedPackage) || !PACKAGE.equals(candidatePackage))
            throw new IOException("APK 包名不属于独立 MOD 测试版");
        if(installedSigner==null || installedSigner.length==0 || candidateSigner==null ||
           !Arrays.equals(installedSigner,candidateSigner))throw new IOException("APK 签名与当前测试版不一致");
        if(installedVersion<0 || candidateVersion<=installedVersion)
            throw new IOException("系统安装仅接受更高版本；旧版本回退请先备份并由系统处理，不能自动降级");
    }
    private static String hex(byte[] bytes){StringBuilder b=new StringBuilder();for(byte x:bytes)b.append(String.format(java.util.Locale.ROOT,"%02x",x&255));return b.toString();}
    static Prepared prepare(Context c,Uri source) throws IOException {
        if(!BuildConfig.MOD_MANAGER || !PACKAGE.equals(c.getPackageName()))throw new IOException("仅独立 MOD 测试包可安装定制引擎");
        PackageManager pm=c.getPackageManager();
        if(Build.VERSION.SDK_INT>=26 && !pm.canRequestPackageInstalls())throw new IOException("请先在系统设置中允许此应用请求安装 APK");
        File file=File.createTempFile("engine-candidate-", ".apk",c.getCacheDir());int session=-1;
        try {
            MessageDigest hash=MessageDigest.getInstance("SHA-256");long total=0;
            try(InputStream in=c.getContentResolver().openInputStream(source);OutputStream out=new FileOutputStream(file)){
                if(in==null)throw new IOException("无法读取所选 APK");byte[] buf=new byte[131072];int n;
                while((n=in.read(buf))!=-1){total+=n;if(total>MAX)throw new IOException("APK 超过大小上限");out.write(buf,0,n);hash.update(buf,0,n);}
            }
            if(total==0)throw new IOException("APK 为空");
            int flags=Build.VERSION.SDK_INT>=28?PackageManager.GET_SIGNING_CERTIFICATES:PackageManager.GET_SIGNATURES;
            PackageInfo candidate=pm.getPackageArchiveInfo(file.getAbsolutePath(),flags),current=pm.getPackageInfo(PACKAGE,flags);
            if(candidate==null)throw new IOException("无法读取候选 APK");
            validateIdentity(current.packageName,signer(current),code(current),
                             candidate.packageName,signer(candidate),code(candidate));
            PackageInstaller installer=pm.getPackageInstaller();
            PackageInstaller.SessionParams params=new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
            params.setAppPackageName(PACKAGE);
            if(Build.VERSION.SDK_INT>=31)params.setRequireUserAction(PackageInstaller.SessionParams.USER_ACTION_REQUIRED);
            session=installer.createSession(params);
            try(PackageInstaller.Session target=installer.openSession(session);InputStream in=new java.io.FileInputStream(file);
                OutputStream out=target.openWrite("base.apk",0,total)){
                byte[] buf=new byte[131072];int n;while((n=in.read(buf))!=-1)out.write(buf,0,n);target.fsync(out);
            }
            return new Prepared(session,code(candidate),hex(hash.digest()));
        }catch(IOException error){if(session>=0)pm.getPackageInstaller().abandonSession(session);throw error;}
         catch(Exception error){if(session>=0)pm.getPackageInstaller().abandonSession(session);throw new IOException("候选引擎检查失败",error);}
        finally{file.delete();}
    }
    static synchronized void commit(Context c,Prepared p) throws IOException {
        if(!c.getSharedPreferences("pal4_engine_install",0).getString("pending","").isEmpty())
            throw new IOException("已有待完成的系统安装请求");
        String token=p.session+"-"+java.util.UUID.randomUUID().toString();
        if(!c.getSharedPreferences("pal4_engine_install",0).edit().putString("pending",token).commit())
            throw new IOException("无法保存安装会话");
        Intent callback=new Intent(c,AndroidLauncherActivity.class).setAction(ACTION)
            .setData(Uri.parse("pal4-engine://session/"+token));
        int flags=PendingIntent.FLAG_UPDATE_CURRENT;
        if(Build.VERSION.SDK_INT>=31)flags|=PendingIntent.FLAG_MUTABLE;
        PendingIntent pi=PendingIntent.getActivity(c,p.session,callback,flags);
        try(PackageInstaller.Session session=c.getPackageManager().getPackageInstaller().openSession(p.session)){
            session.commit(pi.getIntentSender());
        } catch(IOException | RuntimeException error){
            c.getSharedPreferences("pal4_engine_install",0).edit().remove("pending").apply();
            throw error;
        }
    }
    static boolean handle(android.app.Activity activity,Intent intent) {
        if(intent==null || !ACTION.equals(intent.getAction()))return false;
        String expected=activity.getSharedPreferences("pal4_engine_install",0).getString("pending","");
        if(expected.isEmpty() || intent.getData()==null || !expected.equals(intent.getData().getLastPathSegment()))return true;
        int status=intent.getIntExtra(PackageInstaller.EXTRA_STATUS,PackageInstaller.STATUS_FAILURE);
        if(status==PackageInstaller.STATUS_PENDING_USER_ACTION){
            Intent confirmation=intent.getParcelableExtra(Intent.EXTRA_INTENT);
            if(confirmation!=null)activity.startActivity(confirmation);
        }else{
            activity.getSharedPreferences("pal4_engine_install",0).edit().remove("pending").apply();
            android.widget.Toast.makeText(activity,status==PackageInstaller.STATUS_SUCCESS?"系统已安装定制引擎":"系统未完成引擎安装",android.widget.Toast.LENGTH_LONG).show();
        }
        return true;
    }
}
