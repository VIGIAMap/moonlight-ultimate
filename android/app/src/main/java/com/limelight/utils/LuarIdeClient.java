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
import java.util.Locale;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;

/**
 * Protocol v2 HTTP client for the Desktop Experimental IDE & Window Companion
 * (TCP port 47996). Uses HMAC-SHA256 challenge-response authentication, cached
 * expiring sessions, per-request anti-replay nonces, automatic re-auth on 401,
 * and controlled fallback to legacy v1 when connecting to Desktop .19.
 */
public final class LuarIdeClient {
    public static final int IDE_COMPANION_PORT = 47996;
    private static final int CONNECT_TIMEOUT_MS = 2500;
    private static final int READ_TIMEOUT_MS = 3500;

    private static final class CachedSession {
        final String sessionId;
        final String sessionSecret;
        final long expiresAtMs;
        final int protocolVersion;

        CachedSession(String sessionId, String sessionSecret, long expiresAtMs, int protocolVersion) {
            this.sessionId = sessionId;
            this.sessionSecret = sessionSecret;
            this.expiresAtMs = expiresAtMs;
            this.protocolVersion = protocolVersion;
        }
    }

    private static final Map<String, CachedSession> SESSION_CACHE = new ConcurrentHashMap<>();

    public static final class IdeEntry {
        public final String id;
        public final String name;
        public final String family;
        public final boolean running;

        public IdeEntry(String id, String name, String family, boolean running) {
            this.id = id;
            this.name = name;
            this.family = family;
            this.running = running;
        }
    }

    public static final class WindowEntry {
        public final String hwnd;
        public final String title;
        public final String process;
        public final String category;
        public final String ideId;
        public final boolean minimized;
        public final boolean focused;
        public final int monitor;

        public WindowEntry(String hwnd, String title, String process, String category,
                           String ideId, boolean minimized, boolean focused, int monitor) {
            this.hwnd = hwnd;
            this.title = title;
            this.process = process;
            this.category = category;
            this.ideId = ideId;
            this.minimized = minimized;
            this.focused = focused;
            this.monitor = monitor;
        }
    }

    public static final class StatusResult {
        public final boolean ok;
        public final boolean authError;
        public final String errorCode;
        public final int protocolVersion;
        public final boolean upgradeRecommended;
        public final String errorMessage;
        public final List<IdeEntry> ides;
        public final List<WindowEntry> windows;

        public StatusResult(boolean ok, boolean authError, String errorCode,
                            int protocolVersion, boolean upgradeRecommended,
                            String errorMessage, List<IdeEntry> ides, List<WindowEntry> windows) {
            this.ok = ok;
            this.authError = authError;
            this.errorCode = errorCode;
            this.protocolVersion = protocolVersion;
            this.upgradeRecommended = upgradeRecommended;
            this.errorMessage = errorMessage;
            this.ides = ides;
            this.windows = windows;
        }
    }

    public static final class ActionResult {
        public final boolean ok;
        public final boolean authError;
        public final String errorCode;
        public final String action;
        public final String errorMessage;

        public ActionResult(boolean ok, boolean authError, String errorCode,
                            String action, String errorMessage) {
            this.ok = ok;
            this.authError = authError;
            this.errorCode = errorCode;
            this.action = action;
            this.errorMessage = errorMessage;
        }
    }

    public interface StatusCallback {
        void onComplete(StatusResult result);
    }

    public interface ActionCallback {
        void onComplete(ActionResult result);
    }

    private static final class RawResponse {
        final int code;
        final String body;

        RawResponse(int code, String body) {
            this.code = code;
            this.body = body == null ? "" : body;
        }
    }

    private static final class AuthOutcome {
        final boolean ok;
        final boolean authError;
        final boolean serverIsLegacyV1;
        final String errorCode;
        final String errorMessage;
        final CachedSession session;

