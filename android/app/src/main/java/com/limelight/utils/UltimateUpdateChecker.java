package com.limelight.utils;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.Locale;

/** Checks GitHub Releases for newer Android builds of Luar Play. */
public class UltimateUpdateChecker {
    public static final String RELEASES_API_URL =
            "https://api.github.com/repos/VIGIAMap/moonlight-ultimate/releases?per_page=10";
    public static final String RELEASES_WEB_URL =
            "https://github.com/VIGIAMap/moonlight-ultimate/releases";

    private static final String ANDROID_TAG_PREFIX = "android-";
    private static final String ULTIMATE_MARKER = "ultimate.";
    private static final int TIMEOUT_MS = 5000;

    public static final class UpdateInfo {
        public final String tagName;
        public final String htmlUrl;
        public final String releaseName;
        public final boolean updateAvailable;

        public UpdateInfo(String tagName, String htmlUrl, String releaseName, boolean updateAvailable) {
            this.tagName = tagName;
            this.htmlUrl = htmlUrl;
            this.releaseName = releaseName;
            this.updateAvailable = updateAvailable;
        }
    }

    public interface Callback {
        void onResult(UpdateInfo info);
        void onError(String message);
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
                        if (tag.toLowerCase(Locale.ROOT).startsWith(ANDROID_TAG_PREFIX)) {
                            String htmlUrl = rel.optString("html_url", RELEASES_WEB_URL);
                            if (htmlUrl == null || htmlUrl.trim().isEmpty()) {
                                htmlUrl = RELEASES_WEB_URL;
                            }
                            String name = rel.optString("name", tag);
                            boolean newer = isNewerAndroidRelease(currentVersionName, tag);
                            callback.onResult(new UpdateInfo(tag, htmlUrl, name, newer));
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
}
