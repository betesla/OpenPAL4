package org.pal4.port;

import android.content.Context;
import android.net.Uri;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.channels.FileChannel;
import java.nio.channels.FileLock;
import java.nio.file.DirectoryStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.UUID;

import static org.pal4.port.AndroidModFiles.*;

/** Worker thread only. repository.json is the single commit point for trust,
 * installed revisions, rollback pointers, the profile and the resolved lock.
 * live/ and safe/ are checked launch snapshots, never read as repository state. */
final class AndroidMods {
    static final int MAX_BATCH = 64;
    static final long MAX_BATCH_BYTES = 256L << 20;
    // Existing receipt values are stable identifiers, not display labels.
    private static final String BUILTIN = "内置", IMPORTED = "文件", UNKNOWN = "历史未知", CACHE = "缓存";
    private static final Set<Path> awaitingConfirmation = new HashSet<>();

    static class Info {
        final String id, name, description, version, author, source, sha256, fingerprint, key;
        final long size, blockBytes;
        final int blockCount;
        final int resources;
        final boolean system, trial;

        String sourceLabel() {
            switch (source) {
                case BUILTIN: return LauncherI18n.tr("android.origin.builtin");
                case IMPORTED: return LauncherI18n.tr("android.origin.file");
                case UNKNOWN: return LauncherI18n.tr("android.origin.unknown");
                case CACHE: return LauncherI18n.tr("android.origin.cache");
                default: return source;
            }
        }

        Info(JSONObject row, JSONObject listing, String signer, AndroidStreamStore content) throws IOException, JSONException {
            id = id(row.getString("id"));
            if (listing == null) listing = new JSONObject();
            name = listing.optString("name", row.optString("name", id));
            description = listing.optString("description", row.optString("description"));
            author = listing.optString("author", row.optString("author"));
            system = listing.optBoolean("system");
            trial = listing.optBoolean("trial");
            key = signer;
            fingerprint = fingerprint(signer);
            sha256 = digest(row.getString("sha256"));
            source = row.optString("source", BUILTIN);
            version = row.getString("version");
            size = row.getLong("size");
            blockBytes = content == null ? 0 : content.bytes();
            blockCount = content == null ? 0 : content.count();
            resources = row.optInt("resources");
            require(size > 0 && size <= MAX_ARCHIVE, LauncherI18n.trf("android.mod.invalid_size", id));
        }
    }

    static final class Item extends Info {
        final boolean enabled, verified, canRollback;
        final String diagnostic, rollbackVersion;
        final JSONObject manifest;

        private Item(JSONObject row, JSONObject listing, String signer, boolean selected,
                     JSONObject checked, String error, AndroidStreamStore content) throws IOException, JSONException {
            super(row, listing, signer, content);
            enabled = selected;
            verified = checked != null && error == null;
            manifest = checked != null ? checked : new JSONObject();
            JSONObject backup = row.optJSONObject("previous");
            canRollback = backup != null;
            rollbackVersion = canRollback ? backup.getString("version") : "";
            diagnostic = error != null ? error : !verified ? LauncherI18n.tr("android.mod.catalog") : enabled ? LauncherI18n.tr("android.mod.verified_on") : LauncherI18n.tr("android.mod.verified_off");
        }
    }

    static final class Preview extends Info {
        private final Path staged;
        private final String generation;
        final String blockIssue,credit;
        final boolean collection;
        private Preview(JSONObject row, JSONObject listing, String key, Path path, String revision, AndroidStreamStore content, boolean fromCollection, String verifiedCredit)
                throws IOException, JSONException {
            super(row, listing, key, content);
            collection=fromCollection;credit=verifiedCredit;
            staged = path;
            generation = revision;
            String issue = null;
            try { content.check(path.getParent().getParent(), false); }
            catch (IOException problem) { issue = problem.getMessage() == null ? LauncherI18n.tr("android.mod.external") : problem.getMessage(); }
            blockIssue = issue;
        }
    }

    static final class Trial {
        final int slot;
        final String owner, title, hint, id, preview; final boolean hasPreview;
        Trial(int slot, String owner, String title, String hint) { this(slot,owner,title,hint,null,false,""); }
        Trial(int slot, String owner, String title, String hint,String id,boolean hasPreview,String preview) {
            this.slot = slot;this.owner = owner;this.title = title;this.hint = hint;this.id=id;this.hasPreview=hasPreview;this.preview=preview;
        }
    }

    static final class State {
        final List<Trial> trials;
        final Map<String, Item> installed, catalog;
        final Map<String, String> trustedKeys;
        final JSONObject profile, lock;
        final File root, saveRoot;
        final boolean canRollbackProfile;
        final String liveProposalRevision, liveProposalSummary;

        private State(AndroidMods store, Map<String, Item> packages) throws IOException, JSONException {
            root = store.root.toFile();
            saveRoot = store.root.resolve("play").toFile();
            installed = Collections.unmodifiableMap(packages);
            String liveRevision="",liveSummary="";
            Path proposal=store.root.resolve("live").resolve("live-settings.json");
            if(Files.exists(proposal,NOFOLLOW)) {
                try { regular(proposal);require(Files.size(proposal)<=(4L<<20),LauncherI18n.tr("android.store.too_large"));
                    JSONObject pending=readJson(proposal);liveRevision=pending.optString("revision","invalid");
                    JSONObject owners=pending.optJSONObject("owners");
                    if(owners!=null){StringBuilder summary=new StringBuilder();int count=0;
                        for(String name:names(owners)){
                            if(count++>=8){summary.append("\n…");break;}
                            JSONObject item=owners.optJSONObject(name),edits=item==null?null:item.optJSONObject("edits");
                            String line=name+"："+(edits==null?"?":edits.toString());
                            summary.append(summary.length()==0?"":"\n").append(line.length()>180?line.substring(0,180)+"…":line);
                        }liveSummary=summary.toString();}
                    if(!liveRevision.matches("[0-9a-f]{32}"))liveRevision="invalid";
                } catch(IOException | JSONException | RuntimeException error) {liveRevision="invalid";}
            }
            liveProposalRevision=liveRevision;liveProposalSummary=liveSummary;
            Map<String, Item> listings = new LinkedHashMap<>();
            for (JSONObject entry : store.index.values()) {
                Item listing = new Item(entry, entry, entry.getString("key"), false, null, null, null);
                listings.put(listing.id, listing);
            }
            catalog = Collections.unmodifiableMap(listings);
            List<Trial> entries=new ArrayList<>(store.trials);
            int dynamic=100;
            for(Item item:packages.values()) if(item.enabled && item.verified) {
                JSONArray declared=item.manifest.optJSONArray("trials");if(declared==null)continue;
                for(int i=0;i<declared.length();i++){
                    JSONObject row=declared.getJSONObject(i);
                    entries.add(new Trial(dynamic++,item.id,row.getString("name"),row.optString("instructions",row.optString("description")),row.getString("id"),row.has("preview"),""));
                }
            }
            trials = Collections.unmodifiableList(entries);
            Map<String, String> trust = new LinkedHashMap<>();
            for (String id : names(store.keys)) trust.put(id, store.keys.getString(id));
            trustedKeys = Collections.unmodifiableMap(trust);
            profile = store.db.getJSONObject("profile");
            lock = store.db.getJSONObject("lock");
            canRollbackProfile = store.db.has("previousProfile");
        }

        boolean trialReady() {
            for(Trial entry:trials)if(trialReady(entry.slot))return true;
            return false;
        }

        boolean trialReady(int slot) {
            for (Item item : installed.values()) if (item.enabled && !item.verified) return false;
            if(slot>=100)for(Trial entry:trials)if(entry.slot==slot && entry.id!=null){Item item=installed.get(entry.owner);return item!=null && item.enabled && item.verified;}
            if (!Files.isRegularFile(saveRoot.toPath().resolve("save").resolve(slot + ".dat"), NOFOLLOW))
                return false;
            for (Trial trial : trials) if (slot == trial.slot) {
                Item item = installed.get(trial.owner);
                return item != null && item.enabled;
            }
            return false;
        }
    }

    static State initialize(Context context) throws IOException {
        return transact(context, store -> {
            State result = store.status();
            store.seedTrials(result);
            return result;
        });
    }

    // Caller supplies a separately downloaded signed index and explicit user action.
    static State importSignedBlocks(Context context,String packageId,byte[] indexBytes,String signatureHex,
                                    AndroidStreamStore.Progress progress) throws IOException {
        return transact(context, store -> {
            String id=id(packageId);require(indexBytes!=null && indexBytes.length<=1024*1024,LauncherI18n.tr("android.mod.limit"));
            JSONObject row=store.rows.getJSONObject(id);String sha=row.getString("sha256"),key=store.keys.getString(id);
            AndroidPlan.verifyFeed(indexBytes,signatureHex,key);
            String text=java.nio.charset.StandardCharsets.UTF_8.newDecoder().decode(java.nio.ByteBuffer.wrap(indexBytes)).toString();
            JSONObject index=AndroidPlan.parse(text);
            require(index.length()==4 && index.getInt("format")==1 && id.equals(index.getString("package")) && sha.equals(index.getString("digest")),LauncherI18n.tr("android.store.index"));
            store.verify(store.blob(sha),id,sha);
            store.blocks(sha).importHttps(store.root,index.getJSONObject("blocks"),progress);
            return store.status();
        });
    }

