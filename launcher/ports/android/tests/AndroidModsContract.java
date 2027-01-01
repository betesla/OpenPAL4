package org.pal4.port;

import android.content.Context;
import android.content.ContextWrapper;
import android.net.Uri;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.nio.file.DirectoryStream;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.util.Arrays;

/** On-device contract for the MOD-enabled APK and its actual signed catalog.
 * The runner supplies a damaged SAF document and the older 1.0.0 outfit.
 * Only the sandbox may be mutated. No Activity or live player is started. */
public final class AndroidModsContract {
    private static final String BASE = "pal4.base", SWIM = "demo.swim", DUEL = "demo.duel";
    private static final String FORMATION = "combat/formation";
    private static final String TARGET = "pal4.base/physical::physical.magnitude(f32)->f32";
    private static final byte[] SENTINEL = {42, 23, 1};

    private interface Operation { void run() throws IOException; }

    private static void check(boolean ok, String reason) {
        if (!ok) throw new AssertionError(reason);
    }

    private static void reject(Operation operation) {
        try { operation.run(); }
        catch (IOException expected) { return; }
        throw new AssertionError("invalid operation was accepted");
    }

    private static void unchanged(Path file, byte[] expected) throws IOException {
        check(Arrays.equals(expected, Files.readAllBytes(file)), "unexpected write to " + file);
    }

    private static Context isolated(Context owner, Path path) {
        return new ContextWrapper(owner) {
            @Override public File getFilesDir() { return path.toFile(); }
            @Override public Context getApplicationContext() { return this; }
        };
    }

    private static void cleanup(Path directory) throws IOException {
        if (Files.isDirectory(directory, LinkOption.NOFOLLOW_LINKS)) {
            try (DirectoryStream<Path> entries = Files.newDirectoryStream(directory)) {
                for (Path child : entries) cleanup(child);
            }
        }
        Files.deleteIfExists(directory);
    }

    private static Path blob(AndroidMods.State state, String id) {
        return state.root.toPath().resolve("library").resolve(state.installed.get(id).sha256 + ".p4mod");
    }

    private static void corrupt(Path path) throws IOException {
        try (RandomAccessFile file = new RandomAccessFile(path.toFile(), "rw")) {
            file.seek(file.length() - 1);
            int last = file.readUnsignedByte();
            file.seek(file.length() - 1);
            file.writeByte(last ^ 1);
        }
    }

    private static AndroidMods.State install(Context trial, String id) throws IOException {
        AndroidMods.Preview preview = AndroidMods.preview(trial, id, null);
        check(id.equals(preview.id) && "内置".equals(preview.source), "catalog preview");
        AndroidMods.State next = AndroidMods.confirm(trial, preview);
        AndroidMods.Item installed = next.installed.get(id);
        check(installed.verified && installed.sha256.equals(preview.sha256), "catalog installation " + id);
        return next;
    }

    private static JSONObject profile(String base, String... enabled) throws Exception {
        return new JSONObject().put("base", base).put("enabled", new JSONArray(Arrays.asList(enabled)));
    }

    private static JSONObject json(Path file) throws Exception {
        return new JSONObject(new String(Files.readAllBytes(file), StandardCharsets.UTF_8));
    }

    private static void checkLaunch(Context trial, AndroidMods.State state, boolean safe, String... ids)
            throws Exception {
        AndroidMods.prepareLaunch(trial, safe); // includes actual native discovery and VM activation
        Path launch = state.root.toPath().resolve(safe ? "safe" : "live");
        JSONObject lock = json(launch.resolve("lock.json"));
        unchanged(launch.resolve("profile.lock"), Files.readAllBytes(launch.resolve("lock.json")));
        check(json(launch.resolve("profile.json")).getString("base").equals(ids[0])
                && lock.getString("base").equals(ids[0]), "wrong launch base");
        JSONObject trust = json(launch.resolve("trust.json"));
        JSONObject packages = lock.getJSONObject("packages");
        check(packages.length() == ids.length && trust.length() == ids.length, "wrong launch population");
        int count = 0;
        try (DirectoryStream<Path> files = Files.newDirectoryStream(launch.resolve("library"))) {
            for (Path ignored : files) count++;
        }
        check(count == ids.length, "unselected package leaked to launch");
        for (String id : ids) {
            AndroidMods.Item entry = state.installed.get(id);
            check(entry.key.equals(trust.getString(id)) && entry.sha256.equals(packages.getJSONObject(id).getString("digest"))
                    && Files.size(launch.resolve("library").resolve(id + ".p4mod")) == entry.size,
                    "wrong launch archive or signer: " + id);
        }
    }

