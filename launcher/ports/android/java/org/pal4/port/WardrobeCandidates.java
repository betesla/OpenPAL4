package org.pal4.port;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.Set;
import java.util.UUID;
import static org.pal4.port.AndroidModFiles.*;

/** Resource grants are separate from the current outfit. A saved choice may
 * only reference exact grants previously made by the player. No package code
 * is loaded here. All calls run under the manager's installation lock. */
final class WardrobeCandidates {
    private WardrobeCandidates() {}

    interface Source {
        // null = uninstalled, superseded or no longer trusted
        Path verified(JSONObject item) throws IOException, JSONException;
    }

    private static String identity(JSONObject item) throws JSONException {
        return item.getString("package") + ":" + item.getString("actor");
    }

    static JSONObject remember(JSONObject old, JSONArray next, JSONObject item)
            throws JSONException, IOException {
        JSONArray stored = old.optJSONArray("candidates"), approved = new JSONArray();
        if (stored != null) for (int i = 0; i < stored.length(); i++) {
            JSONObject previous = stored.getJSONObject(i);
            if (!identity(previous).equals(identity(item))) approved.put(previous);
        }
        String actor = item.getString("actor"), stem = "actors/palactor/" + actor + "/";
        JSONArray keys = item.getJSONArray("keys"), appearance = new JSONArray();
        for (int i = 0; i < keys.length(); i++) {
            String key = keys.getString(i);
            if (key.equals(stem + actor + ".dff") || key.endsWith(".png") || key.endsWith(".dds"))
                appearance.put(key);
        }
        if (appearance.length() > 0) {
            JSONObject row = new JSONObject(item.toString());
            row.remove("part");
            approved.put(row.put("keys", appearance));
        }
        require(approved.length() <= 256, "衣柜最多授权 256 套。");
        return new JSONObject().put("schema",1).put("items",next).put("candidates",approved)
                .put("authorization", UUID.randomUUID().toString().replace("-",""));
    }

    static void publish(Path wardrobe, JSONObject saved, Source source) throws IOException, JSONException {
        JSONArray approved = saved.optJSONArray("candidates");
        Path marker = wardrobe.resolve("candidates.json");
        if (approved == null || approved.length() == 0) {
            Files.deleteIfExists(marker);
            return;
        }
        require(approved.length() <= 256, "衣柜候选过多。");
        String rev = UUID.randomUUID().toString().replace("-","");
        Path base = directory(directory(wardrobe, "candidate-revisions"), rev);
        Path library = directory(base, "library");
        JSONObject trust = new JSONObject();
        JSONArray catalog = new JSONArray();
        Set<String> rows = new HashSet<>();
        for (int n = 0; n < approved.length(); n++) {
            JSONObject item = approved.getJSONObject(n);
            Path file = source.verified(item);
            if (file == null) continue;
            String owner = id(item.getString("package"));
            require(rows.add(identity(item)), "衣柜候选重复。");
            if (!trust.has(owner)) {
                snapshotArchive(file, library.resolve(owner + ".p4mod"));
                trust.put(owner, item.getString("signer"));
            }
            catalog.put(item);
        }
        if (catalog.length() == 0) { Files.deleteIfExists(marker); return; }
        writeJson(base.resolve("trust.json"), trust);
        writeJson(base.resolve("catalog.json"), new JSONObject().put("schema",1).put("candidates",catalog));
        writeJson(marker,new JSONObject().put("schema",1).put("revision",rev)
                .put("authorization",saved.getString("authorization")));
    }

    private static boolean covers(JSONObject item, JSONObject choice) throws JSONException {
        for (String field : new String[]{"package","digest","signer","actor"})
            if (!item.getString(field).equals(choice.getString(field))) return false;
        if (!item.optString("part","body").equals(choice.getString("part"))) return false;
        JSONArray keys = item.getJSONArray("keys");
        for (int i = 0; i < keys.length(); i++)
            if (keys.getString(i).equals(choice.getString("resource"))) return true;
        return false;
    }