    static boolean importSignedPreviewBlocks(Context context,List<Preview> batch,Preview selected,byte[] bytes,String signature,
                                             AndroidStreamStore.Progress progress) throws IOException {
        return transact(context,store -> {
            store.checkBatch(batch);require(batch.contains(selected),LauncherI18n.tr("android.mod.stale"));
            require(bytes!=null && bytes.length<=1024*1024,LauncherI18n.tr("android.mod.limit"));
            String id=selected.id,sha=selected.sha256,key=store.keys.getString(id);
            require(key.equals(selected.key),LauncherI18n.tr("android.mod.author_changed"));AndroidPlan.verifyFeed(bytes,signature,key);
            String text=java.nio.charset.StandardCharsets.UTF_8.newDecoder().decode(java.nio.ByteBuffer.wrap(bytes)).toString();
            JSONObject index=AndroidPlan.parse(text);
            require(index.length()==4 && index.getInt("format")==1 && id.equals(index.getString("package")) && sha.equals(index.getString("digest")),LauncherI18n.tr("android.store.preview_index"));
            store.verify(selected.staged,id,sha);store.blocks(sha).importHttps(store.root,index.getJSONObject("blocks"),progress);
            for(Preview item:batch){store.verify(item.staged,item.id,item.sha256);try {store.blocks(item.sha256).check(store.root,true);}catch(IOException missing){return false;}}
            return true;
        });
    }

    // Conservative budget for a previously verified batch; no reservation is
    // implied. The final writer must still check space and preserve old state.
    static JSONObject storageEstimate(Context context,List<Preview> batch) throws IOException {
        return transact(context,store -> {
            store.checkBatch(batch);Map<String,Integer> parts=new LinkedHashMap<>();long archives=0;
            for(Preview item:batch){
                store.verify(item.staged,item.id,item.sha256);
                Path target=store.blob(item.sha256);
                if(Files.notExists(target,NOFOLLOW))archives+=item.size;
                else {regular(target);try{store.verify(target,item.id,item.sha256);}catch(IOException invalid){archives+=item.size;}}
                for(Map.Entry<String,Integer> part:store.blocks(item.sha256).sizes().entrySet()){
                    Integer previous=parts.put(part.getKey(),part.getValue());
                    require(previous==null || previous.equals(part.getValue()),LauncherI18n.tr("android.store.shared"));
                }
            }
            long missing=AndroidStreamStore.missingBytes(store.root,parts);
            long activeCopies=0;for(String id:names(store.rows))activeCopies+=store.rows.getJSONObject(id).optLong("size",0);
            long required=archives*2+missing*2+activeCopies;
            long free=store.root.toFile().getUsableSpace();
            return new JSONObject().put("archiveMissingBytes",archives).put("blockMissingBytes",missing)
                .put("launchCopyBudgetBytes",activeCopies).put("conservativeAdditionalBytes",required)
                .put("freeBytes",free).put("fits",free>=required)
                .put("note",LauncherI18n.tr("android.store.estimate"));
        });
    }

    /** Read-only accounting; never deletes archives, blocks, snapshots or player data. */
    static JSONObject storageReport(Context context) throws IOException {
        return transact(context,store -> store.storageReportLocked());
    }
    private JSONObject storageReportLocked() throws IOException, JSONException {
        AndroidMods store=this;
            JSONObject archives=new JSONObject(),blocks=new JSONObject();JSONArray problems=new JSONArray();
            for(String id:names(store.rows)){
                JSONObject row=store.rows.getJSONObject(id);
                for(String field:new String[]{"current","previous"}){
                    JSONObject item="current".equals(field)?row:row.optJSONObject("previous");if(item==null)continue;
                    String sha=item.getString("sha256"),scope=field+":"+id;Path path=store.blob(sha);
                    try {
                        store.verify(path,id,sha);
                        JSONObject entry=archives.optJSONObject(sha);
                        if(entry==null){entry=new JSONObject().put("bytes",Files.size(path)).put("scopes",new JSONArray());archives.put(sha,entry);}
                        entry.getJSONArray("scopes").put(scope);
                        for(Map.Entry<String,Integer> part:store.blocks(sha).sizes().entrySet()){
                            JSONObject block=blocks.optJSONObject(part.getKey());
                            if(block==null){block=new JSONObject().put("bytes",part.getValue()).put("scopes",new JSONArray());blocks.put(part.getKey(),block);}
                            else require(block.getInt("bytes")==part.getValue(),LauncherI18n.tr("android.store.shared"));
                            block.getJSONArray("scopes").put(scope);
                        }
                    }catch(IOException failure){problems.put(new JSONObject().put("scope",scope).put("message",failure.getMessage()));}
                }
            }
            for(String snapshotName:new String[]{"live","safe"}) {
            Path live=store.root.resolve(snapshotName);
            if(Files.isSymbolicLink(live)){problems.put(new JSONObject().put("scope",snapshotName).put("message",LauncherI18n.tr("android.store.symlink")));continue;}
            if(Files.isDirectory(live,NOFOLLOW))try{
                JSONObject expected=AndroidPlan.blocks(live.toFile());
                JSONObject liveLock=readJson(live.resolve("lock.json"));
                JSONObject livePackages=liveLock.getJSONObject("packages");
                for(String id:names(livePackages)){
                    String hash=livePackages.getJSONObject(id).getString("digest");
                    Path archive=live.resolve("library").resolve(id+".p4mod");regular(archive);
                    JSONObject entry=archives.optJSONObject(hash);
                    if(entry==null){entry=new JSONObject().put("bytes",Files.size(archive)).put("scopes",new JSONArray());archives.put(hash,entry);}
                    entry.getJSONArray("scopes").put(snapshotName+":"+id);
                }
                for(String hash:names(expected)){
                    int size=expected.getInt(hash);JSONObject block=blocks.optJSONObject(hash);
                    if(block==null){block=new JSONObject().put("bytes",size).put("scopes",new JSONArray());blocks.put(hash,block);}
                    else require(block.getInt("bytes")==size,LauncherI18n.tr("android.store.active"));
                    block.getJSONArray("scopes").put(snapshotName);
                }
            }catch(IOException failure){problems.put(new JSONObject().put("scope",snapshotName).put("message",failure.getMessage()));}
            }
            Path content=store.root.resolve("store");
            for(String hash:names(blocks)){
                JSONObject block=blocks.getJSONObject(hash);Path path=content.resolve(hash);
                boolean present=Files.isRegularFile(path,NOFOLLOW) && Files.size(path)==block.getLong("bytes");
                block.put("status",present?"present-unverified":"missing-or-wrong-size");
            }
            return new JSONObject().put("archives",archives).put("blocks",blocks).put("errors",problems)
                .put("complete",problems.length()==0).put("freeBytes",store.root.toFile().getUsableSpace())
                .put("collectionAllowed",false).put("note",LauncherI18n.tr("android.store.report"))
                .put("previousProfileOnly",store.db.has("previousProfile"));
    }

    private static boolean emptyOrAbsent(Path directory) throws IOException {
        if(Files.notExists(directory,NOFOLLOW))return true;
        if(Files.isSymbolicLink(directory)||!Files.isDirectory(directory,NOFOLLOW))return false;
        try(DirectoryStream<Path> children=Files.newDirectoryStream(directory)){return !children.iterator().hasNext();}
    }
    /** Explicit, lease-protected collection of unreferenced block-cache files only. */
    static JSONObject collectUnusedBlocks(Context context,boolean dryRun) throws IOException {
        return transact(context,store -> {
            try(AndroidContentLease ignored=AndroidContentLease.exclusive(context)){
                require(awaitingConfirmation.isEmpty(),LauncherI18n.tr("android.store.preview"));
                require(emptyOrAbsent(store.root.resolve("trial")) && emptyOrAbsent(store.root.resolve("play").resolve("trial")),LauncherI18n.tr("android.store.trial"));
                try(DirectoryStream<Path> pending=Files.newDirectoryStream(store.root,"stage-*")){require(!pending.iterator().hasNext(),LauncherI18n.tr("android.store.snapshot"));}
                try(DirectoryStream<Path> pending=Files.newDirectoryStream(store.library,"stage-*.p4mod")){require(!pending.iterator().hasNext(),LauncherI18n.tr("android.store.install"));}
                JSONObject report=store.storageReportLocked();require(report.getBoolean("complete"),LauncherI18n.tr("android.store.references"));
                JSONObject refs=report.getJSONObject("blocks");Path folder=store.root.resolve("store");
                JSONArray files=new JSONArray();Map<String,android.system.StructStat> stamps=new LinkedHashMap<>();long bytes=0;
                if(Files.notExists(folder,NOFOLLOW))return new JSONObject().put("dryRun",dryRun).put("files",files).put("bytes",0);
                require(!Files.isSymbolicLink(folder) && Files.isDirectory(folder,NOFOLLOW),LauncherI18n.tr("android.store.directory"));
                try(DirectoryStream<Path> items=Files.newDirectoryStream(folder)){
                    for(Path path:items){String name=path.getFileName().toString();
                        if(!name.matches("[0-9a-f]{64}") || refs.has(name))continue;
                        android.system.StructStat st;
                        try{st=android.system.Os.lstat(path.toString());}catch(android.system.ErrnoException e){throw new IOException(LauncherI18n.tr("android.store.path"),e);}
                        require(android.system.OsConstants.S_ISREG(st.st_mode) && st.st_nlink==1 && Files.isRegularFile(path,NOFOLLOW),LauncherI18n.tr("android.store.linked"));
                        bytes=Math.addExact(bytes,st.st_size);files.put(name);stamps.put(name,st);
                    }
                }
                if(!dryRun)for(int i=0;i<files.length();i++){
                    Path file=folder.resolve(files.getString(i));
                    android.system.StructStat st;
                    try{st=android.system.Os.lstat(file.toString());}catch(android.system.ErrnoException e){throw new IOException(LauncherI18n.tr("android.store.changed"),e);}
                    android.system.StructStat before=stamps.get(files.getString(i));
                    require(android.system.OsConstants.S_ISREG(st.st_mode) && st.st_nlink==1 && Files.isRegularFile(file,NOFOLLOW)
                        && before!=null && st.st_dev==before.st_dev && st.st_ino==before.st_ino && st.st_size==before.st_size && st.st_mtime==before.st_mtime,
                        LauncherI18n.tr("android.store.changed"));
                    Files.delete(file);
                }
                return new JSONObject().put("dryRun",dryRun).put("files",files).put("bytes",bytes);
            }
        });
    }