    private static void legacy(Context owner, Path home, AndroidMods.State state, boolean installed) throws Exception {
        Path root = Files.createDirectories(home.resolve("mods"));
        JSONObject selection = new JSONObject().put("package", SWIM).put("enabled", false);
        if (installed) {
            Path source = blob(state, SWIM);
            Files.copy(source, Files.createDirectory(root.resolve("library")).resolve(source.getFileName()));
            selection.put("sha256", state.installed.get(SWIM).sha256).put("file", "library/" + source.getFileName());
        }
        Files.write(root.resolve("active.json"), selection.toString().getBytes(StandardCharsets.UTF_8));
        Path old = Files.createDirectories(root.resolve("play/save")).resolve("11.dat");
        Files.write(old, SENTINEL);
        AndroidMods.State migrated = AndroidMods.initialize(isolated(owner, home));
        check(migrated.installed.containsKey(SWIM) == installed && migrated.installed.get(BASE).enabled
                && migrated.installed.size() == (installed ? 2 : 1) && migrated.profile.getJSONArray("enabled").length() == 0,
                "legacy migration silently activated extensions or reset an uninstall");
        if (installed) check(!migrated.installed.get(SWIM).enabled && migrated.installed.get(SWIM).verified
                && "1.0.0".equals(migrated.installed.get(SWIM).version), "disabled legacy archive replaced");
        unchanged(old, SENTINEL);
    }

    private static void outfits(Context trial, Path sandbox, Uri damaged, Uri update) throws Exception {
        AndroidMods.State initial = AndroidMods.initialize(trial);
        check(initial.root.toPath().equals(sandbox.resolve("mods")), "not isolated");
        check(initial.installed.size() == 1 && initial.installed.get(BASE).enabled && !initial.trialReady()
                && initial.profile.getJSONArray("enabled").length() == 0
                && BASE.equals(initial.lock.getJSONObject("resources").getString(FORMATION))
                && BASE.equals(initial.lock.getJSONObject("resources").getString("presentation/services")),
                "clean install must use only official rules");
        checkLaunch(trial, initial, false, BASE);
        checkLaunch(trial, initial, true, BASE);
        for (String id : new String[]{SWIM,"demo.formation","demo.presentation"}) {
            check(!install(trial, id).installed.get(id).enabled, "sample installed as enabled: " + id);
            AndroidMods.setEnabled(trial, id, true);
        }
        initial = AndroidMods.initialize(trial);
        check(initial.installed.size() == 4 && initial.trialReady()
                && BASE.equals(initial.profile.getString("base"))
                && "demo.formation".equals(initial.lock.getJSONObject("resources").getString(FORMATION))
                && "demo.presentation".equals(initial.lock.getJSONObject("resources").getString("presentation/services")),
                "explicit showcase not preserved on restart");
        for (String id : new String[]{BASE, SWIM, "demo.formation", "demo.presentation"}) {
            AndroidMods.Item item = initial.installed.get(id);
            check(item.verified && item.enabled && item.sha256.equals(initial.catalog.get(id).sha256)
                    && item.size == Files.size(blob(initial, id)), "wrong initial package " + id);
        }
        AndroidMods.Item swim = initial.installed.get(SWIM);
        check(swim.trial && swim.version.equals("1.1.0") && swim.resources > 0
                && swim.fingerprint.matches("[0-9a-f]{64}") && !swim.canRollback, "outfit metadata");
        Path config = initial.root.toPath().resolve("repository.json");
        Path archive = blob(initial, SWIM);
        Path saves = initial.saveRoot.toPath().resolve("save");
        check(Files.size(saves.resolve("10.dat")) > 52 && Files.size(saves.resolve("11.dat")) > 52,
                "independent trial slots missing");
        Files.write(saves.resolve("11.dat"), SENTINEL);
        byte[] first = Files.readAllBytes(config);
        reject(() -> AndroidMods.uninstall(trial, SWIM));
        reject(() -> AndroidMods.trust(trial, SWIM, "0000000000000000000000000000000000000000000000000000000000000000"));
        reject(() -> AndroidMods.preview(trial, null, damaged));
        Path abandoned = Files.createTempFile(archive.getParent(), "stage-", ".p4mod");
        AndroidMods.Preview cancelled = AndroidMods.preview(trial, null, update);
        check(!Files.exists(abandoned) && SWIM.equals(cancelled.id) && "1.0.0".equals(cancelled.version)
                && cancelled.resources > 0 && "文件".equals(cancelled.source)
                && swim.fingerprint.equals(cancelled.fingerprint) && !swim.sha256.equals(cancelled.sha256),
                "unexpected SAF identity or abandoned stage");
        AndroidMods.cancel(cancelled);
        reject(() -> AndroidMods.confirm(trial, cancelled));
        AndroidMods.Preview tampered = AndroidMods.preview(trial, null, update);
        try (DirectoryStream<Path> files = Files.newDirectoryStream(archive.getParent(), "stage-*.p4mod")) {
            corrupt(files.iterator().next());
        }
        reject(() -> AndroidMods.confirm(trial, tampered));
        unchanged(config, first);
        AndroidMods.Preview stale = AndroidMods.preview(trial, null, update);
        AndroidMods.setEnabled(trial, SWIM, false);
        reject(() -> AndroidMods.confirm(trial, stale));
        AndroidMods.State old = AndroidMods.confirm(trial, AndroidMods.preview(trial, null, update));
        check(!old.installed.get(SWIM).enabled && old.installed.get(SWIM).canRollback
                && old.installed.get(SWIM).rollbackVersion.equals(swim.version), "version switch lost disabled state");
        legacy(trial, sandbox.resolve("old-disabled"), old, true);
        legacy(trial, sandbox.resolve("old-uninstalled"), old, false);
        AndroidMods.setEnabled(trial, SWIM, true);
        AndroidMods.State upgraded = AndroidMods.confirmBatch(trial, Arrays.asList(
                AndroidMods.preview(trial, SWIM, null), AndroidMods.preview(trial, DUEL, null)));
        check(upgraded.installed.containsKey(DUEL) && !upgraded.installed.get(DUEL).enabled,
                "batch update implicitly enabled a new extension");
        check(upgraded.installed.get(SWIM).enabled && upgraded.installed.get(SWIM).rollbackVersion.equals("1.0.0")
                && upgraded.lock.getJSONObject("packages").getJSONObject(SWIM).getString("digest").equals(swim.sha256),
                "enabled upgrade did not atomically update selection and lock");
        AndroidMods.State rolled = AndroidMods.rollback(trial, SWIM);
        check(rolled.trialReady() && rolled.installed.get(SWIM).version.equals("1.0.0")
                && rolled.lock.getJSONObject("packages").getJSONObject(SWIM).getString("digest").equals(cancelled.sha256),
                "enabled rollback did not update lock");
        corrupt(archive);
        byte[] good = Files.readAllBytes(config);
        reject(() -> AndroidMods.rollback(trial, SWIM));
        unchanged(config, good);
        AndroidMods.setEnabled(trial, SWIM, false);
        Path active = blob(rolled, SWIM);
        corrupt(active);
        AndroidMods.State broken = AndroidMods.status(trial);
        check(!broken.installed.get(SWIM).verified && !broken.trialReady(), "disabled damage ignored");
        reject(() -> AndroidMods.setEnabled(trial, SWIM, true));
        check(install(trial, SWIM).installed.get(SWIM).verified, "signed repair failed");
        AndroidMods.uninstall(trial, SWIM);
        check(!Files.exists(archive) && !Files.exists(active)
                && !AndroidMods.initialize(trial).installed.containsKey(SWIM), "outfit implicitly reinstalled");
        unchanged(saves.resolve("11.dat"), SENTINEL);
    }

