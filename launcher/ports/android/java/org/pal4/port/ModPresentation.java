package org.pal4.port;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import org.json.JSONArray;
import org.json.JSONObject;

import java.io.InputStream;
import java.io.File;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.List;
import java.util.Map;
import java.util.LinkedHashMap;
import java.util.Locale;

/** Worker-owned observations. Never use the catalog or last run to authorize a launch. */
final class ModPresentation {
    private final Map<String,Bitmap> previews = new LinkedHashMap<>();
    private final Map<String,Bitmap> owners = new LinkedHashMap<>();
    ModPresentation(Context context) {
        // Legacy catalog previews are data only and never authorize a launch.
        try (InputStream in=context.getAssets().open("mods/index.json")) {
            java.io.ByteArrayOutputStream bytes=new java.io.ByteArrayOutputStream();byte[] buffer=new byte[8192];int n;
            while((n=in.read(buffer))!=-1){if(bytes.size()+n>1024*1024)throw new java.io.IOException("catalog limit");bytes.write(buffer,0,n);}
            JSONObject index=new JSONObject(new String(bytes.toByteArray(),java.nio.charset.StandardCharsets.UTF_8));
            JSONArray cards=index.optJSONArray("trials");
            for(int i=0;cards!=null && i<Math.min(cards.length(),256);i++){
                JSONObject card=cards.getJSONObject(i);String name=card.optString("preview","");
                if(!name.matches("[A-Za-z0-9_-]{1,96}\\.png"))continue;
                Bitmap image=previews.get(name);
                if(image==null){image=readBitmap(context,name);if(image!=null)previews.put(name,image);}
                if(image!=null)owners.putIfAbsent(card.optString("owner",""),image);
            }
        } catch(Exception ignored) { /* optional artwork */ }
    }
    Bitmap preview(String name) {return previews.get(name);}
    Bitmap ownerPreview(String owner) {return owners.get(owner);}
    private static Bitmap readBitmap(Context context,String filename) {
        try (InputStream in=context.getAssets().open("mods/"+filename)) {
            BitmapFactory.Options options=new BitmapFactory.Options();options.inSampleSize=1;
            return BitmapFactory.decodeStream(in,null,options);
        } catch(Exception ignored) {return null;}
    }

    static String volume(long size) {
        if (size <= 0) return LauncherI18n.tr("android.index.unknown");
        if (size < 1024) return size+" B";
        if (size < 1048576) return String.format(Locale.ROOT,"%.1f KB",size/1024d);
        return String.format(Locale.ROOT,"%.1f MB", size / 1048576d);
    }

    static final class Session {
        final String status, time;
        final List<String> models = new ArrayList<>();
        final Map<String,String> packages = new LinkedHashMap<>(), owners = new LinkedHashMap<>();
        final String lockSha256;
        Session(JSONObject event) {
            status = event.optString("status");
            lockSha256 = event.optString("lockSha256");
            JSONObject loaded = event.optJSONObject("packages");
            if (loaded != null) for (java.util.Iterator<String> it=loaded.keys(); it.hasNext();) {
                String id=it.next();
                JSONObject entry = loaded.optJSONObject(id);
                if (entry != null) packages.put(id, entry.optString("digest"));
            }
            JSONObject source = event.optJSONObject("dffOwners");
            if (source != null) for (java.util.Iterator<String> it=source.keys(); it.hasNext();) {
                String path=it.next();
                owners.put(path,source.optString(path));
            }
            long ms = event.optLong("timeMs");
            time = ms <= 0 ? "" : new SimpleDateFormat("MM-dd HH:mm", Locale.CHINA).format(new Date(ms));
            JSONArray paths = event.optJSONArray("dff");
            for (int i = 0; paths != null && i < Math.min(paths.length(), 64); ++i) {
                String key = paths.optString(i);
                if (key.startsWith("actors/palactor/") && key.endsWith(".dff"))
                    models.add(key.substring("actors/palactor/".length()));
            }
        }

        static Session read(File folder) {
            Path path = new File(folder,"last-session.json").toPath();
            try {
                if (Files.isRegularFile(path, LinkOption.NOFOLLOW_LINKS) && Files.size(path) <= 65536) {
                    JSONObject data = new JSONObject(new String(Files.readAllBytes(path),
                        java.nio.charset.StandardCharsets.UTF_8));
                    if (data.optInt("schema") == 1) return new Session(data);
                }
            } catch (Exception ignored) { /* The receipt is optional. */ }
            return new Session(new JSONObject());
        }

        String summary() {
            switch (status) {
                case "skipped": return LauncherI18n.tr("android.index.skipped");
                case "disabled": return LauncherI18n.tr("android.mod.disabled");
                case "error": return LauncherI18n.tr("android.index.failed");
                case "mounted": return models.isEmpty() ? LauncherI18n.tr("android.index.mounted") : LauncherI18n.tr("android.index.read");
                default: return LauncherI18n.tr("android.sheet.no_log");
            }
        }
    }
}
