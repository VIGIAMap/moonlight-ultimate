package com.limelight.utils;

import android.app.Activity;
import android.os.Build;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/**
 * Lightweight HTTP client for the Desktop Experimental IDE & Window Companion
 * (TCP port 47996, protected by 6-digit X-Luar-Ide-Pin header).
 */
public final class LuarIdeClient {
    public static final int IDE_COMPANION_PORT = 47996;
    private static final int CONNECT_TIMEOUT_MS = 2500;
    private static final int READ_TIMEOUT_MS = 3000;

    public static final class IdeEntry {
        public final String id;
        public final String name;

        public IdeEntry(String id, String name) {
            this.id = id;
            this.name = name;
        }
    }

    public static final class WindowEntry {
        public final String hwnd;
        public final String title;
        public final String process;
        public final String category;

        public WindowEntry(String hwnd, String title, String process, String category) {
            this.hwnd = hwnd;
            this.title = title;
            this.process = process;
            this.category = category;
        }
    }

    public static final class StatusResult {
        public final boolean ok;
        public final boolean authError;
        public final String errorMessage;
        public final List<IdeEntry> ides;
        public final List<WindowEntry> windows;

        public StatusResult(boolean ok, boolean authError, String errorMessage,
                            List<IdeEntry> ides, List<WindowEntry> windows) {
            this.ok = ok;
            this.authError = authError;
            this.errorMessage = errorMessage;
            this.ides = ides;
            this.windows = windows;
        }
    }

    public interface StatusCallback {
        void onComplete(StatusResult result);
    }

    public interface ActionCallback {
        void onComplete(boolean ok, boolean authError, String errorMessage);
    }

    private LuarIdeClient() {
    }

    private static String buildBaseUrl(String hostAddress) {
        String host = hostAddress == null ? "" : hostAddress.trim();
        if (host.contains(":") && !host.startsWith("[")) {
            host = "[" + host + "]";
        }
        return "http://" + host + ":" + IDE_COMPANION_PORT;
    }

    private static boolean isActivityGone(Activity activity) {
        if (activity == null || activity.isFinishing()) {
            return true;
        }
        return Build.VERSION.SDK_INT >= Build.VERSION_CODES.JELLY_BEAN_MR1 && activity.isDestroyed();
    }

    private static String readStream(InputStream stream) throws IOException {
        if (stream == null) {
            return "";
        }
        StringBuilder sb = new StringBuilder();
        try (BufferedReader reader = new BufferedReader(new InputStreamReader(stream, StandardCharsets.UTF_8))) {
            String line;
            while ((line = reader.readLine()) != null) {
                sb.append(line);
            }
        }
        return sb.toString();
    }