    private static void noPreviews(Path library) throws IOException {
        try (DirectoryStream<Path> files = Files.newDirectoryStream(library, "stage-*.p4mod")) {
            check(!files.iterator().hasNext(), "batch left abandoned previews");
        }
    }

    private static void batches(Context trial, Path sandbox) throws Exception {
        final String power = "demo.power", cap = "demo.cap";
        Path root = sandbox.resolve("mods"), config = root.resolve("repository.json");
        Path library = root.resolve("library");
        AndroidMods.Preview stale = AndroidMods.preview(trial, power, null);
        AndroidMods.State trusted = AndroidMods.trust(trial, "test.author", stale.key);
        check(stale.key.equals(trusted.trustedKeys.get("test.author"))
                && stale.key.equals(trusted.trustedKeys.get(power)) && !trusted.installed.containsKey("test.author"),
                "detached author trust missing");
        byte[] before = Files.readAllBytes(config);
        String generation = json(config).getString("generation");
        AndroidMods.Preview fresh = AndroidMods.preview(trial, cap, null);
        reject(() -> AndroidMods.confirmBatch(trial, Arrays.asList(fresh, stale)));
        unchanged(config, before);
        noPreviews(library);

        AndroidMods.Preview duplicate = AndroidMods.preview(trial, power, null);
        reject(() -> AndroidMods.confirmBatch(trial, Arrays.asList(duplicate, duplicate)));
        unchanged(config, before);
        noPreviews(library);

        AndroidMods.Preview a = AndroidMods.preview(trial, power, null);
        AndroidMods.Preview b = AndroidMods.preview(trial, cap, null);
        Path first = library.resolve(a.sha256 + ".p4mod"), second = library.resolve(b.sha256 + ".p4mod");
        int changed = 0;
        try (DirectoryStream<Path> entries = Files.newDirectoryStream(library, "stage-*.p4mod")) {
            for (Path file : entries) if (cap.equals(AndroidPlan.inspect(file.toFile(),
                    new JSONObject(trusted.trustedKeys)).getString("id"))) {
                corrupt(file);
                changed++;
            }
        }
        check(changed == 1, "failed to find second staged candidate");
        reject(() -> AndroidMods.confirmBatch(trial, Arrays.asList(a, b)));
        unchanged(config, before);
        check(!Files.exists(first) && !Files.exists(second), "partial install on failed signature");
        noPreviews(library);

        // Inject an I/O failure after the first verified blob is renamed.
        Files.createDirectory(second);
        try {
            AndroidMods.Preview ioA = AndroidMods.preview(trial, power, null);
            AndroidMods.Preview ioB = AndroidMods.preview(trial, cap, null);
            reject(() -> AndroidMods.confirmBatch(trial, Arrays.asList(ioA, ioB)));
            unchanged(config, before);
            check(!Files.exists(first) && Files.isDirectory(second), "partial install after publication failure");
            noPreviews(library);
        } finally { Files.delete(second); }

        Path cache = sandbox.resolve("cached.p4mod");
        try (InputStream input = trial.getAssets().open("mods/packages/" + power + ".p4mod")) {
            Files.copy(input, cache);
        }
        AndroidMods.Preview local = AndroidMods.previewFile(trial, cache.toFile());
        Files.delete(cache); // confirmation must use the signed staging copy
        AndroidMods.State result = AndroidMods.confirmBatch(trial, Arrays.asList(local,
                AndroidMods.preview(trial, cap, null)));
        JSONObject committed = json(config);
        check(!generation.equals(committed.getString("generation"))
                && committed.getJSONObject("installed").has(power) && committed.getJSONObject("installed").has(cap)
                && result.installed.get(power).verified && result.installed.get(cap).verified
                && !result.installed.get(power).enabled && !result.installed.get(cap).enabled,
                "batch did not publish a single disabled pair");
        check(Files.isRegularFile(first) && Files.isRegularFile(second), "missing batch archives");
        noPreviews(library);
    }

