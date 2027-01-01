package org.pal4.port;

import android.content.ContentProvider;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.content.ContextWrapper;
import android.content.res.AssetFileDescriptor;
import android.content.res.AssetManager;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;

import org.json.JSONObject;

import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.DirectoryStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Arrays;
import java.util.Collections;
import java.util.List;

/** API 30+ test APK only. Exercise real ContentResolver tree queries, signed
 * packages, native resolver, SHA checks and launch VM. No player data. */
public final class AndroidStreamContract {
    private static final String STREAM = "fixture.stream";
    private static final String ALIAS = "fixture.alias";
    private static final String INVALID = "fixture.invalid";
    private static final Uri TREE = DocumentsContract.buildTreeDocumentUri("test.stream", "parent");
    private static final Uri DIRECT = DocumentsContract.buildTreeDocumentUri("test.stream", "parts");
    private static final AndroidStreamStore.Progress PROGRESS = (done, total) -> {
        check(total == 2 && done >= 0 && done <= total, "unexpected progress count");
    };

    private static void check(boolean ok, String reason) {
        if (!ok) throw new AssertionError(reason);
    }

    private interface Operation { void run() throws IOException; }
    // Same signed TS/Wasm bytes and same lock as the PC ABI probe. This path
    // exercises the launcher decisions, not an Android-only substitute profile.
    static boolean crossPlatform(Context owner, AssetManager assets) throws Exception {
        Path temp = Files.createTempDirectory(owner.getCacheDir().toPath(),"p0-contract-");
        Context trial = new ContextWrapper(owner) {
            @Override public File getFilesDir() { return temp.toFile(); }
            @Override public Context getApplicationContext() { return this; }
        };
        try {
            Path root = Files.createDirectory(temp.resolve("mods"));
            try (InputStream in = owner.getAssets().open("mods/index.json")) {
                org.json.JSONArray list = AndroidModFiles.readJson(in).getJSONArray("packages");
                for (int i=0; i<list.length(); ++i) if (list.getJSONObject(i).optBoolean("trial")) {
                    AndroidModFiles.writeJson(root.resolve("active.json"), new JSONObject().put("enabled", false)
                        .put("package", list.getJSONObject(i).getString("id")));
                    break;
                }
            }
            AndroidMods.initialize(trial);
            Path store = Files.createDirectories(root.resolve("store"));
            for (String name: assets.list("p0/store")) {
                check(name.matches("[0-9a-f]{64}"),"unexpected P0 store file");
                try (InputStream in = assets.open("p0/store/"+name)) { Files.copy(in,store.resolve(name)); }
            }
            JSONObject trust, profile, golden;
            try (InputStream in = assets.open("p0/trust.json")) { trust=AndroidModFiles.readJson(in); }
            try (InputStream in = assets.open("p0/profile.json")) { profile=AndroidModFiles.readJson(in); }
            try (InputStream in = assets.open("p0/lock.json")) { golden=AndroidModFiles.readJson(in); }
            boolean p2=golden.getJSONObject("packages").has("probe.decorate");
            List<String> ids=new java.util.ArrayList<>(Arrays.asList("probe.first","probe.second","probe.conflict"));
            if (p2) Collections.addAll(ids,"probe.fastjs","probe.fastwasm","probe.decorate");
            for (String id:ids) {
                AndroidMods.trust(trial,id,trust.getString(id));
                try (InputStream in = assets.open("p0/"+id+".p4mod")) { Files.copy(in,temp.resolve(id)); }
                AndroidMods.confirm(trial,AndroidMods.previewFile(trial,temp.resolve(id).toFile()));
            }
            JSONObject undecided = new JSONObject(profile.toString());
            undecided.remove("replacements");
            JSONObject selected=null;
            try { AndroidMods.apply(trial,undecided); }
            catch(AndroidPlan.Conflict c) {
                check(c.profiles.length==2,"expected two engine replacements");
                for(JSONObject choice:c.profiles)
                    if(choice.getJSONObject("replacements").toString().equals(profile.getJSONObject("replacements").toString()))
                        selected=choice;
            }
            check(selected!=null,"missing engine replacement decision");
            AndroidMods.apply(trial,selected);
            Path config=root.resolve("repository.json");
            byte[] prior=Files.readAllBytes(config);
            reject(()->AndroidMods.setEnabled(trial,"probe.conflict",true),"conflicting UI binding committed");
            check(Arrays.equals(prior, Files.readAllBytes(config)),"UI rejection mutated config");
            assertPlan(trial,root,golden,"active");
            if (p2) servicePlan(trial,assets,root,profile,golden);
            AndroidMods.setEnabled(trial,"probe.first",false);
            AndroidMods.prepareLaunch(trial,false);
            check(!AndroidMods.status(trial).lock.getJSONObject("resources").has("ui/panels/test"),"stale panel");
            return p2;
        } finally { AndroidModFiles.dropGeneration(temp); }
    }

