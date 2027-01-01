package org.pal4.port;

import android.app.Instrumentation;
import android.content.Context;
import android.graphics.Bitmap;
import android.os.Bundle;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HashSet;
import java.util.ArrayList;
import java.io.IOException;
import java.io.InputStream;
import java.net.URL;
import java.security.KeyStore;
import java.security.cert.CertificateFactory;
import javax.net.ssl.HttpsURLConnection;
import javax.net.ssl.SSLContext;
import javax.net.ssl.TrustManagerFactory;
import org.json.JSONArray;
import org.json.JSONObject;

/** Private emulator fixture. No UI taps; never changes an existing player's settings. */
public final class ModBranchContract extends Instrumentation {
    private static InputStream fetch(String address) throws IOException {
        HttpsURLConnection link = (HttpsURLConnection)new URL(address).openConnection();
        link.setInstanceFollowRedirects(false);
        link.setConnectTimeout(15000);
        link.setReadTimeout(60000);
        return link.getInputStream();
    }

    private static byte[] read(InputStream input) throws IOException {
        try (InputStream stream = input; java.io.ByteArrayOutputStream data = new java.io.ByteArrayOutputStream()) {
            byte[] buf = new byte[8192];
            int n;
            while ((n = stream.read(buf)) >= 0) {
                if (n + data.size() > 1048576) throw new IOException("oversize fixture");
                data.write(buf, 0, n);
            }
            return data.toByteArray();
        }
    }

    private AndroidMods.State importWorks(Context app) throws Exception {
        android.content.res.AssetManager assets = getContext().getAssets();
        JSONObject fixture = new JSONObject(new String(read(assets.open("fixture.json")), "UTF-8"));
        String url = fixture.getString("url");
        if (!url.startsWith("https://10.0.2.2:")) throw new AssertionError("local fixture required");
        KeyStore certificates = KeyStore.getInstance(KeyStore.getDefaultType());
        certificates.load(null, null);
        try (InputStream input = assets.open("fixture.pem")) {
            certificates.setCertificateEntry("avd", CertificateFactory.getInstance("X.509").generateCertificate(input));
        }
        TrustManagerFactory trust = TrustManagerFactory.getInstance(TrustManagerFactory.getDefaultAlgorithm());
        trust.init(certificates);
        SSLContext tls = SSLContext.getInstance("TLS");
        tls.init(null, trust.getTrustManagers(), null);
        javax.net.ssl.SSLSocketFactory saved = HttpsURLConnection.getDefaultSSLSocketFactory();
        ArrayList<AndroidMods.Preview> batch = new ArrayList<>();
        try {
            // Only the isolated instrumentation process trusts the ephemeral test certificate.
            HttpsURLConnection.setDefaultSSLSocketFactory(tls.getSocketFactory());
            JSONObject profile = fixture.getJSONObject("profile");
            JSONArray ids = profile.getJSONArray("enabled");
            for (int i=0;i<ids.length();i++) {
                String id = ids.getString(i);
                AndroidMods.trust(app, id, fixture.getJSONObject("keys").getString(id));
            }
            for (int i=0;i<ids.length();i++) {
                String id = ids.getString(i);
                Path temp = Files.createTempFile(app.getCacheDir().toPath(),"contract-", ".p4mod");
                try (InputStream stream = fetch(url + id + ".p4mod")) {
                    Files.copy(stream,temp,java.nio.file.StandardCopyOption.REPLACE_EXISTING);
                    AndroidMods.Preview item = AndroidMods.previewFile(app,temp.toFile());
                    if (!item.id.equals(id)) throw new AssertionError("owner mismatch");
                    batch.add(item);
                } finally { Files.deleteIfExists(temp); }
            }
            boolean retry = false, complete = false;
            for (AndroidMods.Preview item:batch) {
                if (item.blockCount == 0) continue;
                byte[] bytes = read(fetch(url + item.id + ".json"));
                byte[] sig = read(fetch(url + item.id + ".json.sig"));
                StringBuilder hex = new StringBuilder();
                for (byte octet:sig) hex.append(String.format(java.util.Locale.ROOT,"%02x",octet & 255));
                try {
                    complete = AndroidMods.importSignedPreviewBlocks(app,batch,item,bytes,hex.toString(),(n,total)->{});
                } catch (IOException interrupted) {
                    if (!String.valueOf(interrupted.getMessage()).contains("块下载失败")) throw interrupted;
                    if (AndroidMods.initialize(app).installed.size()!=1) throw new AssertionError("partial install");
                    retry = true;
                    complete = AndroidMods.importSignedPreviewBlocks(app,batch,item,bytes,hex.toString(),(n,total)->{});
                }
                if (item.blockCount != fixture.getInt("blocks")) throw new AssertionError("count");
            }
            if (!complete || !retry) throw new AssertionError("retry not verified");
            AndroidMods.State selected = AndroidMods.confirmBatch(app,batch);
            if (selected.trialReady()) throw new AssertionError("unrequested automatic enable");
            AndroidMods.State result = AndroidMods.apply(app,profile);
            String owner = fixture.getString("upgrade");
            String original = result.installed.get(owner).sha256;
            Path update = Files.createTempFile(app.getCacheDir().toPath(),"revision-", ".p4mod");
            try (InputStream stream = fetch(url + "revision.p4mod")) {
                Files.copy(stream,update,java.nio.file.StandardCopyOption.REPLACE_EXISTING);
                AndroidMods.Preview preview = AndroidMods.previewFile(app,update.toFile());
                if (!owner.equals(preview.id) || preview.blockCount!=1 || preview.blockIssue!=null)
                    throw new AssertionError("shared block not reused");
                AndroidMods.State newer = AndroidMods.confirm(app, preview);
                AndroidMods.Item item = newer.installed.get(owner);
                if (!item.verified || !item.enabled || !item.canRollback || !item.version.equals("9.0.0"))
                    throw new AssertionError("upgrade");
                result = AndroidMods.rollback(app,owner);
                if (!original.equals(result.installed.get(owner).sha256))
                    throw new AssertionError("wrong revision restored");
            } finally { Files.deleteIfExists(update); }
            read(fetch(url + "complete"));
            return result;
        } finally {
            HttpsURLConnection.setDefaultSSLSocketFactory(saved);
            for (AndroidMods.Preview item:batch) AndroidMods.cancel(item);
        }
    }