    private static void conflictEdits() throws Exception {
        JSONObject profile=new JSONObject()
            .put("resources",new JSONObject().put("rig/pinned","one"))
            .put("providers",new JSONObject().put("svc.api","two"))
            .put("replacements",new JSONObject().put(TARGET,"one/f").put("one/target","two/g"))
            .put("settings",new JSONObject().put("one",new JSONObject()).put("two",new JSONObject()))
            .put("hookOrder",new JSONObject().put("one/target",new JSONObject().put("after",new JSONArray().put("two/c"))))
            .put("enabled",new JSONArray().put("one").put("two").put("extra"));
        JSONObject files=new JSONObject();
        for(String id:new String[]{"one","two"}){
            JSONObject paths=new JSONObject();
            for(String path:new String[]{"rig/a","rig/b","rig/pinned","rig/third","rig/sub/a","rig2/a"})paths.put(path,"asset");
            files.put(id,paths);
        }
        files.put("extra",new JSONObject().put("rig/third","asset"));
        files.getJSONObject("one").put("rig/unique","only");
        java.util.Set<String> owners=new java.util.HashSet<>(Arrays.asList("one","two"));
        check(AndroidPlan.resourcePeers(profile,files,"rig/a",owners).equals(
              new java.util.HashSet<>(Arrays.asList("rig/a","rig/b"))),"batch changed a different candidate set");
        profile.put("resourceFamilies",new JSONObject().put("rig/","one"));
        check(AndroidPlan.resourcePeers(profile,files,"rig/a",owners).isEmpty(),"batch overrode a family");
        JSONObject changed=AndroidPlan.reopen(profile,"providers","svc.api");
        check(!changed.has("providers") && profile.has("providers") && changed.has("replacements"),"removing a choice lost other settings");
        AndroidPlan.deselect(changed,"one");
        check(!changed.getJSONObject("settings").has("one") && changed.getJSONObject("settings").has("two")
              && changed.getJSONObject("hookOrder").length()==0 && changed.getJSONObject("replacements").length()==0,
              "stale settings or hook target after disabling a participant");
    }