    // Export is independent of activation. Hold the repository lock only
    // while making a verified private snapshot, never while waiting on SAF.
    static void exportDocuments(Context context, Item expected, Uri target) throws IOException {
        require(expected.verified && "content".equals(target.getScheme()), LauncherI18n.tr("android.store.destination"));
        Path staged = Files.createTempFile(context.getCacheDir().toPath(), "guides-", ".zip");
        try {
            transact(context, store -> {
                String name = id(expected.id);
                String sha = digest(store.rows.getJSONObject(name).getString("sha256"));
                require(sha.equals(expected.sha256), LauncherI18n.tr("android.store.reselect"));
                Path archive = store.blob(sha);
                JSONObject plan = AndroidPlan.documents(archive.toFile(), store.keys);
                require(name.equals(plan.getString("id")) && sha.equals(plan.getString("digest")),
                        LauncherI18n.tr("android.store.record"));
                ModDocuments.write(archive, plan.getJSONArray("files"), staged);
                return null;
            });
            try (java.io.OutputStream stream = context.getContentResolver().openOutputStream(target,"w")) {
                require(stream != null, LauncherI18n.tr("android.store.export"));
                Files.copy(staged, stream);
            }
        } finally { Files.deleteIfExists(staged); }
    }

    // The installed package is inspected by the same native verifier as launch.
    // Selection is player-owned, independent of activation and the main save.
    static JSONObject wardrobePreview(Context context,String packageId) throws IOException {
        return transact(context,store -> store.wardrobePreviewLocked(id(packageId)));
    }
    private JSONObject wardrobePreviewLocked(String packageId) throws IOException,JSONException {
        require(rows.has(packageId),LauncherI18n.tr("android.store.first"));
        JSONObject row=rows.getJSONObject(packageId);String sha=digest(row.getString("sha256"));
        JSONObject manifest=verify(blob(sha),packageId,sha);
        JSONObject authored=manifest.optJSONObject("resources"),groups=new JSONObject();
        if(authored!=null)for(String key:names(authored)) {
            if(!key.matches("actors/palactor/[a-z0-9_-]+/[a-z0-9_.-]+\\.(dff|png|dds|anm)"))continue;
            String actor=key.split("/")[2];JSONArray group=groups.optJSONArray(actor);
            if(group==null){group=new JSONArray();groups.put(actor,group);}group.put(key);
        }
        return new JSONObject().put("package",packageId).put("name",row.optString("name",packageId))
            .put("digest",sha).put("signer",keys.getString(packageId)).put("groups",groups);
    }
    static void wardrobeAuthorize(Context context,String packageId,String actor,String part,String expectedDigest,JSONArray requested) throws IOException {
        transact(context,store -> {
            require(actor.matches("[a-z0-9_-]{1,64}") && part.matches("[A-Za-z0-9_-]{1,64}"),LauncherI18n.tr("android.store.actor"));
            JSONObject preview=store.wardrobePreviewLocked(id(packageId));
            require(preview.getString("digest").equals(expectedDigest),LauncherI18n.tr("android.store.confirm"));
            JSONArray resources=preview.getJSONObject("groups").optJSONArray(actor);
            require(resources!=null && requested!=null && requested.length()>0 && requested.length()<=256,LauncherI18n.tr("android.store.choose"));
            Set<String> allowed=new HashSet<>(),chosen=new HashSet<>();
            for(int i=0;i<resources.length();i++)allowed.add(resources.getString(i));
            for(int i=0;i<requested.length();i++)require(allowed.contains(requested.getString(i)) && chosen.add(requested.getString(i)),LauncherI18n.tr("android.store.duplicates"));
            Path base=directory(store.root,"wardrobe"),file=base.resolve("selection.json");
            JSONObject old=Files.exists(file,NOFOLLOW)?readJson(file):new JSONObject().put("schema",1).put("items",new JSONArray());
            old=store.wardrobeImport(old);
            JSONArray items=old.optJSONArray("items"),next=new JSONArray();
            for(int i=0;items!=null && i<items.length();i++){
                JSONObject item=items.getJSONObject(i);
                if(!actor.equals(item.optString("actor")) || !part.equals(item.optString("part")))next.put(item);
            }
            next.put(new JSONObject().put("package",packageId).put("digest",expectedDigest)
                .put("signer",preview.getString("signer")).put("actor",actor).put("part",part).put("keys",requested));
            JSONObject saved=WardrobeCandidates.remember(old,next,next.getJSONObject(next.length()-1));
            writeJson(file,saved);
            try {Path live=store.root.resolve("live");if(Files.isDirectory(live,NOFOLLOW))store.wardrobePublish(live,saved);}
            catch(IOException | JSONException | RuntimeException failure){writeJson(file,old);throw failure;}
            return null;
        });
    }
    static void wardrobeRevoke(Context context) throws IOException {
        transact(context,store -> {Path base=directory(store.root,"wardrobe"),file=base.resolve("selection.json");
            JSONObject old=Files.exists(file,NOFOLLOW)?readJson(file):new JSONObject().put("schema",1).put("items",new JSONArray());
            JSONObject empty=new JSONObject().put("schema",1).put("items",new JSONArray());writeJson(file,empty);
            try {Path live=store.root.resolve("live");if(Files.isDirectory(live,NOFOLLOW))store.wardrobePublish(live,empty);}
            catch(IOException | JSONException | RuntimeException failure){writeJson(file,old);throw failure;}
            return null;});
    }
    private void wardrobeSnapshot(Path pending) throws IOException,JSONException {
        Path settings=root.resolve("wardrobe").resolve("selection.json");
        if(Files.notExists(settings,NOFOLLOW))return;
        JSONObject saved=readJson(settings);
        JSONObject choice=wardrobeImport(saved);
        if(choice!=saved)writeJson(settings,choice);
        wardrobePublish(pending,choice);
    }
    private JSONObject wardrobeImport(JSONObject saved) {
        try {
            return WardrobeCandidates.confirmed(root.resolve("live").resolve("wardrobe"),saved);
        } catch(IOException | JSONException | RuntimeException ex) {
            android.util.Log.w("PAL4Wardrobe",LauncherI18n.tr("android.store.ignored"),ex);
            return saved;
        }
    }
    private Path wardrobeSource(JSONObject item) throws IOException,JSONException {
        String owner=id(item.getString("package")),sha=digest(item.getString("digest"));
        if(!rows.has(owner) || !sha.equals(rows.getJSONObject(owner).optString("sha256")) ||
                !keys.optString(owner).equals(item.getString("signer")))return null;
        String actor=item.getString("actor");
        require(actor.matches("[a-z0-9_-]{1,64}"),LauncherI18n.tr("android.store.wardrobe"));
        JSONArray resources=wardrobePreviewLocked(owner).getJSONObject("groups").getJSONArray(actor);
        Set<String> allowed=new HashSet<>();
        for(int i=0;i<resources.length();i++)allowed.add(resources.getString(i));
        JSONArray requested=item.getJSONArray("keys");
        require(requested.length()>0 && requested.length()<=256,LauncherI18n.tr("android.store.count"));
        String body="actors/palactor/"+actor+"/"+actor+".dff";
        for(int i=0;i<requested.length();i++){
            String key=requested.getString(i);
            require(allowed.remove(key) && (key.equals(body)||key.endsWith(".png")||key.endsWith(".dds")),
                    LauncherI18n.tr("android.store.unsupported"));
        }
        return blob(sha);
    }
    private void wardrobePublish(Path runtime,JSONObject saved) throws IOException,JSONException {
        require(saved.getInt("schema")==1,LauncherI18n.tr("android.store.version"));
        JSONArray items=saved.getJSONArray("items");require(items.length()<=256,LauncherI18n.tr("android.store.limit"));
        Path wardrobe=directory(runtime,"wardrobe");
        Path active=wardrobe.resolve("active.json");
        JSONObject old=Files.exists(active,NOFOLLOW)?readJson(active):null;
        try {
            wardrobeActivate(wardrobe,items);
            WardrobeCandidates.publish(wardrobe,saved,this::wardrobeSource);
        } catch(IOException | JSONException | RuntimeException ex){
            if(old!=null)writeJson(active,old);else Files.deleteIfExists(active);
            throw ex;
        }
    }
    private void wardrobeActivate(Path wardrobe,JSONArray items) throws IOException,JSONException {
        if(items.length()==0){writeJson(wardrobe.resolve("active.json"),new JSONObject().put("schema",1).put("revision",JSONObject.NULL));return;}
        String rev=UUID.randomUUID().toString().replace("-","");
        Path revisions=directory(wardrobe,"revisions"),revision=directory(revisions,rev),library=directory(revision,"library");
        JSONObject trust=new JSONObject(),byOwner=new JSONObject();JSONArray grants=new JSONArray(),selections=new JSONArray();Set<String> used=new HashSet<>();
        for(int n=0;n<items.length();n++){
            JSONObject item=items.getJSONObject(n);String owner=id(item.getString("package")),sha=digest(item.getString("digest"));
            if(!rows.has(owner) || !sha.equals(rows.getJSONObject(owner).optString("sha256")) ||
               !keys.optString(owner).equals(item.getString("signer"))) {
                android.util.Log.w("PAL4Wardrobe",LauncherI18n.trf("android.store.reauthorize", owner));continue;
            }
            JSONObject preview=wardrobePreviewLocked(owner);String actor=item.getString("actor"),part=item.getString("part");
            require(actor.matches("[a-z0-9_-]{1,64}") && part.matches("[A-Za-z0-9_-]{1,64}"),LauncherI18n.tr("android.store.part"));
            JSONArray allowed=preview.getJSONObject("groups").optJSONArray(actor),requested=item.getJSONArray("keys");
            require(allowed!=null && requested.length()>0 && requested.length()<=256,LauncherI18n.tr("android.store.assets"));
            Set<String> permitted=new HashSet<>();for(int i=0;i<allowed.length();i++)permitted.add(allowed.getString(i));
            for(int i=0;i<requested.length();i++)require(permitted.contains(requested.getString(i)),LauncherI18n.tr("android.store.assets"));
            JSONObject grant=byOwner.optJSONObject(owner);
            if(grant==null){snapshotArchive(blob(sha),library.resolve(owner+".p4mod"));trust.put(owner,item.getString("signer"));
                grant=new JSONObject().put("owner",owner).put("digest",sha).put("signer",item.getString("signer")).put("keys",new JSONArray());
                byOwner.put(owner,grant);grants.put(grant);}
            else require(sha.equals(grant.getString("digest")),LauncherI18n.tr("android.store.mixed"));
            for(int i=0;i<requested.length();i++){
                String key=requested.getString(i),slot=item.optString("layer","");
                require(key.startsWith("actors/palactor/"+actor+"/") && WardrobeCandidates.rememberKey(used,key,actor,slot),LauncherI18n.tr("android.store.conflict"));
                grant.getJSONArray("keys").put(key);
                JSONObject selected=new JSONObject().put("schema",1).put("actor",actor).put("part",part).put("package",owner)
                    .put("digest",sha).put("signer",item.getString("signer")).put("resource",key);
                if(!slot.isEmpty())selected.put("layer",slot);
                selections.put(selected);
            }
        }
        if(selections.length()==0){writeJson(wardrobe.resolve("active.json"),new JSONObject().put("schema",1).put("revision",JSONObject.NULL));return;}
        writeJson(revision.resolve("trust.json"),trust);
        writeJson(revision.resolve("grant.json"),new JSONObject().put("schema",1).put("grants",grants).put("selections",selections));
        writeJson(wardrobe.resolve("active.json"),new JSONObject().put("schema",1).put("revision",rev));
    }

