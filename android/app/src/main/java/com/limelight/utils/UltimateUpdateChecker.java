package com.limelight.utils;

import android.content.Context;
import android.os.Build;
import android.os.SystemClock;

import com.limelight.UpdateApkProvider;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.BufferedInputStream;
import java.io.BufferedOutputStream;
import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.Locale;

/** Checks GitHub Releases for newer Android builds of Luar Play and downloads the verified APK. */
public class UltimateUpdateChecker {
    public static final String RELEASES_API_URL =
            "https://api.github.com/repos/VIGIAMap/moonlight-ultimate/releases?per_page=50";
    public static final String RELEASES_WEB_URL =
            "https://github.com/VIGIAMap/moonlight-ultimate/releases";

    private static final String ANDROID_TAG_PREFIX = "android-";
    private static final String ULTIMATE_MARKER = "ultimate.";
    private static final String PREFERRED_APK_NAME = UpdateApkProvider.APK_FILENAME;
    private static final int TIMEOUT_MS = 5000;
    private static final int DOWNLOAD_TIMEOUT_MS = 15000;
    private static final int MAX_REDIRECTS = 5;
    private static final long MAX_APK_BYTES = 150L * 1024L * 1024L;
    private static final long PROGRESS_THROTTLE_MS = 100L;

    public static final class UpdateInfo {
        public final String tagName;
        public final String htmlUrl;
        public final String releaseName;
        public final boolean updateAvailable;
        public final String apkDownloadUrl;
        public final long apkSizeBytes;
        public final String expectedSha256;

        public UpdateInfo(String tagName, String htmlUrl, String releaseName, boolean updateAvailable) {
            this(tagName, htmlUrl, releaseName, updateAvailable, "", 0L, "");
        }

        public UpdateInfo(String tagName, String htmlUrl, String releaseName, boolean updateAvailable,
                          String apkDownloadUrl, long apkSizeBytes, String expectedSha256) {
            this.tagName = tagName;
            this.htmlUrl = htmlUrl;
            this.releaseName = releaseName;
            this.updateAvailable = updateAvailable;
            this.apkDownloadUrl = apkDownloadUrl == null ? "" : apkDownloadUrl;
            this.apkSizeBytes = Math.max(0L, apkSizeBytes);
            this.expectedSha256 = expectedSha256 == null ? "" : expectedSha256;
        }
    }

    public interface Callback {
        void onResult(UpdateInfo info);
        void onError(String message);
    }

    public interface DownloadCallback {
        void onProgress(long downloadedBytes, long totalBytes);
        void onCompleted(File apkFile);
        void onError(String message);
    }

    public static final class DownloadHandle {
        volatile boolean cancelled = false;

        public void cancel() {
            cancelled = true;
        }
    }

    /** Extracts the integer after "ultimate." (e.g. "android-12.2-ultimate.16" -> 16). */
    public static int extractUltimateBuildNumber(String versionOrTag) {
        if (versionOrTag == null) {
            return -1;
        }
        String lower = versionOrTag.trim().toLowerCase(Locale.ROOT);
        int idx = lower.indexOf(ULTIMATE_MARKER);
        if (idx < 0) {
            return -1;
        }
        int start = idx + ULTIMATE_MARKER.length();
        int end = start;
        while (end < lower.length() && Character.isDigit(lower.charAt(end))) {
            end++;
        }
        if (end == start) {
            return -1;
        }
        try {
            return Integer.parseInt(lower.substring(start, end));
        } catch (NumberFormatException e) {
            return -1;
        }
    }

    /** Returns true only when candidateTag is an android-* tag with a higher ultimate build number. */
    public static boolean isNewerAndroidRelease(String currentVersionName, String candidateTag) {
        if (candidateTag == null) {
            return false;
        }
        String normalizedTag = candidateTag.trim().toLowerCase(Locale.ROOT);
        if (!normalizedTag.startsWith(ANDROID_TAG_PREFIX)) {
            return false;
        }
        int currentBuild = extractUltimateBuildNumber(currentVersionName);
        int candidateBuild = extractUltimateBuildNumber(normalizedTag);
        if (candidateBuild < 0) {
            return false;
        }
        return candidateBuild > currentBuild;
    }