    private static void combinations(Context trial, Path sandbox) throws Exception {
        conflictEdits();
        AndroidMods.State prior = install(trial, DUEL);
        check(!prior.installed.get(DUEL).enabled, "installation implicitly enabled the challenger");
        Path config = prior.root.toPath().resolve("repository.json");
        byte[] original = Files.readAllBytes(config);
        JSONObject selection = null;
        try {
            AndroidMods.setEnabled(trial, DUEL, true);
            throw new AssertionError("competing formation overlays silently won");
        } catch (AndroidPlan.Conflict conflict) {
            check(conflict.profiles.length == conflict.labels.length, "incorrect winner list");
            check(conflict.message.contains(FORMATION) && conflict.message.contains(DUEL)
                    && conflict.message.contains("demo.formation"),"dialog omitted the conflict target or a participant");
            for (JSONObject option : conflict.profiles) {
                JSONObject choices = option.optJSONObject("resources");
                if (choices != null && DUEL.equals(choices.optString(FORMATION))) selection = option;
            }
        }
        unchanged(config, original);
        check(selection != null, "missing duel decision");
        AndroidMods.State winner = AndroidMods.apply(trial, selection);
        check(winner.canRollbackProfile && winner.installed.get(DUEL).enabled
                && DUEL.equals(winner.lock.getJSONObject("resources").getString(FORMATION)), "duel not selected");
        checkLaunch(trial, winner, false, BASE, "demo.formation", "demo.presentation", DUEL);
        byte[] committed=Files.readAllBytes(config);
        try {
            AndroidMods.apply(trial, AndroidPlan.reopen(winner.profile,"resources",FORMATION));
            throw new AssertionError("choice reset silently chose a competing owner");
        } catch(AndroidPlan.Conflict again) {
            check(again.message.contains(FORMATION) && again.profiles.length>=2,"manual re-open lost alternatives");
        }
        unchanged(config,committed);
        AndroidMods.State restored = AndroidMods.rollbackProfile(trial);
        check(!restored.installed.get(DUEL).enabled
                && "demo.formation".equals(restored.lock.getJSONObject("resources").getString(FORMATION)),
                "previous formation was not restored");
        check(AndroidMods.rollbackProfile(trial).installed.get(DUEL).enabled, "second profile switch");
        reject(() -> AndroidMods.uninstall(trial, DUEL));
        AndroidMods.State disabled = AndroidMods.setEnabled(trial, DUEL, false);
        check(!disabled.profile.getJSONObject("resources").has(FORMATION)
                && "demo.formation".equals(disabled.lock.getJSONObject("resources").getString(FORMATION)),
                "disabled overlay left an invalid choice");
        AndroidMods.uninstall(trial, DUEL);
        reject(() -> AndroidMods.uninstall(trial, BASE));
        reject(() -> AndroidMods.setEnabled(trial, BASE, false));

        batches(trial, sandbox);
        JSONObject hooks = profile(BASE, "demo.power", "demo.cap");
        JSONArray handlers = new JSONArray().put("demo.power/boost").put("demo.cap/limit");
        hooks.put("hookOrder", new JSONObject().put(TARGET, new JSONObject().put("after", handlers)));
        hooks.put("settings", new JSONObject().put("demo.power", new JSONObject().put("percent", 37)));
        AndroidMods.State ordered = AndroidMods.apply(trial, hooks);
        check(ordered.lock.getJSONObject("hooks").getJSONObject(TARGET).getJSONArray("after").toString()
                .equals(handlers.toString()) && ordered.lock.getJSONObject("settings")
                .getJSONObject("demo.power").getInt("percent") == 37, "private hook order or setting lost");
        checkLaunch(trial, ordered, false, BASE, "demo.power", "demo.cap");
        byte[] valid = Files.readAllBytes(config);
        hooks.getJSONObject("settings").getJSONObject("demo.power").put("percent", 201);
        reject(() -> AndroidMods.apply(trial, hooks));
        unchanged(config, valid);
        AndroidMods.State one = AndroidMods.setEnabled(trial, "demo.power", false);
        check(!one.profile.getJSONObject("settings").has("demo.power")
                && one.lock.getJSONObject("hooks").getJSONObject(TARGET).getJSONArray("after").length() == 1,
                "disabled hook left settings or ordering constraints");

        // Break the repository without disturbing the already validated launch snapshot.
        Path cap = blob(one, "demo.cap");
        Files.delete(cap);
        Files.write(cap, SENTINEL);
        Path lastLock = one.root.toPath().resolve("live/lock.json");
        byte[] previous = Files.readAllBytes(lastLock), committed = Files.readAllBytes(config);
        reject(() -> AndroidMods.prepareLaunch(trial, false));
        checkLaunch(trial, one, true, BASE);
        unchanged(config, committed);
        unchanged(lastLock, previous);
        AndroidMods.setEnabled(trial, "demo.cap", false);
        AndroidMods.uninstall(trial, "demo.cap");
        check(!Files.exists(cap), "damaged package remained installed");

        install(trial, "lantern.isle");
        install(trial, "lantern.log");
        AndroidMods.State world = AndroidMods.apply(trial, profile("lantern.isle", "lantern.log"));
        JSONObject providers = world.lock.getJSONObject("providers");
        check("lantern.isle".equals(providers.getJSONArray("world.grid").getString(0))
                && "lantern.log".equals(providers.getJSONArray("world.journal").getString(0))
                && !world.installed.get(BASE).enabled, "independent-world service binding");
        checkLaunch(trial, world, false, "lantern.isle", "lantern.log");
        checkLaunch(trial, world, true, BASE);
        reject(() -> AndroidMods.uninstall(trial, "lantern.isle"));
        byte[] worldConfig = Files.readAllBytes(config);
        JSONObject missingGrid = profile(BASE, "lantern.log");
        reject(() -> AndroidMods.apply(trial, missingGrid));
        unchanged(config, worldConfig);
        AndroidMods.State returned = AndroidMods.rollbackProfile(trial);
        check(BASE.equals(returned.lock.getString("base")), "world switch could not be reversed");
        checkLaunch(trial, returned, false, BASE);
        check(returned.root.toPath().equals(sandbox.resolve("mods")), "launch escaped sandbox");

        // Confirm the remaining signed resource packages resolve together.
        // These assertions establish ownership and VM activation, not rendering.
        String[] overlays = {"demo.blade", "demo.market", "demo.direction", "demo.dusk"};
        String[] keys = {"economy/offer", "economy/replacement", "story/replacement", "shader/forward"};
        for (String id : overlays) install(trial, id);
        AndroidMods.State content = AndroidMods.apply(trial, profile(BASE, overlays));
        JSONObject resources = content.lock.getJSONObject("resources");
        for (int i = 0; i < overlays.length; i++)
            check(overlays[i].equals(resources.getString(keys[i])), "wrong owner for " + keys[i]);
        checkLaunch(trial, content, false, BASE, overlays[0], overlays[1], overlays[2], overlays[3]);
    }