    private static void assertPlan(Context trial, Path root, JSONObject expected, String label) throws Exception {
        String canonical=AndroidPlan.parse(expected.toString()).toString();
        check(AndroidPlan.parse(AndroidMods.status(trial).lock.toString()).toString().equals(canonical),
              label+" manager plan differs from PC");
        AndroidMods.prepareLaunch(trial,false);
        try(InputStream in=Files.newInputStream(root.resolve("live/lock.json"))){
            JSONObject actual=AndroidModFiles.readJson(in);
            check(AndroidPlan.parse(actual.toString()).toString().equals(canonical),label+" launch plan differs from PC");
        }
    }

    private static void servicePlan(Context trial, AssetManager assets, Path root, JSONObject profile,
                                    JSONObject golden) throws Exception {
        final String key="@service/probe.chain::compute(i32)->i32";
        final String replacement="probe.decorate/substitute";
        JSONObject phases=golden.getJSONObject("hooks").getJSONObject(key);
        for (String[] pair:new String[][]{{"before","pre"},{"around","wrap"},{"replace","substitute"},{"after","post"}}) {
            org.json.JSONArray handlers=phases.getJSONArray(pair[0]);
            check(handlers.length()==1 && handlers.getString(0).equals("probe.decorate/"+pair[1]),"wrong service phase");
        }
        check(golden.getJSONObject("providers").getJSONArray("probe.batch").length()==2,"missing batch provider");
        check(replacement.equals(golden.getJSONObject("replacements").getString(key)),"wrong service replacement");
        // This fixture has one legal service replacement, not two. A stale
        // choice must offer exactly that handler, leaving the repository intact.
        Path config=root.resolve("repository.json");
        byte[] prior=Files.readAllBytes(config);
        JSONObject invalid=new JSONObject(profile.toString());
        invalid.getJSONObject("replacements").put(key,"probe.decorate/post");
        JSONObject corrected=null;
        try { AndroidMods.apply(trial,invalid); }
        catch (AndroidPlan.Conflict conflict) {
            check(conflict.profiles.length==1,"expected one valid service replacement");
            corrected=conflict.profiles[0];
            check(replacement.equals(corrected.getJSONObject("replacements").getString(key)),"wrong corrective choice");
        }
        check(corrected!=null && Arrays.equals(prior,Files.readAllBytes(config)),"bad service decision committed");
        AndroidMods.apply(trial,corrected);
        assertPlan(trial,root,golden,"P2 service choice");
        JSONObject detached,expected;
        try (InputStream in=assets.open("p0/ts-only-profile.json")) { detached=AndroidModFiles.readJson(in); }
        try (InputStream in=assets.open("p0/ts-only-lock.json")) { expected=AndroidModFiles.readJson(in); }
        AndroidMods.apply(trial,detached);
        assertPlan(trial,root,expected,"P2 detached");
        check(!expected.getJSONObject("hooks").has(key) &&
              expected.getJSONObject("providers").getJSONArray("probe.batch").length()==1,"stale service chain");
        AndroidMods.apply(trial,profile);
        assertPlan(trial,root,golden,"P2 restored");
    }
    private static void reject(Operation op, String reason) {
        try { op.run(); }
        catch (IOException expected) { return; }
        throw new AssertionError(reason);
    }