    static State status(Context context) throws IOException {
        return transact(context, store -> { store.deepCheck = true; return store.status(); });
    }

    // Conservative release ordering: reject prereleases and non-canonical versions.
    // Rollback is an explicit, separately verified operation and bypasses this check.
    static int compareRelease(String left, String right) throws IOException {
        require(left.matches("(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)")
                && right.matches("(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)"),
                LauncherI18n.tr("android.store.compare"));
        String[] a=left.split("\\."), b=right.split("\\.");
        for (int i=0;i<3;i++) {
            int c=new java.math.BigInteger(a[i]).compareTo(new java.math.BigInteger(b[i]));
            if(c!=0)return c;
        }
        return 0;
    }

    enum BaseUpdate {
        NONE(""), SIGNER("android.store.signer"), NEWER("android.store.newer"),
        MISMATCH("android.store.mismatch"), OLDER("android.store.older"), INCOMPARABLE("android.store.incomparable");
        final String key;
        BaseUpdate(String key) { this.key = key; }
        String message() { return this == NONE ? "" : LauncherI18n.tr(key); }
    }

    static BaseUpdate bundledBaseUpdate(Item installed, Item bundled) {
        if (installed == null || bundled == null || !installed.system || !installed.verified) return BaseUpdate.NONE;
        if (!installed.key.equals(bundled.key)) return BaseUpdate.SIGNER;
        if (installed.sha256.equals(bundled.sha256)) return BaseUpdate.NONE;
        try {
            int order = compareRelease(bundled.version, installed.version);
            return order > 0 ? BaseUpdate.NEWER : order == 0 ? BaseUpdate.MISMATCH : BaseUpdate.OLDER;
        } catch (IOException e) { return BaseUpdate.INCOMPARABLE; }
    }

    // Pins are provisional in this transaction until the existing batch
    // confirmation verifies every staged archive again and commits the DB.
    private void temporaryPin(String name,String signer) throws IOException,JSONException {
        id(name);digest(signer);
        require(!system(name) && (!keys.has(name) || signer.equals(keys.getString(name))) &&
                (!rows.has(name) || keys.has(name)),LauncherI18n.trf("android.store.pin", name));
        keys.put(name,signer);
    }

    static List<Preview> previewCollection(Context context,OfflineCollection source,Set<String> selected,
                                           String signer,AndroidStreamStore.Progress progress) throws IOException {
        List<Preview> result=new ArrayList<>();
        try {
            return transact(context,store -> {
                Set<String> batch=OfflineCollection.select(source.rows,selected,names(store.rows));
                require(batch.equals(selected),LauncherI18n.tr("android.store.retry"));
                for(String name:batch) {
                    progress.update(result.size(),batch.size());
                    JSONObject hint=source.rows.get(name);
                    require(signer.equals(hint.getString("key")),LauncherI18n.trf("android.store.batch_key", name));
                    store.temporaryPin(name,signer);
                    Uri file=source.archives.get(name+".p4mod");
                    require(file!=null,LauncherI18n.trf("android.store.offline", name));
                    Preview item=store.stage(null,()->context.getContentResolver().openInputStream(file),
                            OfflineCollection.CREDIT,true);
                    result.add(item);
                    require(item.id.equals(name) && item.version.equals(hint.getString("version")) &&
                            item.sha256.equals(hint.getString("digest")) && item.size==hint.getLong("size"),
                            LauncherI18n.trf("android.store.identity", name));
                    OfflineCollection.verifyEntry(hint,store.checkedArchives.get(item.staged));
                    if(store.rows.has(name)){
                        JSONObject old=store.rows.getJSONObject(name);
                        require(!old.getString("version").equals(item.version) ||
                                old.getString("sha256").equals(item.sha256),LauncherI18n.trf("android.store.overwrite", name));
                    }
                }
                store.checkBatch(result);
                progress.update(batch.size(),batch.size());
                return result;
            });
        } catch(IOException|RuntimeException error) {
            for(Preview item:result)cancel(item);
            throw error;
        }
    }

    static Preview preview(Context context, String id, Uri source) throws IOException {
        return transact(context, store -> store.prepare(id, source));
    }

    static Preview previewFile(Context context, File file) throws IOException {
        require(file != null, LauncherI18n.tr("android.store.cache"));
        return transact(context, store -> {
            Path path = file.toPath();
            regular(path);
            require(Files.size(path) <= MAX_ARCHIVE, LauncherI18n.tr("android.store.size"));
            return store.stage(null, () -> Files.newInputStream(path, NOFOLLOW), CACHE);
        });
    }

    // Re-open the signed source under the same repository lock. A SAF tree
    // only supplies bytes for known hashes, never an unsigned descriptor.
    static void importBlocks(Context context, List<Preview> previews, Uri tree,
                             AndroidStreamStore.Progress progress) throws IOException {
        List<Preview> batch = new ArrayList<>(previews);
        transact(context, store -> {
            store.checkBatch(batch);
            AndroidStreamStore parts = new AndroidStreamStore();
            for (Preview candidate : batch) {
                store.verify(candidate.staged, candidate.id, candidate.sha256);
                parts.add(store.blockSizes.get(candidate.sha256));
            }
            parts.importTree(context, store.root, tree, progress);
            return null;
        });
    }

    static State repairBlocks(Context context, Item installed, Uri tree, AndroidStreamStore.Progress progress)
            throws IOException {
        return transact(context, store -> {
            require(installed != null && store.rows.getJSONObject(installed.id).getString("sha256").equals(installed.sha256),
                    LauncherI18n.tr("android.store.installed"));
            store.verify(store.blob(installed.sha256), installed.id, installed.sha256);
            store.blocks(installed.sha256).importTree(context, store.root, tree, progress);
            return store.status();
        });
    }

    static synchronized void cancel(Preview candidate) {
        if (candidate != null && awaitingConfirmation.remove(candidate.staged)) discard(candidate.staged);
    }

    static State confirm(Context context, Preview candidate) throws IOException {
        return confirmBatch(context, Collections.singletonList(candidate));
    }

    // Consume the complete preview set. No caller can retry a partial batch
    // or confirm the same preview after another selection has committed.
    static State confirmBatch(Context context, List<Preview> previews) throws IOException {
        require(previews != null, LauncherI18n.tr("android.store.candidate"));
        List<Preview> batch = new ArrayList<>(previews);
        try {
            return transact(context, store -> {
                store.checkBatch(batch);
                Set<String> submitted = new HashSet<>();
                for (Preview part : batch) submitted.add(part.id);
                boolean replan = false;
                for (Preview candidate : batch) {
                    JSONObject manifest = store.verify(candidate.staged, candidate.id, candidate.sha256);
                    JSONObject work=manifest.optJSONObject("work");
                    if(work!=null) require(submitted.containsAll(members(work)), LauncherI18n.tr("android.store.all"));
                    if(store.rows.has(candidate.id)) {
                        JSONObject current=store.rows.getJSONObject(candidate.id);
                        if (store.system(candidate.id) && !candidate.sha256.equals(current.getString("sha256"))) {
                            require(candidate.source.equals(BUILTIN), LauncherI18n.tr("android.store.base"));
                            require(store.readItem(candidate.id,current,true).verified, LauncherI18n.tr("android.store.invalid"));
                            require(compareRelease(candidate.version,current.getString("version"))>0,
                                    LauncherI18n.tr("android.store.upgrade"));
                        }
                        JSONObject old=current.optJSONObject("work");
                        if(old!=null) require(work!=null && old.getString("id").equals(work.getString("id"))
                                && members(old).equals(members(work)), LauncherI18n.tr("android.store.parts"));
                    }
                    store.blocks(candidate.sha256).check(store.root, true);
                    if(candidate.collection)store.db.getJSONObject("authors").put(candidate.id,candidate.key);
                    JSONObject row = receipt(manifest, candidate.source, Files.size(candidate.staged));
                    replan |= store.stageRevision(row, candidate.staged);
                }
                return store.commitRevisions(replan);
            });
        } finally {
            for (Preview candidate : batch) cancel(candidate);
        }
    }