    static void upgradeBase(Context app, Uri prior, boolean isolatedSigner) throws Exception {
        Path sandbox = Files.createTempDirectory(app.getCacheDir().toPath(), "base-upgrade-");
        try {
            Context trial = isolated(app, sandbox);
            AndroidMods.State fresh = AndroidMods.initialize(trial);
            AndroidMods.Item bundled = fresh.installed.get(BASE);
            check(bundled.manifest.getJSONObject("provides").has("pal4.rules.damage")
                    && bundled.manifest.getJSONObject("provides").has("pal4.rules.animation"), "P3 rules missing");
            String sample = "demo.presentation";
            install(trial, sample);
            AndroidMods.setEnabled(trial, sample, true);
            if (isolatedSigner) {
                Path config = sandbox.resolve("mods/repository.json");
                byte[] before = Files.readAllBytes(config);
                reject(() -> AndroidMods.preview(trial, null, prior));
                AndroidMods.cancel(AndroidMods.preview(trial, BASE, null));
                unchanged(config, before);
                checkLaunch(trial, fresh, true, BASE);
                AndroidMods.State repaired = install(trial, BASE);
                checkLaunch(trial, repaired, false, BASE, sample);
                // An APK with an isolated signer cannot take over a different
                // installation, including through the temporary safe branch.
                JSONObject repository = json(config);
                repository.getJSONObject("authors").put(BASE, "0000000000000000000000000000000000000000000000000000000000000000");
                Files.write(config, repository.toString().getBytes(StandardCharsets.UTF_8));
                byte[] conflict = Files.readAllBytes(config);
                reject(() -> AndroidMods.initialize(trial));
                reject(() -> AndroidMods.prepareLaunch(trial, true));
                unchanged(config, conflict);
                return;
            }
            // The old APK is needed to seed an old base; importing a lower
            // revision over the new one is no longer an acceptable shortcut.
            check(AndroidMods.compareRelease("1.3.0", "1.1.0") > 0, "release ordering");
            check(AndroidMods.compareRelease("1.1.0", "1.3.0") < 0, "downgrade ordering");
            check(AndroidMods.compareRelease("1.1.0", "1.1.0") == 0, "same release");
            reject(() -> AndroidMods.compareRelease("1.3.0-rc1", "1.1.0"));
            byte[] noChange=Files.readAllBytes(sandbox.resolve("mods/repository.json"));
            reject(() -> AndroidMods.confirm(trial, AndroidMods.preview(trial, null, prior)));
            unchanged(sandbox.resolve("mods/repository.json"),noChange);
            // A real old-APK -> new-APK fixture is required for upgrade/rollback.
        } finally {
            cleanup(sandbox);
        }
    }