    // A repeated body key is allowed only for distinct component slots.
    // Candidate approval still covers the exact original part and key; the
    // runtime rechecks every slot against the active signed controller.
    static boolean rememberKey(Set<String> used, String key, String actor, String slot) {
        if (!slot.isEmpty() && !slot.matches("[A-Za-z0-9_-]{1,64}")) return false;
        if (!key.equals("actors/palactor/"+actor+"/"+actor+".dff")) return used.add(key);
        if (slot.isEmpty()) return !used.contains(key+":layer") && used.add(key);
        if (used.contains(key)) return false;
        used.add(key+":layer");
        return used.add(key+":layer:"+slot);
    }

    // Import only an explicit Save/Restore acknowledgement. A crash or closing
    // a preview must not turn a transient active.json into a permanent choice.
    static JSONObject confirmed(Path wardrobe, JSONObject saved) throws JSONException, IOException {
        Path ack = wardrobe.resolve("confirmed.json"), marker = wardrobe.resolve("candidates.json");
        if (!saved.has("authorization") || !Files.isRegularFile(ack, NOFOLLOW)
                || !Files.isRegularFile(marker, NOFOLLOW)) return saved;
        JSONObject selection = readJson(ack), catalog = readJson(marker);
        if (selection.getInt("schema") != 1 || catalog.getInt("schema") != 1
                || !saved.getString("authorization").equals(catalog.optString("authorization"))
                || !catalog.getString("revision").equals(selection.optString("candidates"))) return saved;
        require(selection.has("revision"), "衣柜选择缺少版本。");
        JSONArray next = new JSONArray();
        if (!selection.isNull("revision")) {
            String rev = selection.getString("revision");
            require(rev.matches("[a-f0-9]{32}"), "衣柜版本无效。");
            Path revision = wardrobe.resolve("revisions").resolve(rev);
            require(Files.isDirectory(revision.getParent(), NOFOLLOW) && Files.isDirectory(revision, NOFOLLOW),
                    "衣柜预览版本不可用。");
            JSONObject snapshot = readJson(revision.resolve("grant.json"));
            JSONArray choices = snapshot.getJSONArray("selections");
            require(snapshot.getInt("schema")==1 && (choices.length()>0 || snapshot.getJSONArray("grants").length()==0) && choices.length()<=4096,
                    "衣柜选择数量无效。");
            Map<String,JSONObject> rows = new LinkedHashMap<>();
            Set<String> unique = new HashSet<>();
            for (int i=0; i<choices.length(); i++) {
                JSONObject choice = choices.getJSONObject(i);
                boolean permitted = false;
                for (String group : new String[]{"candidates","items"}) {
                    JSONArray previous = saved.getJSONArray(group);
                    for (int j=0; j<previous.length(); j++)
                        if (covers(previous.getJSONObject(j), choice)) { permitted=true; break; }
                    if (permitted) break;
                }
                String key = choice.getString("resource");
                String slot = choice.optString("layer","");
                require(permitted && rememberKey(unique,key,choice.getString("actor"),slot),"衣柜选择超出已授权范围。");
                String group = identity(choice)+":"+choice.getString("part");
                JSONObject row = rows.get(group);
                if (row == null) {
                    row = new JSONObject().put("keys",new JSONArray());
                    for (String field : new String[]{"package","digest","signer","actor","part"})
                        row.put(field,choice.getString(field));
                    if (!slot.isEmpty()) row.put("layer",slot);
                    rows.put(group,row);next.put(row);
                }
                require(slot.equals(row.optString("layer","")),"衣柜层选择不一致。");
                row.getJSONArray("keys").put(key);
            }
            require(next.length()<=256,"衣柜组合数量无效。");
        }
        return new JSONObject(saved.toString()).put("items",next);
    }
}