    private static final class Provider extends ContentProvider {
        final AssetManager assets;
        final String full, tail;
        boolean omit, damaged, duplicate;
        int fullReads, tailReads;

        Provider(AssetManager assets, String full, String tail) {
            this.assets = assets; this.full = full; this.tail = tail;
        }

        @Override public boolean onCreate() { return true; }
        @Override public int delete(Uri u, String s, String[] a) { throw new AssertionError("SAF delete"); }
        @Override public int update(Uri u, ContentValues v, String s, String[] a) { throw new AssertionError("SAF update"); }
        @Override public Uri insert(Uri u, ContentValues v) { throw new AssertionError("SAF insert"); }
        @Override public String getType(Uri u) { return "application/octet-stream"; }
        @Override public Cursor query(Uri uri, String[] columns, String selection, String[] args, String order) {
            MatrixCursor rows = new MatrixCursor(columns);
            String folder = DocumentsContract.getDocumentId(uri);
            if ("parent".equals(folder)) rows.addRow(new Object[]{"parts", "store", Document.MIME_TYPE_DIR, null});
            else {
                check("parts".equals(folder), "unexpected directory traversal");
                rows.addRow(new Object[]{"irrelevant", "../other", getType(uri), 1});
                rows.addRow(new Object[]{"main", full, getType(uri), 65536});
                if (duplicate) rows.addRow(new Object[]{"copy", full, getType(uri), 65536});
                if (!omit) rows.addRow(new Object[]{"tail", tail, getType(uri), null});
            }
            return rows;
        }

        @Override public AssetFileDescriptor openAssetFile(Uri uri, String mode) throws FileNotFoundException {
            check("r".equals(mode), "write access requested");
            String id = DocumentsContract.getDocumentId(uri);
            String asset;
            if ("main".equals(id)) { fullReads++; asset = full; }
            else if ("tail".equals(id)) { tailReads++; asset = damaged ? "corrupt" : tail; }
            else throw new AssertionError("unexpected document read " + id);
            try { return assets.openFd(asset + ".p4chunk"); }
            catch (IOException e) { throw new FileNotFoundException(e.toString()); }
        }
    }