    private static void liveProposalRejectsUnknown(Context app) throws Exception {
        Path sandbox=Files.createTempDirectory(app.getCacheDir().toPath(),"live-settings-");
        try {
            Context trial=isolated(app,sandbox);
            AndroidMods.State state=AndroidMods.initialize(trial);
            AndroidMods.prepareLaunch(trial,false);
            Path repo=sandbox.resolve("mods/repository.json"),path=sandbox.resolve("mods/live/live-settings.json");
            byte[] before=Files.readAllBytes(repo);String revision="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
            JSONObject part=new JSONObject().put("digest",state.installed.get(BASE).sha256)
                    .put("revision",revision).put("edits",new JSONObject().put("unknown",1));
            JSONObject doc=new JSONObject().put("schema",1).put("revision",revision).put("lock",state.lock)
                    .put("owners",new JSONObject().put(BASE,part));
            Files.write(path,doc.toString().getBytes(StandardCharsets.UTF_8));
            reject(()->AndroidMods.applyLiveSettings(trial,revision));
            unchanged(repo,before);check(Files.exists(path),"proposal lost after rejection");
            reject(()->AndroidMods.prepareLaunch(trial,false));
            AndroidMods.archiveLiveSettings(trial,revision);
            unchanged(repo,before);check(!Files.exists(path) && Files.exists(sandbox.resolve("mods/live-conflicts/"+revision+".json")),"proposal not archived");
            AndroidMods.prepareLaunch(trial,false);
        } finally { cleanup(sandbox); }
    }

    private static void checkOfflineCollection() throws Exception {
        java.util.Map<String,JSONObject> rows=new java.util.TreeMap<>();
        java.util.Set<String> installed=java.util.Collections.emptySet();
        for(int i=0;i<=160;i++)rows.put("test.p"+i,new JSONObject().put("size",1));
        rows.get("test.p0").put("requires",new JSONObject().put("packages",new JSONObject().put("test.p1","*")));
        java.util.Set<String> selected=java.util.Collections.singleton("test.p0");
        check(OfflineCollection.select(rows,selected,installed).size()==2,"selection did not close over required packages");
        try {
            OfflineCollection.select(rows,rows.keySet(),installed);
            throw new AssertionError("oversized selection accepted");
        }catch(IOException expected){}
        rows.get("test.p1").put("requires",new JSONObject().put("interfaces",new JSONObject().put("sample.api","*")));
        rows.get("test.p2").put("provides",new JSONObject().put("sample.api",new JSONObject()));
        rows.get("test.p3").put("provides",new JSONObject().put("sample.api",new JSONObject()));
        try {
            OfflineCollection.select(rows,selected,installed);
            throw new AssertionError("alternative provider silently chosen");
        }catch(IOException expected){}
        check(OfflineCollection.select(rows,selected,java.util.Collections.singleton("test.p2")).size()==2,
                "installed provider ignored");
        JSONObject origin=new JSONObject().put("id","test.item").put("name","Name").put("author","Author")
                .put("version","1.0.0").put("sha256","hash").put("sourceKey","creator");
        JSONObject row=new JSONObject().put("origin",origin);
        JSONObject manifest=new JSONObject(row.toString()).put("name","Name").put("author","Author").put("role","extension");
        OfflineCollection.verifyEntry(row,manifest);
        origin.put("author","forged");
        try {
            OfflineCollection.verifyEntry(row,manifest);
            throw new AssertionError("forged author");
        }catch(IOException expected){}
    }

