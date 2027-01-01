package org.pal4.port;

import java.io.BufferedOutputStream;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.file.Files;
import java.nio.file.Path;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.text.Normalizer;
import java.util.HashSet;
import java.util.Locale;
import java.util.Set;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** Only receives native document plans, not a manifest or an external path. */
final class ModDocuments {
    private ModDocuments() {}

    static void write(Path archive, JSONArray files, Path output) throws IOException, JSONException {
        MessageDigest hash;
        try { hash = MessageDigest.getInstance("SHA-256"); }
        catch (NoSuchAlgorithmException impossible) { throw new AssertionError(impossible); }
        byte[] buffer = new byte[65536];
        Set<String> names = new HashSet<>();
        try (RandomAccessFile source = new RandomAccessFile(archive.toFile(),"r");
             ZipOutputStream zip = new ZipOutputStream(new BufferedOutputStream(Files.newOutputStream(output)))) {
            for (int i=0; i<files.length(); i++) {
                JSONObject file = files.getJSONObject(i);
                String name = file.getString("path");
                if (!names.add(Normalizer.normalize(name, Normalizer.Form.NFC).toUpperCase(Locale.ROOT)))
                    throw new IOException("资料包存在同名文档。");
                source.seek(file.getLong("offset"));
                zip.putNextEntry(new ZipEntry(name));
                int remaining = file.getInt("size");
                while (remaining > 0) {
                    int count = Math.min(remaining,buffer.length);
                    source.readFully(buffer,0,count);
                    hash.update(buffer,0,count);
                    zip.write(buffer,0,count);
                    remaining -= count;
                }
                StringBuilder digest = new StringBuilder(64);
                for (byte b:hash.digest()) digest.append(Integer.toHexString((b & 255) | 256).substring(1));
                if (!file.getString("sha256").equals(digest.toString()))
                    throw new IOException("导出中资料内容发生变化。");
                zip.closeEntry();
            }
        }
    }
}
