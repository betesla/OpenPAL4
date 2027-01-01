package org.pal4.port;

import android.content.ComponentName;
import android.content.Context;
import android.content.pm.ActivityInfo;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.pm.Signature;
import android.os.Build;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;
import java.io.IOException;
import java.security.MessageDigest;
import java.util.Locale;

/** Explicitly trusted, independently installed APK identities; never loads native code. */
final class AndroidEngineSlots {
    static final String ENTRY="org.pal4.port.AndroidEngineEntryActivity";
    static final String ABI_KEY="org.pal4.engine.ABI";
    private static final String PREF="pal4_engine_slots", KEY="slots";
    private AndroidEngineSlots() {}
    static final class Slot {
        final String packageName,certificate,abi;
        final long minVersion,maxVersion;
        Slot(String p,String c,String a,long min,long max){packageName=p;certificate=c;abi=a;minVersion=min;maxVersion=max;}
    }
    private static IOException bad(String message){return new IOException(message);}
    static void validate(Slot slot,String ownPackage,String actualPackage,String certificate,String abi,long version,boolean exported) throws IOException {
        if(slot==null || slot.packageName==null || !slot.packageName.matches("[A-Za-z][A-Za-z0-9_]*(\\.[A-Za-z][A-Za-z0-9_]*)+") ||
           slot.packageName.equals(ownPackage) || slot.packageName.equals("org.pal4.port"))throw bad("引擎槽包名无效或指向当前/正式版");
        if(slot.certificate==null || !slot.certificate.matches("[0-9a-f]{64}") || !slot.certificate.equals(certificate))throw bad("引擎签名与已信任指纹不一致");
        if(!slot.packageName.equals(actualPackage) || !exported)throw bad("已安装引擎包或入口不匹配");
        if(slot.abi==null || !slot.abi.matches("[0-9]+\\.[0-9]+\\.[0-9]+") || !slot.abi.equals(abi))throw bad("引擎 ABI 不兼容");
        if(slot.minVersion<=0 || slot.maxVersion<slot.minVersion || version<slot.minVersion || version>slot.maxVersion)throw bad("引擎版本不在允许范围");
    }
    static Slot installed(Context context,String name)throws IOException {
        try {
            PackageManager pm=context.getPackageManager();int flags=PackageManager.GET_META_DATA |
                (Build.VERSION.SDK_INT>=28?PackageManager.GET_SIGNING_CERTIFICATES:PackageManager.GET_SIGNATURES);
            PackageInfo pkg=pm.getPackageInfo(name,flags);
            Signature[] signers=Build.VERSION.SDK_INT>=28 && pkg.signingInfo!=null?pkg.signingInfo.getApkContentsSigners():pkg.signatures;
            if(signers==null || signers.length!=1)throw bad("引擎必须有唯一签名");
            byte[] digest=MessageDigest.getInstance("SHA-256").digest(signers[0].toByteArray());StringBuilder hash=new StringBuilder();
            for(byte b:digest)hash.append(String.format(Locale.ROOT,"%02x",b&255));
            ActivityInfo entry=pm.getActivityInfo(new ComponentName(name,ENTRY),PackageManager.GET_META_DATA);
            String abi=entry.metaData==null?"":entry.metaData.getString(ABI_KEY,"");
            long code=Build.VERSION.SDK_INT>=28?pkg.getLongVersionCode():pkg.versionCode;
            Slot slot=new Slot(name,hash.toString(),"1.0.0",code,code);
            validate(slot,context.getPackageName(),pkg.packageName,hash.toString(),abi,code,entry.exported && entry.enabled);
            return slot;
        }catch(IOException e){throw e;}catch(Exception e){throw new IOException("无法核验引擎槽："+e.getMessage(),e);}
    }
    static void verify(Context context,Slot slot)throws IOException {
        Slot actual=installed(context,slot.packageName);
        validate(slot,context.getPackageName(),actual.packageName,actual.certificate,actual.abi,actual.minVersion,true);
    }
    static JSONArray list(Context context) throws IOException {
        try{return new JSONArray(context.getSharedPreferences(PREF,0).getString(KEY,"[]"));}
        catch(JSONException e){throw new IOException("引擎槽数据损坏",e);}
    }
    // Explicit player approval is required before this method is called.
    static void trust(Context context,Slot slot) throws IOException {
        verify(context,slot);
        try {JSONArray old=list(context),next=new JSONArray();
            for(int i=0;i<old.length();++i){JSONObject item=old.getJSONObject(i);if(!slot.packageName.equals(item.getString("package")))next.put(item);}
            next.put(new JSONObject().put("package",slot.packageName).put("certificate",slot.certificate)
                .put("abi",slot.abi).put("min",slot.minVersion).put("max",slot.maxVersion));
            if(!context.getSharedPreferences(PREF,0).edit().putString(KEY,next.toString()).commit())throw bad("无法保存引擎槽");
        }catch(JSONException e){throw new IOException("无法保存引擎槽",e);}
    }
}