    public static void run(Context owner, AssetManager assets) throws Exception {
        JSONObject proof;
        try (InputStream in = assets.open("stream-proof.json")) { proof = AndroidModFiles.readJson(in); }
        Provider files = new Provider(assets, proof.getJSONArray("hashes").getString(0),
                proof.getJSONArray("hashes").getString(1));
        files.attachInfo(owner, null);
        ContentResolver resolver = ContentResolver.wrap(files);
        Path temp = Files.createTempDirectory(owner.getCacheDir().toPath(), "stream-contract-");
        Context trial = new ContextWrapper(owner) {
            @Override public File getFilesDir() { return temp.toFile(); }
            @Override public Context getApplicationContext() { return this; }
            @Override public ContentResolver getContentResolver() { return resolver; }
        };
        AndroidMods.Preview pending = null;
        try {
            Path root = Files.createDirectory(temp.resolve("mods"));
            // The ordinary parity suite covers trial assets. Don't repeatedly
            // decompress the optional large outfit during these storage tests.
            try (InputStream in = owner.getAssets().open("mods/index.json")) {
                org.json.JSONArray list = AndroidModFiles.readJson(in).getJSONArray("packages");
                for (int i=0; i<list.length(); ++i) if (list.getJSONObject(i).optBoolean("trial")) {
                    AndroidModFiles.writeJson(root.resolve("active.json"), new JSONObject().put("enabled", false)
                            .put("package", list.getJSONObject(i).getString("id")));
                    break;
                }
            }
            AndroidMods.initialize(trial);
            Path store = root.resolve("store"), config = root.resolve("repository.json");
            AndroidMods.prepareLaunch(trial, false);
            check(!Files.exists(store), "ordinary profile should not need a store");
            for (String id : new String[]{STREAM, ALIAS, INVALID}) {
                try (InputStream in = assets.open(id + ".p4mod")) { Files.copy(in, temp.resolve(id)); }
            }
            File signed = temp.resolve(STREAM).toFile();
            reject(() -> AndroidMods.previewFile(trial, signed), "untrusted descriptor accepted");
            for (String id : new String[]{STREAM, ALIAS, INVALID}) AndroidMods.trust(trial, id, proof.getString("key"));
            reject(() -> AndroidMods.previewFile(trial, temp.resolve(INVALID).toFile()), "invalid signed descriptor");
            byte[] base = Files.readAllBytes(config);
            AndroidMods.Preview missing = AndroidMods.previewFile(trial, signed);
            check(missing.blockIssue != null, "preview omitted missing-content warning");
            check(missing.blockCount == 2 && missing.blockBytes == proof.getLong("bytes"), "deduped block sizes");
            reject(() -> AndroidMods.confirm(trial, missing), "missing store committed");
            pending = AndroidMods.previewFile(trial, signed);
            List<AndroidMods.Preview> batch = Collections.singletonList(pending);
            files.omit = true;
            reject(() -> AndroidMods.importBlocks(trial, batch, TREE, PROGRESS), "missing tree member");
            files.omit = false; files.duplicate = true;
            reject(() -> AndroidMods.importBlocks(trial, batch, DIRECT, PROGRESS), "duplicate document");
            files.duplicate = false; files.damaged = true;
            reject(() -> AndroidMods.importBlocks(trial, batch, TREE, PROGRESS), "corrupt tail accepted");
            check(!Files.exists(store.resolve(files.tail)), "published corrupt tail");
            files.damaged = false;
            AndroidMods.importBlocks(trial, batch, DIRECT, PROGRESS);
            int full = files.fullReads, tail = files.tailReads;
            AndroidMods.importBlocks(trial, batch, TREE, PROGRESS);
            check(full == files.fullReads && tail == files.tailReads && full == 1, "unnecessary SAF reads");
            check(Arrays.equals(base, Files.readAllBytes(config)), "preview changed selection");
            try (DirectoryStream<Path> partial = Files.newDirectoryStream(store, ".part-*")) {
                check(!partial.iterator().hasNext(), "partial content retained");
            }
            AndroidMods.State installed = AndroidMods.confirm(trial, pending);
            pending = null;
            check(installed.installed.get(STREAM).verified && !installed.installed.get(STREAM).enabled, "default state");
            AndroidMods.setEnabled(trial, STREAM, true);
            AndroidMods.prepareLaunch(trial, false);
            check(!Files.exists(root.resolve("live/store")), "copied store to generation");
            AndroidMods.confirm(trial, AndroidMods.previewFile(trial, temp.resolve(ALIAS).toFile()));
            byte[] selected = Files.readAllBytes(config);
            reject(() -> AndroidMods.setEnabled(trial, ALIAS, true), "stream and inline alias conflict");
            check(Arrays.equals(selected, Files.readAllBytes(config)), "failed alias committed");
            Path tailFile = store.resolve(files.tail);
            Files.delete(tailFile);
            reject(() -> AndroidMods.prepareLaunch(trial, false), "missing block reached launch");
            AndroidMods.prepareLaunch(trial, true);
            check(Arrays.equals(selected, Files.readAllBytes(config)), "safe launch changed configuration");
            Files.write(tailFile, new byte[proof.getInt("bytes") - 65536]);
            AndroidMods.Item broken = AndroidMods.status(trial).installed.get(STREAM);
            check(!broken.verified && broken.blockCount == 2, "same-size tampering not detected");
            AndroidMods.State repaired = AndroidMods.repairBlocks(trial, broken, TREE, PROGRESS);
            check(repaired.installed.get(STREAM).verified && files.fullReads == full && files.tailReads == tail + 1,
                    "expected repair of the damaged block only");
            AndroidMods.prepareLaunch(trial, false);
        } finally {
            AndroidMods.cancel(pending);
            AndroidModFiles.dropGeneration(temp);
        }
    }
}