    private void checkBatch(List<Preview> batch) throws IOException, JSONException {
        boolean collection=!batch.isEmpty() && batch.get(0)!=null && batch.get(0).collection;
        require(!batch.isEmpty() && batch.size() <= (collection?OfflineCollection.COUNT:MAX_BATCH),
                LauncherI18n.tr("android.store.many"));
        String generation = db.getString("generation");
        Set<String> ids = new HashSet<>();
        long total = 0;
        for (Preview candidate : batch) {
            require(candidate!=null && candidate.collection==collection,LauncherI18n.tr("android.store.origin"));
            if(collection){
                require(batch.get(0).key.equals(candidate.key),LauncherI18n.tr("android.store.signatures"));
                temporaryPin(candidate.id,candidate.key);
            }
            require(library.equals(candidate.staged.getParent())
                    && awaitingConfirmation.contains(candidate.staged)
                    && generation.equals(candidate.generation)
                    && candidate.key.equals(keys.optString(candidate.id)), LauncherI18n.tr("android.store.config"));
            require(ids.add(candidate.id), LauncherI18n.trf("android.store.duplicate", candidate.id));
            total += candidate.size;
            require(total <= (collection?OfflineCollection.BYTES:MAX_BATCH_BYTES), LauncherI18n.tr("android.store.batch_size"));
        }
    }

    static Set<String> members(JSONObject work) throws JSONException {
        Set<String> group=new LinkedHashSet<>();
        JSONArray parts=work.getJSONArray("members");
        for(int i=0;i<parts.length();i++) group.add(parts.getString(i));
        return group;
    }

    static Set<String> members(Item item) throws JSONException {
        JSONObject work=item.manifest.optJSONObject("work");
        return work==null ? Collections.singleton(item.id) : members(work);
    }

    private Set<String> group(String id) throws IOException, JSONException {
        JSONObject row=rows.getJSONObject(id);
        if(!row.has("work")) return Collections.singleton(id);
        // Only receipts written together by the verified installation transaction
        // may be managed together. Disabling/removing must also work after disk
        // damage; enabling is independently verified by the native resolver.
        JSONObject work=row.getJSONObject("work");
        Set<String> ids=members(work);
        require(ids.contains(id),LauncherI18n.tr("android.store.work"));
        for(String member:ids) {
            JSONObject peer=rows.getJSONObject(member);
            require(equal(work,peer.optJSONObject("work")) && !system(member)
                    && keys.getString(id).equals(keys.getString(member))
                    && row.getString("version").equals(peer.getString("version")),LauncherI18n.tr("android.store.inconsistent"));
        }
        return ids;
    }

    static State rollback(Context context, String id) throws IOException {
        return transact(context, store -> {
            boolean replan=false;
            for(String part:store.group(id)) {
                JSONObject previous = store.rows.getJSONObject(part).getJSONObject("previous");
                String sha = previous.getString("sha256");
                Path archive = store.blob(sha);
                JSONObject signed = store.verify(archive, part, sha);
                store.blocks(sha).check(store.root, true);
                replan |= store.stageRevision(receipt(signed, previous.getString("source"), Files.size(archive)), null);
            }
            return store.commitRevisions(replan);
        });
    }

    static State uninstall(Context context, String id) throws IOException {
        return transact(context, store -> {
            require(store.rows.has(id) && !store.system(id), LauncherI18n.tr("android.store.locked"));
            Set<String> parts=store.group(id);
            require(Collections.disjoint(store.enabled(store.db.getJSONObject("profile")),parts), LauncherI18n.trf("android.store.disable", id));
            for (String owner : names(store.rows)) {
                if (parts.contains(owner)) continue;
                JSONObject row = store.rows.getJSONObject(owner);
                Item item = store.readItem(owner, row, false);
                JSONObject dependencies = item.verified ? requirements(item.manifest) : row.getJSONObject("requires");
                for(String part:parts)
                    require(!dependencies.has(part), LauncherI18n.trf("android.store.dependency", owner, part));
            }
            for(String part:parts) store.rows.remove(part);
            return store.commit(false);
        });
    }

    static State trust(Context context, String id, String key) throws IOException {
        return transact(context, store -> {
            id(id);
            require(key != null, LauncherI18n.tr("android.store.key"));
            String value = key.trim().toLowerCase(Locale.ROOT);
            fingerprint(value);
            if (store.index.containsKey(id) || store.rows.has(id)) {
                require(value.equals(store.keys.getString(id)), LauncherI18n.tr("android.store.replace"));
                return store.status();
            }
            store.db.getJSONObject("authors").put(id, value);
            store.keys.put(id, value);
            return store.commit(false);
        });
    }

    static State setEnabled(Context context, String id, boolean on) throws IOException {
        return transact(context, store -> {
            require(store.rows.has(id) && !store.system(id), LauncherI18n.tr("android.store.toggle"));
            JSONObject proposed = new JSONObject(store.db.getJSONObject("profile").toString());
            Set<String> selection = store.enabled(proposed);
            require(!id.equals(proposed.getString("base")), LauncherI18n.tr("android.store.switch"));
            selection.remove(proposed.getString("base"));
            Set<String> parts=store.group(id);
            if (on) selection.addAll(parts); else selection.removeAll(parts);
            proposed.put("enabled", new JSONArray(selection));
            if (!on) for(String part:parts) AndroidPlan.deselect(proposed, part);
            return store.changeProfile(proposed);
        });
    }

    // Commit a game-authored proposal only after matching the exact live and
    // repository locks and revalidating the current signed package. Called by
    // the UI worker under the same .install.lock used by the game writer.
    static State archiveLiveSettings(Context context,String expectedRevision) throws IOException {
        return transact(context,store -> {
            require(expectedRevision!=null && expectedRevision.matches("[0-9a-f]{32}"),LauncherI18n.tr("android.store.proposal_version"));
            Path source=store.root.resolve("live").resolve("live-settings.json");regular(source);
            require(Files.size(source)>0 && Files.size(source)<=(4L<<20),LauncherI18n.tr("android.store.proposal_size"));
            require(expectedRevision.equals(readJson(source).optString("revision")),LauncherI18n.tr("android.store.proposal_check"));
            Path archive=directory(store.root,"live-conflicts").resolve(expectedRevision+".json");
            require(Files.notExists(archive,NOFOLLOW),LauncherI18n.tr("android.store.history"));
            Files.move(source,archive,java.nio.file.StandardCopyOption.ATOMIC_MOVE);
            return store.status();
        });
    }

    static State applyLiveSettings(Context context,String expectedRevision) throws IOException {
        return transact(context,store -> {
            require(expectedRevision!=null && expectedRevision.matches("[0-9a-f]{32}"),LauncherI18n.tr("android.store.proposal_version"));
            Path live=store.root.resolve("live");
            require(Files.isDirectory(live,NOFOLLOW),LauncherI18n.tr("android.store.snapshot_changed"));
            Path path=live.resolve("live-settings.json");regular(path);
            require(Files.size(path)>0 && Files.size(path)<=(4L<<20),LauncherI18n.tr("android.store.proposal_size"));
            JSONObject request=readJson(path);
            require(request.length()==4 && request.optInt("schema")==1 && expectedRevision.equals(request.optString("revision")),LauncherI18n.tr("android.store.proposal_review"));
            JSONObject original=request.getJSONObject("lock");
            require(equal(original,readJson(live.resolve("lock.json"))) && equal(original,store.db.getJSONObject("lock")),LauncherI18n.tr("android.store.retained"));
            JSONObject owners=request.getJSONObject("owners"),rows=store.rows;
            require(owners.length()>0 && owners.length()<=64,LauncherI18n.tr("android.store.authors"));
            JSONObject profile=new JSONObject(store.db.getJSONObject("profile").toString());
            JSONObject settings=profile.optJSONObject("settings");
            if(settings==null){settings=new JSONObject();profile.put("settings",settings);}
            Set<String> enabled=store.enabled(profile);
            for(String owner:names(owners)){
                id(owner);JSONObject record=owners.getJSONObject(owner);
                require(record.length()==3 && record.getString("revision").matches("[0-9a-f]{32}") && rows.has(owner),LauncherI18n.tr("android.store.removed"));
                JSONObject row=rows.getJSONObject(owner);
                require(row.getString("sha256").equals(digest(record.getString("digest"))),LauncherI18n.tr("android.store.owner"));
                Item item=store.readItem(owner,row,enabled.contains(owner));
                require(item.enabled && item.verified,LauncherI18n.tr("android.store.untrusted"));
                JSONObject edits=record.getJSONObject("edits"),specs=item.manifest.optJSONObject("settings");
                require(edits.length()>0 && edits.length()<=64 && specs!=null,LauncherI18n.tr("android.store.proposal"));
                JSONObject values=settings.optJSONObject(owner);
                if(values==null){values=new JSONObject();settings.put(owner,values);}
                for(String key:names(edits)){
                    JSONObject spec=specs.optJSONObject(key);
                    require(spec!=null && spec.opt("live") instanceof Boolean && spec.optBoolean("live",false),LauncherI18n.trf("android.store.field", key));
                    values.put(key,edits.get(key));
                }
            }
            // Native resolver validates each value; only settings may differ.
            JSONObject candidate=resolve(store.items(profile,false),profile);
            JSONObject before=new JSONObject(original.toString()),after=new JSONObject(candidate.toString());
            before.remove("settings");after.remove("settings");
            require(equal(before,after),LauncherI18n.tr("android.store.graph"));
            store.changeProfile(profile);
            try { Files.delete(path); }
            catch(IOException error) { android.util.Log.w("PAL4LiveSettings",LauncherI18n.tr("android.store.committed"),error); }
            return store.status();
        });
    }