    public static void fetchStatus(final Activity activity, final String hostAddress,
                                   final String pin, final StatusCallback callback) {
        if (activity == null || callback == null) {
            return;
        }
        new Thread(new Runnable() {
            @Override
            public void run() {
                HttpURLConnection conn = null;
                StatusResult result;
                try {
                    URL url = new URL(buildBaseUrl(hostAddress) + "/status");
                    conn = (HttpURLConnection) url.openConnection();
                    conn.setRequestMethod("GET");
                    conn.setConnectTimeout(CONNECT_TIMEOUT_MS);
                    conn.setReadTimeout(READ_TIMEOUT_MS);
                    conn.setRequestProperty("X-Luar-Ide-Pin", pin == null ? "" : pin);
                    conn.setRequestProperty("Accept", "application/json");

                    int code = conn.getResponseCode();
                    if (code == 403 || code == 429) {
                        result = new StatusResult(false, true, "HTTP " + code,
                                new ArrayList<IdeEntry>(), new ArrayList<WindowEntry>());
                    } else if (code < 200 || code >= 300) {
                        result = new StatusResult(false, false, "HTTP " + code,
                                new ArrayList<IdeEntry>(), new ArrayList<WindowEntry>());
                    } else {
                        String body = readStream(conn.getInputStream());
                        JSONObject root = new JSONObject(body);
                        List<IdeEntry> ides = new ArrayList<>();
                        JSONArray ideArr = root.optJSONArray("ides");
                        if (ideArr != null) {
                            for (int i = 0; i < ideArr.length(); i++) {
                                JSONObject obj = ideArr.optJSONObject(i);
                                if (obj != null) {
                                    ides.add(new IdeEntry(obj.optString("id"), obj.optString("name")));
                                }
                            }
                        }
                        List<WindowEntry> windows = new ArrayList<>();
                        JSONArray winArr = root.optJSONArray("windows");
                        if (winArr != null) {
                            for (int i = 0; i < winArr.length(); i++) {
                                JSONObject obj = winArr.optJSONObject(i);
                                if (obj != null) {
                                    windows.add(new WindowEntry(
                                            obj.optString("hwnd"),
                                            obj.optString("title"),
                                            obj.optString("process"),
                                            obj.optString("category")));
                                }
                            }
                        }
                        result = new StatusResult(true, false, "", ides, windows);
                    }
                } catch (IOException | JSONException | RuntimeException e) {
                    result = new StatusResult(false, false, e.getMessage(),
                            new ArrayList<IdeEntry>(), new ArrayList<WindowEntry>());
                } finally {
                    if (conn != null) {
                        conn.disconnect();
                    }
                }

                final StatusResult finalResult = result;
                activity.runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        if (!isActivityGone(activity)) {
                            callback.onComplete(finalResult);
                        }
                    }
                });
            }
        }, "LuarIdeStatus").start();
    }

    public static void focusWindow(Activity activity, String hostAddress, String pin,
                                   String hwnd, ActionCallback callback) {
        JSONObject payload = new JSONObject();
        try {
            payload.put("hwnd", hwnd);
        } catch (JSONException ignored) {
        }
        sendPostAction(activity, hostAddress, pin, "/focus", payload.toString(), callback);
    }

    public static void launchIde(Activity activity, String hostAddress, String pin,
                                 String ideId, ActionCallback callback) {
        JSONObject payload = new JSONObject();
        try {
            payload.put("id", ideId);
        } catch (JSONException ignored) {
        }
        sendPostAction(activity, hostAddress, pin, "/launch", payload.toString(), callback);
    }

    private static void sendPostAction(final Activity activity, final String hostAddress,
                                       final String pin, final String path,
                                       final String jsonBody, final ActionCallback callback) {
        if (activity == null || callback == null) {
            return;
        }
        new Thread(new Runnable() {
            @Override
            public void run() {
                HttpURLConnection conn = null;
                boolean ok = false;
                boolean authError = false;
                String err = "";
                try {
                    URL url = new URL(buildBaseUrl(hostAddress) + path);
                    conn = (HttpURLConnection) url.openConnection();
                    conn.setRequestMethod("POST");
                    conn.setConnectTimeout(CONNECT_TIMEOUT_MS);
                    conn.setReadTimeout(READ_TIMEOUT_MS);
                    conn.setDoOutput(true);
                    conn.setRequestProperty("X-Luar-Ide-Pin", pin == null ? "" : pin);
                    conn.setRequestProperty("Content-Type", "application/json");
                    byte[] bytes = jsonBody.getBytes(StandardCharsets.UTF_8);
                    try (OutputStream out = conn.getOutputStream()) {
                        out.write(bytes);
                    }
                    int code = conn.getResponseCode();
                    if (code == 403 || code == 429) {
                        authError = true;
                        err = "HTTP " + code;
                    } else if (code >= 200 && code < 300) {
                        ok = true;
                    } else {
                        err = "HTTP " + code;
                    }
                } catch (IOException | RuntimeException e) {
                    err = e.getMessage();
                } finally {
                    if (conn != null) {
                        conn.disconnect();
                    }
                }
                final boolean finalOk = ok;
                final boolean finalAuth = authError;
                final String finalErr = err;
                activity.runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        if (!isActivityGone(activity)) {
                            callback.onComplete(finalOk, finalAuth, finalErr);
                        }
                    }
                });
            }
        }, "LuarIdeAction").start();
    }
}
