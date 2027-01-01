package org.pal4.port;

import android.app.Instrumentation;
import android.content.ContentProvider;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.content.ContextWrapper;
import android.content.res.AssetFileDescriptor;
import android.content.res.AssetManager;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.util.Log;
import java.io.FileNotFoundException;
import java.io.IOException;

/** Only included in the separate, test-only APK. No exported provider or player actions. */
public final class ModTrialRunner extends Instrumentation {
    private interface Check { void run() throws IOException; }
    private static void reject(Check check,String label) throws IOException {
        try { check.run(); } catch(IOException expected) { return; }
        throw new IOException("engine preflight incorrectly accepted: " + label);
    }
    private static void enginePreflight(Context context) throws Exception {
        android.content.pm.PackageManager pm=context.getPackageManager();
        int flags=android.os.Build.VERSION.SDK_INT>=28 ? android.content.pm.PackageManager.GET_SIGNING_CERTIFICATES
                                                      : android.content.pm.PackageManager.GET_SIGNATURES;
        android.content.pm.PackageInfo installed=pm.getPackageInfo(context.getPackageName(),flags);
        android.content.pm.PackageInfo archive=pm.getPackageArchiveInfo(context.getApplicationInfo().sourceDir,flags);
        if(archive==null || !AndroidEngineInstaller.PACKAGE.equals(context.getPackageName()) ||
           !AndroidEngineInstaller.PACKAGE.equals(archive.packageName))
            throw new IOException("cannot read installed independent APK identity");
        byte[] signer=AndroidEngineInstaller.signer(installed),actualSigner=AndroidEngineInstaller.signer(archive);
        if(!java.util.Arrays.equals(signer,actualSigner))throw new IOException("installed APK signer mismatch");
        long version=AndroidEngineInstaller.code(installed);
        if(version<=0 || version!=AndroidEngineInstaller.code(archive) || version==Long.MAX_VALUE)
            throw new IOException("installed APK version mismatch");
        reject(()->AndroidEngineInstaller.validateIdentity(installed.packageName,signer,version,archive.packageName,actualSigner,version),"same version");
        reject(()->AndroidEngineInstaller.validateIdentity(installed.packageName,signer,version,archive.packageName,actualSigner,version-1),"lower version");
        reject(()->AndroidEngineInstaller.validateIdentity(installed.packageName,signer,version,"org.pal4.port",actualSigner,version+1),"other package");
        byte[] wrong=actualSigner.clone();wrong[0]^=1;
        reject(()->AndroidEngineInstaller.validateIdentity(installed.packageName,signer,version,archive.packageName,wrong,version+1),"wrong signer");
        AndroidEngineInstaller.validateIdentity(installed.packageName,signer,version,archive.packageName,actualSigner,version+1);
        // Only metadata is synthesized; no altered APK is constructed or installed.
    }
    private static void engineSlotsPreflight() throws IOException {
        String certificate="a".repeat(64),other="b".repeat(64);
        AndroidEngineSlots.Slot slot=new AndroidEngineSlots.Slot("org.example.engine",certificate,"1.0.0",2,4);
        AndroidEngineSlots.validate(slot,"org.pal4.port.vkmods","org.example.engine",certificate,"1.0.0",3,true);
        reject(()->AndroidEngineSlots.validate(slot,"org.pal4.port.vkmods","org.example.engine",other,"1.0.0",3,true),"slot signer");
        reject(()->AndroidEngineSlots.validate(slot,"org.pal4.port.vkmods","org.example.engine",certificate,"2.0.0",3,true),"slot ABI");
        reject(()->AndroidEngineSlots.validate(slot,"org.pal4.port.vkmods","org.example.engine",certificate,"1.0.0",5,true),"slot version");
        reject(()->AndroidEngineSlots.validate(slot,"org.pal4.port.vkmods","org.example.engine",certificate,"1.0.0",3,false),"slot entry");
    }
    @Override public void onCreate(Bundle args) { super.onCreate(args); start(); }
    @Override public void onStart() {
        Bundle result = new Bundle();
        try {
            AssetManager assets = getContext().getAssets();
            ContentProvider files = new ContentProvider() {
                @Override public boolean onCreate() { return true; }
                @Override public int update(Uri u,ContentValues v,String s,String[] a) { return 0; }
                @Override public int delete(Uri u,String s,String[] a) { return 0; }
                @Override public String getType(Uri u) { return "application/octet-stream"; }
                @Override public Cursor query(Uri u,String[] p,String s,String[] a,String o) { return null; }
                @Override public Uri insert(Uri u,ContentValues v) { return null; }
                @Override public AssetFileDescriptor openAssetFile(Uri uri,String mode) throws FileNotFoundException {
                    if (!"r".equals(mode)) throw new FileNotFoundException();
                    try { return assets.openFd(uri.getLastPathSegment()); }
                    catch (IOException e) { throw new FileNotFoundException(e.toString()); }
                }
            };
            files.attachInfo(getTargetContext(),null);
            ContentResolver resolver = ContentResolver.wrap(files);
            Context harness = new ContextWrapper(getTargetContext()) {
                @Override public ContentResolver getContentResolver() { return resolver; }
            };
            if (assets.list("p0").length != 0) {
                if (AndroidStreamContract.crossPlatform(harness,assets)) result.putString("p2","PASS");
                result.putString("p0","PASS");
            }
            enginePreflight(getTargetContext());
            engineSlotsPreflight();
            result.putString("engine_slots_preflight","PASS");
            result.putString("engine_preflight","PASS");
            AndroidModsContract.run(harness,Uri.parse("content://trial/bad.p4mod"),Uri.parse("content://trial/other.p4mod"));
            result.putString("contract","PASS");
            AndroidModsContract.parity(harness,assets);
            result.putString("parity","PASS");
            if (java.util.Arrays.asList(assets.list("")).contains("prior-base.p4mod")) {
                AndroidModsContract.upgradeBase(harness, Uri.parse("content://trial/prior-base.p4mod"),
                        java.util.Arrays.asList(assets.list("")).contains("isolated-signer.txt"));
                result.putString("p3_base","PASS");
            }
            AndroidStreamContract.run(harness,assets);
            result.putString("streams","PASS");
            finish(-1,result);
        } catch (Throwable failure) {
            result.putString("failure",Log.getStackTraceString(failure));
            finish(0,result);
        }
    }
}