    /** Instrumentation only: SAF grant and out-of-band public key supplied by
     * runner. No live profile, save or APK assets are overwritten. */
    public static void runOffline(Context app,Uri tree,String signer,java.util.Set<String> selection,
                                  String... enabledSets) throws Exception {
        Path sandbox=Files.createTempDirectory(app.getCacheDir().toPath(),"mod-offline-");
        java.util.List<AndroidMods.Preview> candidates=new java.util.ArrayList<>();
        try {
            Context trial=isolated(app,sandbox);
            AndroidMods.State state=AndroidMods.initialize(trial);
            String base=state.profile.getString("base");
            state=AndroidMods.apply(trial,profile(base));
            Path repository=sandbox.resolve("mods/repository.json");
            byte[] initial=Files.readAllBytes(repository);
            OfflineCollection ports=OfflineCollection.open(trial,tree);
            java.util.Set<String> names=OfflineCollection.select(ports.rows,
                    selection==null?ports.rows.keySet():selection,state.installed.keySet());
            AndroidStreamStore.Progress progress=(done,total)->{};
            reject(()->AndroidMods.previewCollection(trial,ports,names,"wrong",progress));
            unchanged(repository,initial);
            candidates.addAll(AndroidMods.previewCollection(trial,ports,names,signer,progress));
            AndroidMods.storageEstimate(trial,candidates);
            boolean external=false;
            for(AndroidMods.Preview p:candidates)if(p.blockCount>0)external=true;
            if(external)AndroidMods.importBlocks(trial,candidates,tree,progress);
            unchanged(repository,initial);
            AndroidMods.confirmBatch(trial,candidates);
            state=AndroidMods.status(trial);
            for(String name:names){
                AndroidMods.Item item=state.installed.get(name);
                check(item!=null && item.verified && !item.enabled && item.sha256.equals(ports.rows.get(name).getString("digest"))
                        && signer.equals(state.trustedKeys.get(name)),"not installed or enabled implicitly: "+name);
                OfflineCollection.verifyEntry(ports.rows.get(name),item.manifest);
            }
            for(String set:enabledSets) {
                java.util.Set<String> wanted=OfflineCollection.select(ports.rows,
                        new java.util.TreeSet<>(Arrays.asList(set.split(","))),java.util.Collections.singleton(base));
                check(names.containsAll(wanted),"activation requests missing package");
                state=AndroidMods.apply(trial,profile(base,wanted.toArray(new String[0])));
                for(String name:names)check(state.installed.get(name).enabled==wanted.contains(name),"switch mismatch: "+name);
                AndroidMods.prepareLaunch(trial,false);
            }
            state=AndroidMods.apply(trial,profile(base));
            for(String name:names)check(!state.installed.get(name).enabled,"not disabled: "+name);
        } finally {
            for(AndroidMods.Preview p:candidates)AndroidMods.cancel(p);
            cleanup(sandbox);
        }
    }

    public static void run(Context application, Uri damaged, Uri update) throws Exception {
        checkOfflineCollection();
        check(damaged != null && update != null, "two SAF documents required");
        Path sandbox = Files.createTempDirectory(application.getCacheDir().toPath(), "mod-contract-");
        try {
            Context trial = isolated(application, sandbox);
            AndroidModFeedContract.run();
            liveProposalRejectsUnknown(application);
            Path personal = Files.createDirectories(sandbox.resolve("save")).resolve("10.dat");
            Files.write(personal, SENTINEL);
            outfits(trial, sandbox, damaged, update);
            combinations(trial, sandbox);
            unchanged(personal, SENTINEL);
            unchanged(sandbox.resolve("mods/play/save/11.dat"), SENTINEL);
        } finally {
            cleanup(sandbox);
        }
    }

    /** Use the same signed inputs and complete locks exported by the Windows VK CLI.
     * Neither an on-device player profile nor a desktop-computed lock is an input
     * to the resolver; only compare the goldens after Android has activated. */
    static void parity(Context app, android.content.res.AssetManager proof) throws Exception {
        Path sandbox = Files.createTempDirectory(app.getCacheDir().toPath(), "mod-parity-");
        Context trial = isolated(app, sandbox);
        java.util.List<AndroidMods.Preview> candidates = new java.util.ArrayList<>();
        try {
            AndroidMods.State initial = AndroidMods.initialize(trial);
            for (String id : initial.catalog.keySet()) if (!initial.installed.containsKey(id))
                candidates.add(AndroidMods.preview(trial, id, null));
            AndroidMods.State installed = AndroidMods.confirmBatch(trial, candidates);
            check(installed.installed.size() == 13, "expected complete PC corpus");
            java.util.List<String> cases = new java.util.ArrayList<>(Arrays.asList("default", "choice-demo.duel", "extras", "world"));
            if (Arrays.asList(proof.list("")).contains("showcase.lock")) cases.add("showcase");
            for (String name : cases) {
                try (InputStream source = proof.open(name + ".profile.json");
                     InputStream golden = proof.open(name + ".lock")) {
                    JSONObject profile = AndroidModFiles.readJson(source);
                    AndroidMods.apply(trial, profile);
                    AndroidMods.prepareLaunch(trial, false);
                    JSONObject actual = json(sandbox.resolve("mods/live/profile.lock"));
                    JSONObject expected = AndroidModFiles.readJson(golden);
                    check(AndroidPlan.parse(actual.toString()).toString().equals(
                            AndroidPlan.parse(expected.toString()).toString()), "PC VK lock mismatch: " + name);
                    if (name.equals("extras")) check(actual.getJSONObject("packages").length() == 10,
                            "expected ten concurrent packages in the enhanced profile");
                }
            }
        } finally {
            for (AndroidMods.Preview pending : candidates) AndroidMods.cancel(pending);
            cleanup(sandbox);
        }
    }
}