        AuthOutcome(boolean ok, boolean authError, boolean serverIsLegacyV1,
                    String errorCode, String errorMessage, CachedSession session) {
            this.ok = ok;
            this.authError = authError;
            this.serverIsLegacyV1 = serverIsLegacyV1;
            this.errorCode = errorCode;
            this.errorMessage = errorMessage;
            this.session = session;
        }
    }

    private LuarIdeClient() {
    }

    public static void clearSessions() {
        SESSION_CACHE.clear();
    }

    public static void clearSessionForHost(String hostAddress) {
        if (hostAddress != null) {
            SESSION_CACHE.remove(hostAddress.trim());
        }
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

    private static RawResponse executeRaw(String hostAddress, String method, String path,
                                          Map<String, String> headers, byte[] body) throws IOException {
        HttpURLConnection conn = null;
        try {
            URL url = new URL(buildBaseUrl(hostAddress) + path);
            conn = (HttpURLConnection) url.openConnection();
            conn.setRequestMethod(method);
            conn.setConnectTimeout(CONNECT_TIMEOUT_MS);
            conn.setReadTimeout(READ_TIMEOUT_MS);
            conn.setUseCaches(false);
            conn.setRequestProperty("Accept", "application/json");
            if (headers != null) {
                for (Map.Entry<String, String> e : headers.entrySet()) {
                    conn.setRequestProperty(e.getKey(), e.getValue());
                }
            }
            if (body != null && body.length > 0) {
                conn.setDoOutput(true);
                conn.setRequestProperty("Content-Type", "application/json");
                conn.setFixedLengthStreamingMode(body.length);
                try (OutputStream out = conn.getOutputStream()) {
                    out.write(body);
                }
            }
            int code = conn.getResponseCode();
            InputStream stream = code >= 400 ? conn.getErrorStream() : conn.getInputStream();
            String respBody = readStream(stream);
            return new RawResponse(code, respBody);
        } finally {
            if (conn != null) {
                conn.disconnect();
            }
        }
    }

    private static AuthOutcome authenticateV2(String hostAddress, String pin) throws IOException {
        RawResponse chResp = executeRaw(hostAddress, "GET", "/challenge", null, null);
        if (chResp.code == 404) {
            // Older Desktop v6.2.0-ultimate.19 does not expose /challenge -> fallback to v1
            return new AuthOutcome(false, false, true, "", "", null);
        }
        if (chResp.code == 403 || chResp.code == 429) {
            String errCode = LuarIdeProtocol.parseErrorCode(chResp.body);
            return new AuthOutcome(false, chResp.code == 429 || "invalid_pin".equals(errCode),
                    false, errCode, "HTTP " + chResp.code, null);
        }
        if (chResp.code < 200 || chResp.code >= 300) {
            return new AuthOutcome(false, false, false,
                    LuarIdeProtocol.parseErrorCode(chResp.body), "HTTP " + chResp.code, null);
        }

        try {
            JSONObject chJson = new JSONObject(chResp.body);
            String challengeId = chJson.optString("challengeId");
            String nonce = chJson.optString("nonce");
            String proof = LuarIdeProtocol.computeChallengeProofHex(pin, challengeId, nonce);

            JSONObject authReq = new JSONObject();
            authReq.put("challengeId", challengeId);
            authReq.put("proof", proof);
            byte[] reqBytes = authReq.toString().getBytes(StandardCharsets.UTF_8);

            RawResponse authResp = executeRaw(hostAddress, "POST", "/auth", null, reqBytes);
            if (authResp.code == 403 || authResp.code == 429) {
                String errCode = LuarIdeProtocol.parseErrorCode(authResp.body);
                return new AuthOutcome(false, true, false, errCode, "HTTP " + authResp.code, null);
            }
            if (authResp.code < 200 || authResp.code >= 300) {
                return new AuthOutcome(false, false, false,
                        LuarIdeProtocol.parseErrorCode(authResp.body), "HTTP " + authResp.code, null);
            }

            JSONObject sessionJson = new JSONObject(authResp.body);
            String sessionId = sessionJson.optString("sessionId");
            String sessionSecret = sessionJson.optString("sessionSecret");
            long expiresInSec = sessionJson.optLong("expiresIn", 1800L);
            if (sessionId.isEmpty() || sessionSecret.isEmpty()) {
                return new AuthOutcome(false, true, false, "invalid_session", "Missing session", null);
            }
            CachedSession cached = new CachedSession(
                    sessionId, sessionSecret,
                    System.currentTimeMillis() + (expiresInSec * 1000L),
                    LuarIdeProtocol.PROTOCOL_VERSION);
            SESSION_CACHE.put(hostAddress.trim(), cached);
            return new AuthOutcome(true, false, false, "", "", cached);
        } catch (JSONException e) {
            return new AuthOutcome(false, false, false, "invalid_json", e.getMessage(), null);
        }
    }

    private static RawResponse executeAuthenticated(String hostAddress, String pin,
                                                    String method, String path, byte[] body)
            throws IOException {
        String key = hostAddress.trim();
        CachedSession session = SESSION_CACHE.get(key);
        long nowMs = System.currentTimeMillis();

        if (session == null || !LuarIdeProtocol.isSessionStillUsable(session.expiresAtMs, nowMs)) {
            SESSION_CACHE.remove(key);
            AuthOutcome auth = authenticateV2(hostAddress, pin);
            if (auth.serverIsLegacyV1) {
                Map<String, String> v1Headers = new ConcurrentHashMap<>();
                v1Headers.put("X-Luar-Ide-Pin", pin == null ? "" : pin);
                return executeRaw(hostAddress, method, path, v1Headers, body);
            }
            if (!auth.ok || auth.session == null) {
                int code = "locked_out".equals(auth.errorCode) ? 429
                        : ("network_not_allowed".equals(auth.errorCode) ? 403
                        : (auth.authError ? 403 : 502));
                String syntheticBody = auth.errorCode.isEmpty()
                        ? "{\"ok\":false}"
                        : "{\"ok\":false,\"error\":\"" + auth.errorCode + "\"}";
                return new RawResponse(code, syntheticBody);
            }
            session = auth.session;
        }

        // First signed v2 attempt
        RawResponse resp = sendSignedV2(hostAddress, session, method, path, body);
        if (resp.code == 401) {
            // Session expired / clock skewed / rotated PIN: transparently re-auth once and retry.
            SESSION_CACHE.remove(key);
            AuthOutcome retryAuth = authenticateV2(hostAddress, pin);
            if (retryAuth.ok && retryAuth.session != null) {
                resp = sendSignedV2(hostAddress, retryAuth.session, method, path, body);
            } else if (!retryAuth.errorCode.isEmpty()) {
                int code = "locked_out".equals(retryAuth.errorCode) ? 429 : 403;
                return new RawResponse(code, "{\"ok\":false,\"error\":\"" + retryAuth.errorCode + "\"}");
            }
        }
        return resp;
    }

    private static RawResponse sendSignedV2(String hostAddress, CachedSession session,
                                            String method, String path, byte[] body)
            throws IOException {
        String ts = String.valueOf(System.currentTimeMillis() / 1000L);
        String nonce = LuarIdeProtocol.generateNonceHex();
        String sig = LuarIdeProtocol.computeRequestSignatureHex(
                session.sessionSecret, method, path, ts, nonce, body);
        Map<String, String> headers = new ConcurrentHashMap<>();
        headers.put("X-Luar-Ide-Protocol", String.valueOf(LuarIdeProtocol.PROTOCOL_VERSION));
        headers.put("X-Luar-Ide-Session", session.sessionId);
        headers.put("X-Luar-Ide-Timestamp", ts);
        headers.put("X-Luar-Ide-Nonce", nonce);
        headers.put("X-Luar-Ide-Signature", sig);
        return executeRaw(hostAddress, method, path, headers, body);
    }

    public static void fetchStatus(final Activity activity, final String hostAddress,
                                   final String pin, final StatusCallback callback) {
        if (activity == null || callback == null) {
            return;
        }
        new Thread(new Runnable() {
            @Override
            public void run() {
                StatusResult result;
                try {
                    RawResponse resp = executeAuthenticated(hostAddress, pin, "GET", "/status", null);
                    String errCode = LuarIdeProtocol.parseErrorCode(resp.body);
                    if (resp.code == 401 || resp.code == 403 || resp.code == 426 || resp.code == 429) {
                        boolean isAuth = resp.code == 401 || resp.code == 429
                                || "invalid_pin".equals(errCode)
                                || "invalid_signature".equals(errCode)
                                || "invalid_challenge".equals(errCode)
                                || "challenge_expired".equals(errCode);
                        result = new StatusResult(false, isAuth, errCode, 0, false,
                                "HTTP " + resp.code,
                                new ArrayList<IdeEntry>(), new ArrayList<WindowEntry>());
                    } else if (resp.code < 200 || resp.code >= 300) {
                        result = new StatusResult(false, false, errCode, 0, false,
                                "HTTP " + resp.code,
                                new ArrayList<IdeEntry>(), new ArrayList<WindowEntry>());
                    } else {
                        JSONObject root = new JSONObject(resp.body);
                        int protocol = root.optInt("protocol", 1);
                        boolean upgradeRec = root.optBoolean("upgradeRecommended", false);
                        List<IdeEntry> ides = new ArrayList<>();
                        JSONArray ideArr = root.optJSONArray("ides");
                        if (ideArr != null) {
                            for (int i = 0; i < ideArr.length(); i++) {
                                JSONObject obj = ideArr.optJSONObject(i);
                                if (obj != null) {
                                    ides.add(new IdeEntry(
                                            obj.optString("id"),
                                            obj.optString("name"),
                                            obj.optString("family", ""),
                                            obj.optBoolean("running", false)));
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
                                            obj.optString("category"),
                                            obj.optString("ideId", ""),
                                            obj.optBoolean("minimized", false),
                                            obj.optBoolean("focused", false),
                                            obj.optInt("monitor", 1)));
                                }
                            }
                        }
                        result = new StatusResult(true, false, "", protocol, upgradeRec, "", ides, windows);
                    }
                } catch (IOException | JSONException | RuntimeException e) {
                    result = new StatusResult(false, false, "network_error", 0, false,
                            e.getMessage() == null ? "" : e.getMessage(),
                            new ArrayList<IdeEntry>(), new ArrayList<WindowEntry>());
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
                ActionResult result;
                try {
                    byte[] bodyBytes = jsonBody.getBytes(StandardCharsets.UTF_8);
                    RawResponse resp = executeAuthenticated(hostAddress, pin, "POST", path, bodyBytes);
                    String errCode = LuarIdeProtocol.parseErrorCode(resp.body);
                    if (resp.code >= 200 && resp.code < 300) {
                        JSONObject root = resp.body.isEmpty() ? new JSONObject() : new JSONObject(resp.body);
                        result = new ActionResult(true, false, "", root.optString("action", ""), "");
                    } else {
                        boolean isAuth = resp.code == 401 || resp.code == 429
                                || "invalid_pin".equals(errCode)
                                || "invalid_signature".equals(errCode);
                        result = new ActionResult(false, isAuth, errCode, "", "HTTP " + resp.code);
                    }
                } catch (IOException | JSONException | RuntimeException e) {
                    result = new ActionResult(false, false, "network_error", "",
                            e.getMessage() == null ? "" : e.getMessage());
                }
                final ActionResult finalResult = result;
                activity.runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        if (!isActivityGone(activity)) {
                            callback.onComplete(finalResult);
                        }
                    }
                });
            }
        }, "LuarIdeAction").start();
    }
}
