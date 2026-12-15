package org.pal4.port;

import android.content.Context;
import android.provider.Settings;
import java.security.MessageDigest;
import java.util.UUID;
import java.nio.ByteBuffer;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import javax.net.ssl.HttpsURLConnection;
import org.json.JSONObject;

final class GameFeedbackUpload {
    private GameFeedbackUpload() {}
    static String deviceId(Context context) {
        try {
            String raw = Settings.Secure.getString(context.getContentResolver(), Settings.Secure.ANDROID_ID);
            if (raw == null || raw.isEmpty() || raw.equals("9774d56d682e549c")) return "";
            MessageDigest sha = MessageDigest.getInstance("SHA-256");
            sha.update("PAL4-game-feedback-v1\0".getBytes(StandardCharsets.UTF_8));
            byte[] digest = sha.digest(raw.getBytes(StandardCharsets.UTF_8));
            digest[6] = (byte)((digest[6] & 0x0f) | 0x40);
            digest[8] = (byte)((digest[8] & 0x3f) | 0x80);
            ByteBuffer b = ByteBuffer.wrap(digest);
            return new UUID(b.getLong(), b.getLong()).toString();
        } catch (Exception error) { return ""; }
    }
    // Called synchronously by a native worker, never the Android UI thread.
    static String upload(byte[] body) {
        if (body == null || body.length == 0 || body.length > 8 * 1024 * 1024) return "E:Report exceeds size limit";
        HttpsURLConnection connection = null;
        try {
            connection = (HttpsURLConnection) new URL("https://pal4.pal4funs.top/v1/game-feedback").openConnection();
            connection.setRequestMethod("POST");
            connection.setRequestProperty("Content-Type", "application/json");
            connection.setRequestProperty("Accept", "application/json");
            connection.setConnectTimeout(10000); connection.setReadTimeout(20000);
            connection.setInstanceFollowRedirects(false); connection.setDoOutput(true);
            connection.setFixedLengthStreamingMode(body.length);
            try (OutputStream output = connection.getOutputStream()) { output.write(body); }
            int status = connection.getResponseCode();
            if (status != 200 && status != 201) return "E:Report server HTTP " + status;
            ByteArrayOutputStream receipt = new ByteArrayOutputStream();
            try (InputStream input = connection.getInputStream()) {
                byte[] buffer = new byte[1024];
                int count;
                while ((count = input.read(buffer)) != -1) {
                    if (receipt.size() + count > 4096) return "E:Server receipt too large";
                    receipt.write(buffer, 0, count);
                }
            }
            String id = new JSONObject(new String(receipt.toByteArray(), StandardCharsets.UTF_8)).optString("reportId", "");
            if (!id.matches("[A-Za-z0-9_-]{1,128}")) return "E:Invalid server receipt";
            return "O:" + id;
        } catch (Exception error) {
            return "E:HTTPS request failed";
        } finally {
            if (connection != null) connection.disconnect();
        }
    }
}