    static State apply(Context context, JSONObject profile) throws IOException {
        require(profile != null, LauncherI18n.tr("android.store.missing"));
        return transact(context, store -> store.changeProfile(new JSONObject(profile.toString())));
    }

    static State rollbackProfile(Context context) throws IOException {
        return transact(context, store -> {
            require(store.db.has("previousProfile"), LauncherI18n.tr("android.store.previous"));
            return store.changeProfile(store.db.getJSONObject("previousProfile"));
        });
    }

    static void prepareLaunch(Context context, boolean safe) throws IOException {
        transact(context, store -> {
            // Rebuilding live would otherwise silently delete the game's pending edits.
            if(!safe) require(!Files.exists(store.root.resolve("live").resolve("live-settings.json"),NOFOLLOW),
                    LauncherI18n.tr("android.store.pending"));
            store.launch(safe); return null;
        }, safe);
    }

    private interface Operation<T> { T run(AndroidMods store) throws IOException, JSONException; }

    private static <T> T transact(Context context, Operation<T> action) throws IOException {
        return transact(context, action, false);
    }

    private static synchronized <T> T transact(Context context, Operation<T> action, boolean safe) throws IOException {
        require(BuildConfig.MOD_MANAGER, LauncherI18n.tr("android.store.manager"));
        try {
            Path root = directory(context.getFilesDir().toPath(), "mods");
            try (FileChannel channel = FileChannel.open(root.resolve(".install.lock"),
                    StandardOpenOption.CREATE, StandardOpenOption.WRITE, NOFOLLOW);
                 FileLock ignored = channel.lock()) {
                AndroidMods store = new AndroidMods(context, root, safe);
                return action.run(store);
            }
        } catch (JSONException | SecurityException | IllegalStateException | LinkageError e) {
            throw new IOException(LauncherI18n.trf("android.store.failed", e.getMessage()), e);
        }
    }

    private final Context context;
    private final Path root, library, repository;
    private final Map<String, JSONObject> index = new LinkedHashMap<>();
    private final List<Trial> trials = new ArrayList<>();
    // Lives only under this transaction's writer lock. Neither status nor
    // confirmation can reuse another request's signature/inspection result.
    private final Map<String, JSONObject> blockSizes = new LinkedHashMap<>();
    private boolean deepCheck;
    private final Set<String> newlyEnabled = new HashSet<>();

    private AndroidStreamStore blocks(String digest) throws IOException, JSONException {
        AndroidStreamStore parts = new AndroidStreamStore();
        parts.add(blockSizes.get(digest));
        return parts;
    }

    private final Map<Path, JSONObject> checkedArchives = new LinkedHashMap<>();
    private final Map<String, Path> pendingArchives = new LinkedHashMap<>();
    private final Set<String> revised = new HashSet<>();
    private final JSONObject db, rows, keys = new JSONObject();
    private final String base;

    private AndroidMods(Context owner, Path path, boolean safe) throws IOException, JSONException {
        context = owner;
        root = path;
        library = directory(root, "library");
        repository = root.resolve("repository.json");
        JSONObject catalog;
        try (InputStream input = context.getAssets().open("mods/index.json")) { catalog = readJson(input); }
        base = id(catalog.getString("base"));
        JSONArray packages = catalog.getJSONArray("packages");
        for (int i = 0; i < packages.length(); ++i) {
            JSONObject entry = packages.getJSONObject(i);
            String id = id(entry.getString("id"));
            require(index.put(id, entry) == null, LauncherI18n.trf("android.store.builtin_duplicate", id));
            String key = entry.getString("key").toLowerCase(Locale.ROOT);
            fingerprint(key);
            entry.put("key", key);
            keys.put(id, key);
        }
        require(system(base), LauncherI18n.tr("android.store.builtin_missing"));
        if (catalog.has("trials")) {
            JSONArray demos = catalog.getJSONArray("trials");
            Set<Integer> seen = new HashSet<>();
            for (int i = 0; i < demos.length(); ++i) {
                JSONObject entry = demos.getJSONObject(i);
                int slot = entry.getInt("slot");
                String ownerId = entry.getString("owner");
                require(slot >= 0 && slot <= 99 && seen.add(slot)
                        && index.containsKey(ownerId), LauncherI18n.tr("android.store.save"));
                String preview=entry.optString("preview","");
                require(preview.isEmpty() || preview.matches("[A-Za-z0-9_-]{1,96}\\.png"), LauncherI18n.tr("android.store.trial_name"));
                trials.add(new Trial(slot, ownerId, entry.getString("title"), entry.optString("hint"),null,false,preview));
            }
        }
        // Legacy catalogs sometimes had one trial-marked package and numeric DAT
        // assets without card records. Discover those slots without assuming IDs.
        String legacyOwner=null;boolean ambiguous=false;
        for(JSONObject entry:index.values())if(entry.optBoolean("trial")){
            if(legacyOwner!=null)ambiguous=true;else legacyOwner=entry.getString("id");
        }
        if(legacyOwner!=null && !ambiguous){
            Set<Integer> occupied=new HashSet<>();for(Trial item:trials)occupied.add(item.slot);
            String[] assets=context.getAssets().list("mods");
            if(assets!=null)for(String asset:assets)if(asset.matches("(?:0|[1-9][0-9]?)\\.dat")){
                int slot=Integer.parseInt(asset.substring(0,asset.length()-4));
                if(occupied.add(slot))trials.add(new Trial(slot,legacyOwner,LauncherI18n.trf("android.store.trial_slot", slot),LauncherI18n.tr("android.store.separate")));
            }
        }
        if (catalog.has("isolatedTestSigner")) {
            // Never adopt an existing unpinned base, even on a safe launch.
            // A legacy outfit-only selection has no installed base to replace.
            String signer = catalog.getString("isolatedTestSigner");
            require(signer.equals(keys.getString(base)), LauncherI18n.tr("android.store.test"));
            if (!Files.notExists(repository, NOFOLLOW)) {
                require(signer.equals(readJson(repository).getJSONObject("authors").optString(base)),
                        LauncherI18n.tr("android.store.isolated"));

            }
        }
        boolean fresh = safe || Files.notExists(repository, NOFOLLOW);
        db = fresh ? new JSONObject().put("format", 2).put("installed", new JSONObject())
                .put("authors", new JSONObject()) : readJson(repository);
        require(db.getInt("format") == 2, LauncherI18n.tr("android.store.repo"));
        rows = db.getJSONObject("installed");
        if (safe) return;
        JSONObject authors = db.getJSONObject("authors");
        for (String name : names(authors)) {
            String key = authors.getString(name);
            fingerprint(key);
            require(!index.containsKey(name) || key.equals(keys.getString(name)), LauncherI18n.trf("android.store.pinned", name));
            keys.put(id(name), key);
        }
        // A different process may still own a pending preview. Preserve staging
        // until an explicit recovery protocol can prove its owner is gone.
        if (fresh) migrate(catalog);
        else require(db.has("generation") && db.has("profile") && db.has("lock"), LauncherI18n.tr("android.store.commit"));
    }

    private boolean system(String id) {
        return index.containsKey(id) && index.get(id).optBoolean("system");
    }

    private void seedTrials(State state) throws IOException {
        for (Trial trial : trials) {
            Path saves = directory(directory(root, "play"), "save");
            String name = trial.slot + ".dat";
            seed(context, saves.resolve(name), "mods/" + name);
        }
    }

    private static Set<String> names(JSONObject object) {
        Set<String> out = new LinkedHashSet<>();
        java.util.Iterator<String> it = object.keys();
        while (it.hasNext()) out.add(it.next());
        return out;
    }

    private Path blob(String hash) throws IOException {
        return library.resolve(digest(hash) + ".p4mod");
    }

    private Set<String> enabled(JSONObject profile) throws IOException, JSONException {
        Set<String> result = new LinkedHashSet<>();
        result.add(id(profile.getString("base")));
        JSONArray values = profile.getJSONArray("enabled");
        for (int i = 0; i < values.length(); i++) {
            String id = id(values.getString(i));
            require(result.add(id), LauncherI18n.trf("android.store.enabled", id));
        }
        return result;
    }

    private JSONObject verify(Path path, String expectedId, String expectedDigest) throws IOException, JSONException {
        regular(path);
        require(Files.size(path) <= MAX_ARCHIVE, LauncherI18n.tr("android.store.size"));
        JSONObject manifest = checkedArchives.get(path);
        if (manifest == null) {
            JSONObject inspected = AndroidPlan.inspectDetails(path.toFile(), keys);
            manifest = inspected.getJSONObject("manifest");
            blockSizes.put(manifest.getString("digest"), inspected.getJSONObject("blocks"));
        }
        String id = id(manifest.getString("id"));
        require(expectedId == null || expectedId.equals(id), LauncherI18n.trf("android.store.id", id));
        require(keys.has(id), LauncherI18n.trf("android.store.trust", id));
        require(expectedDigest.equals(manifest.getString("digest")), LauncherI18n.trf("android.store.digest", id));
        checkedArchives.put(path, manifest);
        return manifest;
    }