    /** Allows only HTTPS URLs pointing to GitHub release hosts. */
    public static boolean isAllowedDownloadUrl(String urlStr) {
        if (urlStr == null) {
            return false;
        }
        try {
            URL url = new URL(urlStr.trim());
            if (!"https".equalsIgnoreCase(url.getProtocol())) {
                return false;
            }
            String host = url.getHost();
            if (host == null || host.isEmpty()) {
                return false;
            }
            String lowerHost = host.toLowerCase(Locale.ROOT);
            return lowerHost.equals("github.com")
                    || lowerHost.endsWith(".github.com")
                    || lowerHost.equals("objects.githubusercontent.com")
                    || lowerHost.equals("release-assets.githubusercontent.com")
                    || lowerHost.endsWith(".githubusercontent.com");
        } catch (Exception e) {
            return false;
        }
    }

    /** Parses "sha256:<64-hex>" or "<64-hex>" into lowercase 64-char hex, or "" if invalid. */
    public static String parseSha256Digest(String digest) {
        if (digest == null) {
            return "";
        }
        String trimmed = digest.trim().toLowerCase(Locale.ROOT);
        if (trimmed.startsWith("sha256:")) {
            trimmed = trimmed.substring("sha256:".length()).trim();
        }
        if (trimmed.length() != 64) {
            return "";
        }
        for (int i = 0; i < 64; i++) {
            char c = trimmed.charAt(i);
            boolean isHex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
            if (!isHex) {
                return "";
            }
        }
        return trimmed;
    }

    public static void checkLatestAndroidRelease(final String currentVersionName, final Callback callback) {
        if (callback == null) {
            return;
        }
        new Thread(new Runnable() {
            @Override
            public void run() {
                HttpURLConnection conn = null;
                try {
                    URL url = new URL(RELEASES_API_URL);
                    conn = (HttpURLConnection) url.openConnection();
                    conn.setRequestMethod("GET");
                    conn.setConnectTimeout(TIMEOUT_MS);
                    conn.setReadTimeout(TIMEOUT_MS);
                    conn.setRequestProperty("Accept", "application/vnd.github+json");
                    conn.setRequestProperty("User-Agent", "LuarPlay-Android");

                    int code = conn.getResponseCode();
                    if (code < 200 || code >= 300) {
                        callback.onError("HTTP " + code);
                        return;
                    }

                    StringBuilder sb = new StringBuilder();
                    try (BufferedReader reader = new BufferedReader(
                            new InputStreamReader(conn.getInputStream(), StandardCharsets.UTF_8))) {
                        String line;
                        while ((line = reader.readLine()) != null) {
                            sb.append(line);
                        }
                    }

                    JSONArray releases = new JSONArray(sb.toString());
                    for (int i = 0; i < releases.length(); i++) {
                        JSONObject rel = releases.optJSONObject(i);
                        if (rel == null) {
                            continue;
                        }
                        String tag = rel.optString("tag_name", "");
                        if (rel.optBoolean("draft", false)) {
                            continue;
                        }
                        if (tag.toLowerCase(Locale.ROOT).startsWith(ANDROID_TAG_PREFIX)) {
                            String htmlUrl = rel.optString("html_url", RELEASES_WEB_URL);
                            if (htmlUrl == null || htmlUrl.trim().isEmpty() || !isAllowedDownloadUrl(htmlUrl)) {
                                htmlUrl = RELEASES_WEB_URL;
                            }
                            String name = rel.optString("name", tag);
                            boolean newer = isNewerAndroidRelease(currentVersionName, tag);

                            JSONObject chosenAsset = selectApkAsset(rel.optJSONArray("assets"));
                            String apkUrl = "";
                            long apkSize = 0L;
                            String sha256 = "";
                            if (chosenAsset != null) {
                                String candidateUrl = chosenAsset.optString("browser_download_url", "");
                                if (isAllowedDownloadUrl(candidateUrl)) {
                                    apkUrl = candidateUrl;
                                    apkSize = chosenAsset.optLong("size", 0L);
                                    sha256 = parseSha256Digest(chosenAsset.optString("digest", ""));
                                }
                            }

                            callback.onResult(new UpdateInfo(tag, htmlUrl, name, newer, apkUrl, apkSize, sha256));
                            return;
                        }
                    }

                    callback.onResult(new UpdateInfo("", RELEASES_WEB_URL, "", false));
                } catch (Exception e) {
                    callback.onError(e.getMessage() == null ? e.getClass().getSimpleName() : e.getMessage());
                } finally {
                    if (conn != null) {
                        conn.disconnect();
                    }
                }
            }
        }).start();
    }