    @Override public void onCreate(Bundle args) { super.onCreate(args); start(); }
    @Override public void onStart() {
        Bundle out = new Bundle();
        try {
            Context context = getTargetContext();
            if (!context.getPackageName().equals("org.pal4.port.vkmods.p7") && !context.getPackageName().equals("org.pal4.port.vkmods.p8"))
                throw new AssertionError("wrong application");
            AndroidMods.State state = AndroidMods.initialize(context);
            if (state.installed.size()!=1 || state.trialReady()) throw new AssertionError("clean base required");
            try {
                AndroidStreamStore.requireSpace(1000,1001);
                throw new AssertionError("over-budget import allowed");
            } catch (IOException error) {
                if (!error.getMessage().contains("存储空间不足")) throw error;
            }
            AndroidStreamStore.requireSpace(1000,1000);
            state = importWorks(context);
            AndroidMods.prepareLaunch(context, false);
            HashSet<String> paths = new HashSet<>();
            int images = 0;
            for (AndroidMods.Trial t : state.trials) {
                if (t.id == null || !state.trialReady(t.slot)) throw new AssertionError("not an active signed entry");
                TrialBranch.Result result = TrialBranch.prepare(context,t.owner,t.id);
                Path save = result.root.resolve("save/0.dat");
                if (!paths.add(result.nonce) || !Files.isRegularFile(save))
                    throw new AssertionError("missing private branch");
                if (t.hasPreview) {
                    Bitmap bitmap = TrialBranch.preview(context,t.owner,t.id,result.descriptor.getString("digest"));
                    if (bitmap == null || bitmap.getWidth() == 0) throw new AssertionError("invalid preview");
                    bitmap.recycle();
                    images++;
                }
            }
            if (paths.size()!=5 || images!=2) throw new AssertionError("entries="+paths.size()+" previews="+images);
            out.putString("receipt","PASS signed branches=5 previews=2 packages="+state.installed.size()+" retry=ok space=ok reuse=ok rollback=ok");
            finish(-1,out);
        } catch (Throwable failure) {
            out.putString("failure",android.util.Log.getStackTraceString(failure));
            finish(0,out);
        }
    }
}