    private static JSONObject requirements(JSONObject manifest) {
        JSONObject requires = manifest.optJSONObject("requires");
        JSONObject packages = requires == null ? null : requires.optJSONObject("packages");
        return packages == null ? new JSONObject() : packages;
    }

    private static JSONObject receipt(JSONObject manifest, String source, long size) throws JSONException {
        JSONObject resources = manifest.optJSONObject("resources");
        return new JSONObject().put("id", manifest.getString("id")).put("version", manifest.getString("version"))
                .putOpt("work",manifest.optJSONObject("work"))
                .put("sha256", manifest.getString("digest")).put("size", size).put("source", source)
                .put("resources", resources == null ? 0 : resources.length())
                .put("name", manifest.optString("name", manifest.getString("id")))
                .put("description", manifest.optString("description")).put("author", manifest.optString("author"))
                .put("requires", requirements(manifest));
    }

    private Preview prepare(String builtin, Uri source) throws IOException, JSONException {
        require(source == null ? index.containsKey(builtin) : builtin == null && "content".equals(source.getScheme()),
                LauncherI18n.tr("android.store.source"));
        return stage(builtin, () -> source == null ? context.getAssets().open("mods/packages/" + builtin + ".p4mod")
                : context.getContentResolver().openInputStream(source), source == null ? BUILTIN : IMPORTED);
    }

    private interface Input { InputStream open() throws IOException; }

    private int stagingBudget(boolean collection) throws IOException {
        // Migration and safe launch seed built-ins independently of pending UI requests.
        if (!db.has("generation")) return MAX_ARCHIVE;
        long available = collection?OfflineCollection.BYTES:MAX_BATCH_BYTES;
        int count = 0;
        for (Path path : awaitingConfirmation) if (library.equals(path.getParent())) {
            regular(path);
            available -= Files.size(path);
            ++count;
        }
        require(count < (collection?OfflineCollection.COUNT:MAX_BATCH) && available > 0, LauncherI18n.tr("android.store.fewer"));
        return (int) Math.min(MAX_ARCHIVE, available);
    }

    private Preview stage(String builtin, Input sourceFile, String source) throws IOException, JSONException {
        return stage(builtin,sourceFile,source,false);
    }

    private Preview stage(String builtin, Input sourceFile, String source, boolean collection) throws IOException,JSONException {
        int limit = stagingBudget(collection);
        Path staged = Files.createTempFile(library, "stage-", ".p4mod");
        boolean keep = false;
        try {
            String hash;
            try (InputStream input = sourceFile.open()) {
                require(input != null, LauncherI18n.tr("android.store.file"));
                hash = copy(input, staged, limit);
            }
            JSONObject manifest = verify(staged, builtin, hash);
            String id = manifest.getString("id");
            if (builtin != null) {
                JSONObject entry = index.get(id);
                require(hash.equals(entry.getString("sha256")) && Files.size(staged) == entry.getLong("size")
                        && entry.getString("version").equals(manifest.getString("version")), LauncherI18n.trf("android.store.catalog", id));
            }
            JSONObject row = receipt(manifest, source, Files.size(staged));
            JSONObject origin=manifest.optJSONObject("origin");
            String credit=origin==null?id:origin.optString("name")+" · "+origin.optString("author")+" "+
                origin.optString("version")+" → VK "+manifest.getString("version");
            Preview preview = new Preview(row, index.get(id), keys.getString(id), staged, db.optString("generation"),
                    blocks(hash),collection,credit);
            awaitingConfirmation.add(staged);
            keep = true;
            return preview;
        } finally {
            if (!keep) discard(staged);
        }
    }

    private void putBlob(Path staged, String sha) throws IOException {
        Path target = blob(sha);
        JSONObject inspected = checkedArchives.get(staged);
        require(inspected != null && sha.equals(inspected.optString("digest")), LauncherI18n.tr("android.store.unchecked"));
        require(!Files.isSymbolicLink(target), LauncherI18n.tr("android.store.package_path"));
        publish(staged, target);
        checkedArchives.remove(staged);
        checkedArchives.put(target, inspected);
    }

    private JSONObject bundled(String id) throws IOException, JSONException {
        Preview candidate = prepare(id, null);
        try {
            JSONObject signed = verify(candidate.staged, id, candidate.sha256);
            putBlob(candidate.staged, candidate.sha256);
            return receipt(signed, BUILTIN, candidate.size);
        } finally { cancel(candidate); }
    }

    // Legacy active.json remains untouched until the new repository has
    // committed. Trust comes only from the new APK, never from an old sidecar.
    private void migrate(JSONObject catalog) throws IOException, JSONException {
        Path old = root.resolve("active.json");
        JSONObject legacy = Files.notExists(old, NOFOLLOW) ? null : readJson(old);
        String legacyId = legacy == null ? null : id(legacy.getString("package"));
        if (legacy != null)
            require(index.containsKey(legacyId) && !system(legacyId) && legacy.get("enabled") instanceof Boolean
                    && (legacy.length() == 4 || legacy.length() == 2 && !legacy.getBoolean("enabled")),
                    LauncherI18n.tr("android.store.legacy"));
        JSONArray enabled = new JSONArray();
        // Only a fresh isolated playtest APK may carry an explicit install plan.
        // Ordinary catalogs, older profiles and imported files cannot opt in.
        Set<String> preset = new LinkedHashSet<>();
        if (legacy == null && catalog.has("isolatedTestSigner") && catalog.has("trialProfile")) {
            JSONArray plan = catalog.getJSONArray("trialProfile");
            for (int i = 0; i < plan.length(); ++i) {
                String name = plan.getString(i);
                require(index.containsKey(name) && !system(name) && preset.add(name), LauncherI18n.tr("android.store.trial_profile"));
                newlyEnabled.add(name);
            }
        }
        for (String id : index.keySet()) {
            // A catalog is not consent, even if older assets marked samples as defaults.
            boolean selected = id.equals(base) || preset.contains(id);
            if (id.equals(legacyId)) {
                if (legacy.length() == 2) continue; // an explicit uninstall
                selected = legacy.getBoolean("enabled");
                String hash = digest(legacy.getString("sha256"));
                require(("library/" + hash + ".p4mod").equals(legacy.get("file")), LauncherI18n.tr("android.store.legacy_path"));
                rows.put(id, legacyRow(id, hash));
            } else if (selected) rows.put(id, bundled(id));
            if (!id.equals(base) && selected) enabled.put(id);
        }
        db.put("profile", new JSONObject().put("base", base).put("enabled", enabled));
        commit(true);
    }

    private JSONObject legacyRow(String id, String sha) throws IOException, JSONException {
        Path file = blob(sha);
        JSONObject signed = verify(file, id, sha);
        JSONObject hint = new JSONObject();
        try { hint = readJson(library.resolve(sha + ".json")); }
        catch (IOException | JSONException ignored) { }
        String origin = hint.optString("source");
        if (!BUILTIN.equals(origin) && !IMPORTED.equals(origin)) origin = UNKNOWN;
        JSONObject result = receipt(signed, origin, Files.size(file));
        String backup = hint.optString("previous");
        if (!backup.isEmpty() && !backup.equals(sha)) {
            try {
                Path archive = blob(backup);
                JSONObject prior = verify(archive, id, backup);
                result.put("previous", receipt(prior, UNKNOWN, Files.size(archive)));
            } catch (IOException | JSONException ignored) {
                // A broken optional backup cannot authorize a revision.
            }
        }
        return result;
    }

    private Item readItem(String id, JSONObject row, boolean enabled) throws IOException, JSONException {
        require(id.equals(row.getString("id")), LauncherI18n.tr("android.store.name"));
        String hash = row.getString("sha256");
        Path file = pendingArchives.containsKey(id) ? pendingArchives.get(id) : blob(hash);
        JSONObject manifest = null;
        AndroidStreamStore content = null;
        String error = null;
        try {
            JSONObject checked = verify(file, id, hash);
            require(row.getLong("size") == Files.size(file)
                    && row.getString("version").equals(checked.getString("version")), LauncherI18n.tr("android.store.content"));
            manifest = checked;
            content = blocks(hash);
            content.check(root, deepCheck || newlyEnabled.contains(id));
        } catch (IOException failure) {
            error = LauncherI18n.trf("android.store.verify", failure.getMessage());
        }
        return new Item(row, index.get(id), keys.getString(id), enabled, manifest, error, content);
    }

    private Map<String, Item> items(JSONObject profile, boolean selectedOnly) throws IOException, JSONException {
        Set<String> selection = enabled(profile);
        Map<String, Item> result = new LinkedHashMap<>();
        require(rows.length() <= 512, LauncherI18n.tr("android.store.max"));
        for (String id : names(rows)) {
            if (selectedOnly && !selection.contains(id)) continue;
            result.put(id, readItem(id, rows.getJSONObject(id), selection.contains(id)));
        }
        return result;
    }

    private State status() throws IOException, JSONException {
        return new State(this, items(db.getJSONObject("profile"), false));
    }

    private boolean stageRevision(JSONObject next, Path staged) throws IOException, JSONException {
        String id = next.getString("id");
        revised.add(id);
        String hash = next.getString("sha256");
        boolean selected = enabled(db.getJSONObject("profile")).contains(id);
        if (rows.has(id)) {
            JSONObject old = rows.getJSONObject(id);
            JSONObject previous = old.optJSONObject("previous");
            if (!hash.equals(old.getString("sha256")) && readItem(id, old, selected).verified) {
                previous = new JSONObject(old.toString());
                previous.remove("previous");
            }
            if (previous != null && !hash.equals(previous.getString("sha256"))) next.put("previous", previous);
        }
        // Resolve against the staged image before touching any installed or
        // backup file, even when repairing the same digest as a damaged blob.
        if (staged != null) pendingArchives.put(id, staged);
        rows.put(id, next);
        return selected;
    }