    private static JSONObject selectApkAsset(JSONArray assets) {
        if (assets == null) {
            return null;
        }
        JSONObject fallbackApk = null;
        for (int i = 0; i < assets.length(); i++) {
            JSONObject asset = assets.optJSONObject(i);
            if (asset == null) {
                continue;
            }
            String name = asset.optString("name", "");
            if (PREFERRED_APK_NAME.equalsIgnoreCase(name)) {
                return asset;
            }
            if (fallbackApk == null && name.toLowerCase(Locale.ROOT).endsWith(".apk")) {
                fallbackApk = asset;
            }
        }
        return fallbackApk;
    }

    public static DownloadHandle downloadApk(final Context context,
                                             final UpdateInfo info,
                                             final DownloadCallback callback) {
        final DownloadHandle handle = new DownloadHandle();
        if (context == null || info == null || callback == null) {
            return handle;
        }
        final Context appContext = context.getApplicationContext();
        new Thread(new Runnable() {
            @Override
            public void run() {
                if (!isAllowedDownloadUrl(info.apkDownloadUrl)) {
                    callback.onError("Invalid download URL");
                    return;
                }

                File updatesDir = UpdateApkProvider.getUpdatesDir(appContext);
                if (!updatesDir.exists() && !updatesDir.mkdirs()) {
                    callback.onError("Could not create updates directory");
                    return;
                }
                File tempFile = new File(updatesDir, UpdateApkProvider.APK_FILENAME + ".tmp");
                File destFile = UpdateApkProvider.getApkFile(appContext);

                HttpURLConnection conn = null;
                try {
                    conn = openValidatedHttpsConnection(info.apkDownloadUrl);
                    int code = conn.getResponseCode();
                    if (code < 200 || code >= 300) {
                        callback.onError("HTTP " + code);
                        return;
                    }

                    long contentLength = (Build.VERSION.SDK_INT >= Build.VERSION_CODES.N)
                            ? conn.getContentLengthLong()
                            : conn.getContentLength();
                    long totalBytes = contentLength > 0 ? contentLength : info.apkSizeBytes;
                    if (totalBytes > MAX_APK_BYTES) {
                        callback.onError("APK exceeds maximum allowed size");
                        return;
                    }

                    MessageDigest sha256Digest = MessageDigest.getInstance("SHA-256");
                    byte[] buffer = new byte[16 * 1024];
                    long downloaded = 0L;
                    long lastProgressTime = 0L;

                    try (InputStream in = new BufferedInputStream(conn.getInputStream());
                         BufferedOutputStream out = new BufferedOutputStream(new FileOutputStream(tempFile))) {
                        int read;
                        while ((read = in.read(buffer)) != -1) {
                            if (handle.cancelled) {
                                tempFile.delete();
                                return;
                            }
                            downloaded += read;
                            if (downloaded > MAX_APK_BYTES) {
                                tempFile.delete();
                                callback.onError("APK exceeds maximum allowed size");
                                return;
                            }
                            out.write(buffer, 0, read);
                            sha256Digest.update(buffer, 0, read);

                            long now = SystemClock.elapsedRealtime();
                            if (now - lastProgressTime >= PROGRESS_THROTTLE_MS || (totalBytes > 0 && downloaded == totalBytes)) {
                                lastProgressTime = now;
                                callback.onProgress(downloaded, totalBytes);
                            }
                        }
                        out.flush();
                    }

                    if (handle.cancelled) {
                        tempFile.delete();
                        return;
                    }

                    if (!hasZipMagicHeader(tempFile)) {
                        tempFile.delete();
                        callback.onError("Downloaded file is not a valid APK");
                        return;
                    }

                    if (!info.expectedSha256.isEmpty()) {
                        String actualSha256 = toHex(sha256Digest.digest());
                        if (!info.expectedSha256.equals(actualSha256)) {
                            tempFile.delete();
                            callback.onError("SHA-256 mismatch");
                            return;
                        }
                    }

                    if (destFile.exists() && !destFile.delete()) {
                        tempFile.delete();
                        callback.onError("Could not replace previous APK");
                        return;
                    }
                    if (!tempFile.renameTo(destFile)) {
                        tempFile.delete();
                        callback.onError("Could not finalize APK file");
                        return;
                    }

                    callback.onProgress(downloaded, totalBytes > 0 ? totalBytes : downloaded);
                    callback.onCompleted(destFile);
                } catch (Exception e) {
                    tempFile.delete();
                    if (!handle.cancelled) {
                        callback.onError(e.getMessage() == null ? e.getClass().getSimpleName() : e.getMessage());
                    }
                } finally {
                    if (conn != null) {
                        conn.disconnect();
                    }
                }
            }
        }).start();
        return handle;
    }