    private State commitRevisions(boolean replan) throws IOException, JSONException {
        try { return commit(replan); }
        catch (AndroidPlan.Conflict conflict) {
            // A profile alone cannot reproduce an uncommitted package swap.
            throw new IOException(LauncherI18n.trf("android.store.deactivate", conflict.getMessage()), conflict);
        }
    }

    private State changeProfile(JSONObject proposed) throws IOException, JSONException {
        JSONObject current = db.getJSONObject("profile");
        boolean hadPrevious = db.has("previousProfile");
        Object previous = hadPrevious ? db.get("previousProfile") : null;
        newlyEnabled.addAll(enabled(proposed));
        newlyEnabled.removeAll(enabled(current));
        if (!current.toString().equals(proposed.toString())) db.put("previousProfile", current);
        db.put("profile", proposed);
        try {
            return commit(true);
        } catch (AndroidPlan.Conflict conflict) {
            // No publication has happened. Restore the in-memory committed view,
            // then reuse only this locked transaction's verified archive cache.
            db.put("profile", current);
            if (hadPrevious) db.put("previousProfile", previous);
            else db.remove("previousProfile");
            newlyEnabled.clear();
            try { conflict.observed = status(); }
            catch (IOException | JSONException ignored) { conflict.observed = null; }
            throw conflict;
        }
    }

    private static JSONObject resolve(Map<String, Item> packages, JSONObject profile) throws IOException {
        long total = 0;
        for (Item item : packages.values()) if (item.enabled) {
            require(item.verified, item.id + "：" + item.diagnostic);
            total += item.size;
            require(total <= (256L << 20), LauncherI18n.tr("android.store.memory"));
        }
        return AndroidPlan.resolve(packages, profile);
    }

    private State commit(boolean replan) throws IOException, JSONException {
        JSONObject profile = db.getJSONObject("profile");
        Map<String, Item> packages = items(profile, false);
        Set<String> checkedParts=new HashSet<>();
        for(String id:revised) {
            if(checkedParts.contains(id)) continue;
            JSONObject work=rows.getJSONObject(id).optJSONObject("work");
            if(work==null) continue;
            Set<String> parts=group(id);
            require(revised.containsAll(parts),LauncherI18n.tr("android.store.group"));
            for(String other:names(rows)) {
                JSONObject old=rows.getJSONObject(other).optJSONObject("work");
                require(parts.contains(other) || old==null || !old.getString("id").equals(work.getString("id")),
                        LauncherI18n.tr("android.store.split"));
            }
            AndroidPlan.workFamilies(work,packages);
            checkedParts.addAll(parts);
        }
        if (replan) {
            JSONObject lock = resolve(packages, profile);
            JSONObject resources = lock.getJSONObject("resources"), paths = new JSONObject();
            // New resource namespaces must reach the same validators as on PC.
            // Include each selected archive once, not a list of known prefixes.
            for (String key : names(resources)) {
                String id = resources.getString(key);
                if (!paths.has(id)) {
                    Path file = pendingArchives.containsKey(id) ? pendingArchives.get(id) : blob(packages.get(id).sha256);
                    paths.put(id, file.toString());
                }
            }
            if (paths.length() != 0 || lock.getJSONObject("providers").has("battle.framework"))
                AndroidPlan.mount(root.toFile(), paths, keys, lock);
            db.put("lock", lock);
        }
        // Pin bundled signers across APK upgrades just like imported authors.
        for (String id : names(rows)) if (index.containsKey(id))
            db.getJSONObject("authors").put(id, keys.getString(id));
        db.put("generation", UUID.randomUUID().toString());
        State result = new State(this, packages);
        publishRevisions();
        reclaimUnused();
        return result;
    }

    // Content addresses are immutable. The previous repository remains
    // readable throughout. A private copy preserves any damaged old file
    // during a repair until every candidate and the single manifest commit.
    private void publishRevisions() throws IOException, JSONException {
        long required=1L<<20;
        for(Map.Entry<String,Path> entry:pendingArchives.entrySet()){
            Path target=blob(rows.getJSONObject(entry.getKey()).getString("sha256"));
            if(!Files.notExists(target,NOFOLLOW)){regular(target);required=Math.addExact(required,Files.size(target));}
        }
        require(root.toFile().getUsableSpace()>=required,LauncherI18n.tr("android.store.space"));
        Map<Path, Path> undo = new LinkedHashMap<>();
        try {
            for (Map.Entry<String, Path> e : pendingArchives.entrySet()) {
                String hash = rows.getJSONObject(e.getKey()).getString("sha256");
                Path file = blob(hash);
                Path prior = null;
                if (!Files.notExists(file, NOFOLLOW)) {
                    regular(file);
                    prior = Files.copy(file, library.resolve("stage-" + UUID.randomUUID() + ".p4mod"), NOFOLLOW);
                }
                undo.put(file, prior);
                putBlob(e.getValue(), hash);
            }
            writeJson(repository, db);
        } catch (IOException | JSONException | RuntimeException failure) {
            for (Map.Entry<Path, Path> change : undo.entrySet()) {
                try {
                    if (change.getValue() == null) Files.deleteIfExists(change.getKey());
                    else publish(change.getValue(), change.getKey());
                } catch (IOException | RuntimeException recovery) { failure.addSuppressed(recovery); }
            }
            throw failure;
        } finally {
            for (Path prior : undo.values()) if (prior != null) discard(prior);
        }
    }

    private void launch(boolean safe) throws IOException, JSONException {
        JSONObject profile;
        if (safe) {
            profile = new JSONObject().put("base", base).put("enabled", new JSONArray());
            String hash = index.get(base).getString("sha256");
            Path path = blob(hash);
            try {
                rows.put(base, receipt(verify(path, base, hash), BUILTIN, Files.size(path)));
            } catch (IOException failure) {
                rows.put(base, bundled(base));
            }
        } else profile = db.getJSONObject("profile");
        Map<String, Item> selected = items(profile, true);
        JSONObject lock = resolve(selected, profile);
        if (!safe) require(equal(lock, db.getJSONObject("lock")), LauncherI18n.tr("android.store.lock"));
        // Reserve no disk, but refuse before touching the previous generation
        // unless the worst-case no-hardlink copy can fit. A later I/O error
        // still leaves the old generation intact.
        long copyBudget=1L<<20;
        for(Item item:selected.values())copyBudget=Math.addExact(copyBudget,item.size);
        require(root.toFile().getUsableSpace()>=copyBudget,LauncherI18n.tr("android.store.safe"));
        Path pending = Files.createTempDirectory(root, "stage-");
        try {
            Path links = directory(pending, "library");
            JSONObject trust = new JSONObject();
            for (Item item : selected.values()) {
                // Content-addressed blobs are only replaced atomically, never
                // modified in place. Fall back to a verified private copy when
                // filesystem or SELinux does not permit hard links.
                snapshotArchive(blob(item.sha256),links.resolve(item.id + ".p4mod"));
                trust.put(item.id, item.key);
            }
            writeJson(pending.resolve("trust.json"), trust);
            writeJson(pending.resolve("profile.json"), profile);
            writeJson(pending.resolve("lock.json"), lock);
            writeJson(pending.resolve("profile.lock"), lock);
            AndroidPlan.check(pending.toFile());
            if(!safe)try {wardrobeSnapshot(pending);}
            catch(IOException | JSONException | RuntimeException problem) {
                // Invalid/missing authorization never prevents the original game.
                dropGeneration(pending.resolve("wardrobe"));
                android.util.Log.w("PAL4Wardrobe",LauncherI18n.tr("android.store.fallback"),problem);
            }
            activate(pending, root.resolve(safe ? "safe" : "live"));
        } finally {
            try { dropGeneration(pending); } catch (IOException ignored) { }
        }
    }

    private static boolean equal(Object left, Object right) throws JSONException {
        if (left instanceof JSONObject && right instanceof JSONObject) {
            JSONObject a = (JSONObject) left, b = (JSONObject) right;
            if (a.length() != b.length()) return false;
            for (String key : names(a)) if (!b.has(key) || !equal(a.get(key), b.get(key))) return false;
            return true;
        }
        if (left instanceof JSONArray && right instanceof JSONArray) {
            JSONArray a = (JSONArray) left, b = (JSONArray) right;
            if (a.length() != b.length()) return false;
            for (int i = 0; i < a.length(); i++) if (!equal(a.get(i), b.get(i))) return false;
            return true;
        }
        return left.equals(right);
    }

    private void reclaimUnused() {
        Set<String> keep = new HashSet<>();
        for (String id : names(rows)) {
            JSONObject row = rows.optJSONObject(id);
            keep.add(row.optString("sha256"));
            JSONObject backup = row.optJSONObject("previous");
            if (backup != null) keep.add(backup.optString("sha256"));
        }
        try (DirectoryStream<Path> files = Files.newDirectoryStream(library)) {
            for (Path file : files) {
                String name = file.getFileName().toString();
                if (name.matches("[0-9a-f]{64}\\.p4mod") && !keep.contains(name.substring(0, 64))
                        && Files.isRegularFile(file, NOFOLLOW)) discard(file);
            }
        } catch (IOException | java.nio.file.DirectoryIteratorException | SecurityException ignored) {
            // The manifest is committed. Superseded blobs are inert until GC.
        }
    }
}