    private static HttpURLConnection openValidatedHttpsConnection(String initialUrl) throws Exception {
        String currentUrl = initialUrl;
        for (int redirectCount = 0; redirectCount <= MAX_REDIRECTS; redirectCount++) {
            if (!isAllowedDownloadUrl(currentUrl)) {
                throw new SecurityException("Blocked redirect URL");
            }
            HttpURLConnection conn = (HttpURLConnection) new URL(currentUrl).openConnection();
            conn.setInstanceFollowRedirects(false);
            conn.setRequestMethod("GET");
            conn.setConnectTimeout(DOWNLOAD_TIMEOUT_MS);
            conn.setReadTimeout(DOWNLOAD_TIMEOUT_MS);
            conn.setRequestProperty("User-Agent", "LuarPlay-Android");
            conn.setRequestProperty("Accept", "application/octet-stream");

            int code = conn.getResponseCode();
            if (code == HttpURLConnection.HTTP_MOVED_PERM
                    || code == HttpURLConnection.HTTP_MOVED_TEMP
                    || code == HttpURLConnection.HTTP_SEE_OTHER
                    || code == 307
                    || code == 308) {
                String location = conn.getHeaderField("Location");
                conn.disconnect();
                if (location == null || location.trim().isEmpty()) {
                    throw new IllegalStateException("Redirect without Location header");
                }
                currentUrl = new URL(new URL(currentUrl), location).toString();
                continue;
            }
            return conn;
        }
        throw new IllegalStateException("Too many redirects");
    }

    private static boolean hasZipMagicHeader(File file) {
        if (file == null || file.length() < 4) {
            return false;
        }
        byte[] header = new byte[4];
        try (FileInputStream fis = new FileInputStream(file)) {
            int n = fis.read(header);
            return n == 4
                    && header[0] == 0x50
                    && header[1] == 0x4B
                    && header[2] == 0x03
                    && header[3] == 0x04;
        } catch (Exception e) {
            return false;
        }
    }

    private static String toHex(byte[] bytes) {
        char[] hexChars = "0123456789abcdef".toCharArray();
        char[] out = new char[bytes.length * 2];
        for (int i = 0; i < bytes.length; i++) {
            int v = bytes[i] & 0xFF;
            out[i * 2] = hexChars[v >>> 4];
            out[i * 2 + 1] = hexChars[v & 0x0F];
        }
        return new String(out);
    }
}
