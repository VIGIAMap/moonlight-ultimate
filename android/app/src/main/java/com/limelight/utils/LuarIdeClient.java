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
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.KeyManagementException;
import java.security.NoSuchAlgorithmException;
import java.security.cert.Certificate;
import java.security.cert.CertificateException;
import java.security.cert.X509Certificate;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.atomic.AtomicReference;

import javax.net.ssl.HostnameVerifier;
import javax.net.ssl.HttpsURLConnection;
import javax.net.ssl.SSLContext;
import javax.net.ssl.SSLHandshakeException;
import javax.net.ssl.SSLPeerUnverifiedException;
import javax.net.ssl.SSLSession;
import javax.net.ssl.SSLSocketFactory;
import javax.net.ssl.TrustManager;
import javax.net.ssl.X509TrustManager;

/**
 * Protocol v2 HTTPS/TLS 1.2+ client for the Desktop Experimental IDE & Window Companion
 * (TCP port 47996).
 *
 * Security features:
 * - Mandatory TLS 1.2+ with SHA-256 certificate fingerprint pinning & authenticated TOFU.
 * - PBKDF2-HMAC-SHA256 + TLS channel-bound challenge-response authentication.
 * - Per-request HMAC-SHA256 signing with timestamp and unique anti-replay nonce.
 * - No silent downgrade to legacy v1 plaintext PIN (must be explicitly opted in and
 *   refused if protocol >= 2 was ever seen for this host).
 * - Client-side allowlist blocking public WAN IPs.
 * - Single-flight per-host auth lock preventing concurrent duplicate /auth requests.
 * - Explicit POST /logout session revocation.
 */
public final class LuarIdeClient {
    public static final int IDE_COMPANION_PORT = 47996;
    private static final int CONNECT_TIMEOUT_MS = 2500;
    private static final int READ_TIMEOUT_MS = 3500;

    public interface TrustStore {
        String getPinnedFingerprint(String hostKey);
        void setPinnedFingerprint(String hostKey, String sha256Hex);
        int getMinProtocol(String hostKey);
        void setMinProtocol(String hostKey, int minProtocol);
        boolean isLegacyV1ExplicitlyAllowed();
        boolean isExplicitFirstTrustRequired();
    }

    private static final class CachedSession {
        final String sessionId;
        final String sessionSecret;
        final long expiresAtMs;
        final int protocolVersion;
        final String certFingerprint;

        CachedSession(String sessionId, String sessionSecret, long expiresAtMs,
                      int protocolVersion, String certFingerprint) {
            this.sessionId = sessionId;
            this.sessionSecret = sessionSecret;
            this.expiresAtMs = expiresAtMs;
            this.protocolVersion = protocolVersion;
            this.certFingerprint = certFingerprint;
        }
    }

    private static final Map<String, CachedSession> SESSION_CACHE = new ConcurrentHashMap<>();
    private static final Map<String, Object> HOST_AUTH_LOCKS = new ConcurrentHashMap<>();

    public static final class IdeEntry {
        public final String id;
        public final String name;
        public final String family;
        public final String version;
        public final boolean running;
        public final int runningCount;

        public IdeEntry(String id, String name, String family, boolean running) {
            this(id, name, family, "", running, running ? 1 : 0);
        }

        public IdeEntry(String id, String name, String family, String version,
                        boolean running, int runningCount) {
            this.id = id;
            this.name = name;
            this.family = family;
            this.version = version == null ? "" : version;
            this.running = running;
            this.runningCount = runningCount;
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
        public final int scalePercent;
        public final boolean elevated;

        public WindowEntry(String hwnd, String title, String process, String category,
                           String ideId, boolean minimized, boolean focused, int monitor) {
            this(hwnd, title, process, category, ideId, minimized, focused, monitor, 100, false);
        }

        public WindowEntry(String hwnd, String title, String process, String category,
                           String ideId, boolean minimized, boolean focused, int monitor,
                           int scalePercent, boolean elevated) {
            this.hwnd = hwnd;
            this.title = title;
            this.process = process;
            this.category = category;
            this.ideId = ideId;
            this.minimized = minimized;
            this.focused = focused;
            this.monitor = monitor;
            this.scalePercent = scalePercent;
            this.elevated = elevated;
        }
    }

    public static final class StatusResult {
        public final boolean ok;
        public final boolean authError;
        public final String errorCode;
        public final int protocolVersion;
        public final boolean upgradeRecommended;
        public final int retryAfterSec;
        public final String errorMessage;
        public final List<IdeEntry> ides;
        public final List<WindowEntry> windows;
        public final String observedFingerprint;

        public StatusResult(boolean ok, boolean authError, String errorCode,
                            int protocolVersion, boolean upgradeRecommended,
                            String errorMessage, List<IdeEntry> ides, List<WindowEntry> windows) {
            this(ok, authError, errorCode, protocolVersion, upgradeRecommended, 0, errorMessage, ides, windows, "");
        }

        public StatusResult(boolean ok, boolean authError, String errorCode,
                            int protocolVersion, boolean upgradeRecommended, int retryAfterSec,
                            String errorMessage, List<IdeEntry> ides, List<WindowEntry> windows) {
            this(ok, authError, errorCode, protocolVersion, upgradeRecommended, retryAfterSec, errorMessage, ides, windows, "");
        }

        public StatusResult(boolean ok, boolean authError, String errorCode,
                            int protocolVersion, boolean upgradeRecommended, int retryAfterSec,
                            String errorMessage, List<IdeEntry> ides, List<WindowEntry> windows,
                            String observedFingerprint) {
            this.ok = ok;
            this.authError = authError;
            this.errorCode = errorCode;
            this.protocolVersion = protocolVersion;
            this.upgradeRecommended = upgradeRecommended;
            this.retryAfterSec = retryAfterSec;
            this.errorMessage = errorMessage;
            this.ides = ides;
            this.windows = windows;
            this.observedFingerprint = observedFingerprint == null ? "" : observedFingerprint;
        }
    }

    public static final class ActionResult {
        public final boolean ok;
        public final boolean authError;
        public final String errorCode;
        public final String action;
        public final int retryAfterSec;
        public final String errorMessage;
        public final List<WindowEntry> matchingWindows;
        public final String observedFingerprint;

        public ActionResult(boolean ok, boolean authError, String errorCode,
                            String action, String errorMessage) {
            this(ok, authError, errorCode, action, 0, errorMessage, new ArrayList<WindowEntry>(), "");
        }

        public ActionResult(boolean ok, boolean authError, String errorCode,
                            String action, int retryAfterSec, String errorMessage,
                            List<WindowEntry> matchingWindows) {
            this(ok, authError, errorCode, action, retryAfterSec, errorMessage, matchingWindows, "");
        }

        public ActionResult(boolean ok, boolean authError, String errorCode,
                            String action, int retryAfterSec, String errorMessage,
                            List<WindowEntry> matchingWindows, String observedFingerprint) {
            this.ok = ok;
            this.authError = authError;
            this.errorCode = errorCode;
            this.action = action;
            this.retryAfterSec = retryAfterSec;
            this.errorMessage = errorMessage;
            this.matchingWindows = matchingWindows == null ? new ArrayList<WindowEntry>() : matchingWindows;
            this.observedFingerprint = observedFingerprint == null ? "" : observedFingerprint;
        }
    }

    public static final class CertProbeResult {
        public final boolean ok;
        public final String errorCode;
        public final String fingerprintSha256;
        public final String errorMessage;

        public CertProbeResult(boolean ok, String errorCode, String fingerprintSha256, String errorMessage) {
            this.ok = ok;
            this.errorCode = errorCode == null ? "" : errorCode;
            this.fingerprintSha256 = fingerprintSha256 == null ? "" : fingerprintSha256;
            this.errorMessage = errorMessage == null ? "" : errorMessage;
        }
    }

    public interface CertProbeCallback {
        void onComplete(CertProbeResult result);
    }

    public interface StatusCallback {
        void onComplete(StatusResult result);
    }

    public interface ActionCallback {
        void onComplete(ActionResult result);
    }

    private static final class CertPinMismatchException extends IOException {
        CertPinMismatchException(String message) {
            super(message);
        }
    }

    private static final class RawResponse {
        final int code;
        final String body;
        final String peerCertFingerprint;

        RawResponse(int code, String body, String peerCertFingerprint) {
            this.code = code;
            this.body = body == null ? "" : body;
            this.peerCertFingerprint = peerCertFingerprint == null ? "" : peerCertFingerprint;
        }
    }

    private static final class AuthOutcome {
        final boolean ok;
        final boolean authError;
        final boolean serverIsLegacyV1;
        final int retryAfterSec;
        final String errorCode;
        final String errorMessage;
        final String observedFingerprint;
        final CachedSession session;

        AuthOutcome(boolean ok, boolean authError, boolean serverIsLegacyV1,
                    int retryAfterSec, String errorCode, String errorMessage, CachedSession session) {
            this(ok, authError, serverIsLegacyV1, retryAfterSec, errorCode, errorMessage, "", session);
        }

        AuthOutcome(boolean ok, boolean authError, boolean serverIsLegacyV1,
                    int retryAfterSec, String errorCode, String errorMessage,
                    String observedFingerprint, CachedSession session) {
            this.ok = ok;
            this.authError = authError;
            this.serverIsLegacyV1 = serverIsLegacyV1;
            this.retryAfterSec = retryAfterSec;
            this.errorCode = errorCode;
            this.errorMessage = errorMessage;
            this.observedFingerprint = observedFingerprint == null ? "" : observedFingerprint;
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
            String key = hostAddress.trim();
            SESSION_CACHE.remove(key);
            // Also remove any port-qualified entries for this host.
            for (String existing : new ArrayList<>(SESSION_CACHE.keySet())) {
                if (existing.equals(key) || existing.startsWith(key + ":")) {
                    SESSION_CACHE.remove(existing);
                }
            }
        }
    }

    private static Object lockForHost(String cacheKey) {
        Object existing = HOST_AUTH_LOCKS.get(cacheKey);
        if (existing != null) {
            return existing;
        }
        Object created = new Object();
        Object prev = HOST_AUTH_LOCKS.putIfAbsent(cacheKey, created);
        return prev != null ? prev : created;
    }

    private static String cacheKeyFor(String hostAddress, int port) {
        return (hostAddress == null ? "" : hostAddress.trim()) + ":" + port;
    }

    private static String buildBaseUrl(String hostAddress, int port) {
        String host = hostAddress == null ? "" : hostAddress.trim();
        if (host.contains(":") && !host.startsWith("[")) {
            host = "[" + host + "]";
        }
        return "https://" + host + ":" + port;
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

    private static SSLSocketFactory createPinnedSocketFactory(final String expectedFingerprint,
                                                              final AtomicReference<String> observedFingerprint)
            throws IOException {
        try {
            TrustManager[] tms = new TrustManager[] {
                    new X509TrustManager() {
                        @Override
                        public void checkClientTrusted(X509Certificate[] chain, String authType) {
                            throw new IllegalStateException("Client certs not used");
                        }

                        @Override
                        public void checkServerTrusted(X509Certificate[] chain, String authType)
                                throws CertificateException {
                            if (chain == null || chain.length == 0) {
                                throw new CertificateException("Empty certificate chain");
                            }
                            X509Certificate leaf = chain[0];
                            leaf.checkValidity();
                            String fp = LuarIdeProtocol.sha256FingerprintOfCert(leaf);
                            if (!LuarIdeProtocol.isValidSha256Hex(fp)) {
                                throw new CertificateException("Invalid certificate fingerprint");
                            }
                            observedFingerprint.set(fp);
                            if (expectedFingerprint != null && !expectedFingerprint.isEmpty()) {
                                if (!LuarIdeProtocol.constantTimeHexEquals(fp, expectedFingerprint)) {
                                    throw new CertificateException("Certificate pin mismatch");
                                }
                            }
                        }

                        @Override
                        public X509Certificate[] getAcceptedIssuers() {
                            return new X509Certificate[0];
                        }
                    }
            };
            SSLContext ctx = SSLContext.getInstance("TLSv1.2");
            ctx.init(null, tms, null);
            return ctx.getSocketFactory();
        } catch (NoSuchAlgorithmException | KeyManagementException e) {
            throw new IOException("TLSv1.2 initialization failed", e);
        }
    }

    private static RawResponse executeRaw(String hostAddress, int port, String method, String path,
                                          Map<String, String> headers, byte[] body,
                                          String expectedFingerprint) throws IOException {
        HttpsURLConnection conn = null;
        final AtomicReference<String> observedFp = new AtomicReference<>("");
        final String pinned = expectedFingerprint == null ? "" : expectedFingerprint.trim();
        try {
            URL url = new URL(buildBaseUrl(hostAddress, port) + path);
            conn = (HttpsURLConnection) url.openConnection();
            conn.setSSLSocketFactory(createPinnedSocketFactory(pinned, observedFp));
            conn.setHostnameVerifier(new HostnameVerifier() {
                @Override
                public boolean verify(String hostname, SSLSession session) {
                    try {
                        Certificate[] certs = session.getPeerCertificates();
                        if (certs.length == 0 || !(certs[0] instanceof X509Certificate)) {
                            return false;
                        }
                        String fp = LuarIdeProtocol.sha256FingerprintOfCert((X509Certificate) certs[0]);
                        if (!LuarIdeProtocol.isValidSha256Hex(fp)) {
                            return false;
                        }
                        if (!pinned.isEmpty()) {
                            return LuarIdeProtocol.constantTimeHexEquals(fp, pinned);
                        }
                        return LuarIdeProtocol.constantTimeHexEquals(fp, observedFp.get());
                    } catch (SSLPeerUnverifiedException e) {
                        return false;
                    }
                }
            });
            conn.setRequestMethod(method);
            conn.setConnectTimeout(CONNECT_TIMEOUT_MS);
            conn.setReadTimeout(READ_TIMEOUT_MS);
            conn.setUseCaches(false);
            conn.setInstanceFollowRedirects(false);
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
            return new RawResponse(code, respBody, observedFp.get());
        } catch (SSLHandshakeException e) {
            Throwable cause = e.getCause();
            if (cause instanceof CertificateException
                    && cause.getMessage() != null
                    && cause.getMessage().contains("pin mismatch")) {
                throw new CertPinMismatchException(cause.getMessage());
            }
            if (e.getMessage() != null && e.getMessage().contains("pin mismatch")) {
                throw new CertPinMismatchException(e.getMessage());
            }
            throw e;
        } finally {
            if (conn != null) {
                conn.disconnect();
            }
        }
    }

    private static RawResponse syntheticError(int statusCode, String errorCode, int retryAfterSec) {
        return syntheticError(statusCode, errorCode, retryAfterSec, "");
    }

    private static RawResponse syntheticError(int statusCode, String errorCode, int retryAfterSec,
                                              String observedFingerprint) {
        JSONObject obj = new JSONObject();
        try {
            obj.put("ok", false);
            if (errorCode != null && !errorCode.isEmpty()) {
                obj.put("error", errorCode);
            }
            if (retryAfterSec > 0) {
                obj.put("retryAfterSec", retryAfterSec);
            }
            if (observedFingerprint != null && !observedFingerprint.isEmpty()) {
                obj.put("observedFingerprint", observedFingerprint);
            }
        } catch (JSONException ignored) {
        }
        return new RawResponse(statusCode, obj.toString(), observedFingerprint);
    }

    private static AuthOutcome authenticateV2(String hostAddress, int port, String pin,
                                              String hostKey, TrustStore trustStore) throws IOException {
        String pinnedFp = trustStore != null ? trustStore.getPinnedFingerprint(hostKey) : "";
        RawResponse chResp = executeRaw(hostAddress, port, "GET", "/challenge", null, null, pinnedFp);
        if (chResp.code == 404) {
            // Do NOT silently downgrade to legacy v1!
            boolean explicitlyAllowed = trustStore != null && trustStore.isLegacyV1ExplicitlyAllowed();
            int minProto = trustStore != null ? trustStore.getMinProtocol(hostKey) : 0;
            if (explicitlyAllowed && minProto < 2) {
                return new AuthOutcome(false, false, true, 0, "", "", null);
            }
            return new AuthOutcome(false, true, false, 0, "legacy_v1_disabled",
                    "Legacy v1 disabled", null);
        }
        if (chResp.code == 403 || chResp.code == 429) {
            String errCode = LuarIdeProtocol.parseErrorCode(chResp.body);
            int retry = LuarIdeProtocol.parseRetryAfterSec(chResp.body);
            return new AuthOutcome(false, chResp.code == 429 || "invalid_pin".equals(errCode),
                    false, retry, errCode, "HTTP " + chResp.code, null);
        }
        if (chResp.code < 200 || chResp.code >= 300) {
            return new AuthOutcome(false, false, false, 0,
                    LuarIdeProtocol.parseErrorCode(chResp.body), "HTTP " + chResp.code, null);
        }

        try {
            JSONObject chJson = new JSONObject(chResp.body);
            String challengeId = chJson.optString("challengeId");
            String nonce = chJson.optString("nonce");
            String kdf = chJson.optString("kdf", "");
            int kdfIterations = chJson.optInt("kdfIterations", LuarIdeProtocol.DEFAULT_PBKDF2_ITERATIONS);
            String saltHex = chJson.optString("salt", "");
            String bodyFp = chJson.optString("certFingerprint", "");

            // Channel-binding check: server-declared certFingerprint MUST match actual TLS peer cert.
            String activeFp = chResp.peerCertFingerprint;
            if (!LuarIdeProtocol.isValidSha256Hex(activeFp)) {
                return new AuthOutcome(false, true, false, 0, "cert_pin_mismatch", "Missing TLS cert", null);
            }
            if (!bodyFp.isEmpty() && !LuarIdeProtocol.constantTimeHexEquals(bodyFp, activeFp)) {
                return new AuthOutcome(false, true, false, 0, "cert_pin_mismatch", "Cert binding mismatch", null);
            }

            // Anti-MITM first-connection defense: NEVER transmit a PBKDF2 PIN proof
            // to an unpinned certificate when explicit first-trust confirmation is required.
            if ((pinnedFp == null || pinnedFp.isEmpty())
                    && trustStore != null
                    && trustStore.isExplicitFirstTrustRequired()) {
                return new AuthOutcome(false, true, false, 0, "cert_untrusted_first_use",
                        "Confirm host TLS fingerprint before authenticating", activeFp, null);
            }

            String proof;
            if ("pbkdf2-sha256".equalsIgnoreCase(kdf) && !saltHex.isEmpty()) {
                proof = LuarIdeProtocol.computeChallengeProofV2Hex(
                        pin, saltHex, kdfIterations, challengeId, nonce, activeFp);
            } else {
                // Reject silently downgraded non-PBKDF2 challenge on v2 server
                return new AuthOutcome(false, true, false, 0, "protocol_upgrade_required",
                        "PBKDF2 required", null);
            }

            JSONObject authReq = new JSONObject();
            authReq.put("challengeId", challengeId);
            authReq.put("proof", proof);
            byte[] reqBytes = authReq.toString().getBytes(StandardCharsets.UTF_8);

            // Pin TLS certificate during /auth to the exact cert observed in /challenge.
            RawResponse authResp = executeRaw(hostAddress, port, "POST", "/auth", null, reqBytes, activeFp);
            if (authResp.code == 403 || authResp.code == 429) {
                String errCode = LuarIdeProtocol.parseErrorCode(authResp.body);
                int retry = LuarIdeProtocol.parseRetryAfterSec(authResp.body);
                return new AuthOutcome(false, true, false, retry, errCode, "HTTP " + authResp.code, null);
            }
            if (authResp.code < 200 || authResp.code >= 300) {
                return new AuthOutcome(false, false, false, 0,
                        LuarIdeProtocol.parseErrorCode(authResp.body), "HTTP " + authResp.code, null);
            }

            JSONObject sessionJson = new JSONObject(authResp.body);
            String sessionId = sessionJson.optString("sessionId");
            String sessionSecret = sessionJson.optString("sessionSecret");
            long expiresInSec = sessionJson.optLong("expiresIn", 1800L);
            if (sessionId.isEmpty() || sessionSecret.isEmpty()) {
                return new AuthOutcome(false, true, false, 0, "invalid_session", "Missing session", null);
            }

            // Authenticated TOFU: persist certificate pin and protocol floor >= 2 ONLY after auth succeeds.
            if (trustStore != null) {
                trustStore.setPinnedFingerprint(hostKey, activeFp);
                trustStore.setMinProtocol(hostKey, LuarIdeProtocol.PROTOCOL_VERSION);
            }

            CachedSession cached = new CachedSession(
                    sessionId, sessionSecret,
                    System.currentTimeMillis() + (expiresInSec * 1000L),
                    LuarIdeProtocol.PROTOCOL_VERSION,
                    activeFp);
            SESSION_CACHE.put(cacheKeyFor(hostAddress, port), cached);
            return new AuthOutcome(true, false, false, 0, "", "", cached);
        } catch (JSONException e) {
            return new AuthOutcome(false, false, false, 0, "invalid_json", e.getMessage(), null);
        }
    }

    private static RawResponse executeAuthenticated(String hostAddress, int port, String pin,
                                                    String hostKey, TrustStore trustStore,
                                                    String method, String path, byte[] body)
            throws IOException {
        if (!LuarIdeProtocol.isAllowedIdeHostAddress(hostAddress)) {
            return syntheticError(403, "host_not_private", 0);
        }
        String cacheKey = cacheKeyFor(hostAddress, port);
        CachedSession session = getOrCreateSession(hostAddress, port, pin, hostKey, trustStore, false);
        if (session == null) {
            synchronized (lockForHost(cacheKey)) {
                session = getOrCreateSession(hostAddress, port, pin, hostKey, trustStore, false);
                if (session == null) {
                    AuthOutcome auth = authenticateV2(hostAddress, port, pin, hostKey, trustStore);
                    if (auth.serverIsLegacyV1) {
                        Map<String, String> v1Headers = new HashMap<>();
                        v1Headers.put("X-Luar-Ide-Pin", pin == null ? "" : pin);
                        String pinnedFp = trustStore != null ? trustStore.getPinnedFingerprint(hostKey) : "";
                        return executeRaw(hostAddress, port, method, path, v1Headers, body, pinnedFp);
                    }
                    if (!auth.ok || auth.session == null) {
                        int code = "locked_out".equals(auth.errorCode) ? 429
                                : ("network_not_allowed".equals(auth.errorCode)
                                || "legacy_v1_disabled".equals(auth.errorCode)
                                || "cert_pin_mismatch".equals(auth.errorCode)
                                || "cert_untrusted_first_use".equals(auth.errorCode) ? 403
                                : (auth.authError ? 403 : 502));
                        return syntheticError(code, auth.errorCode, auth.retryAfterSec, auth.observedFingerprint);
                    }
                    session = auth.session;
                }
            }
        }

        final String usedSessionId = session.sessionId;
        RawResponse resp = sendSignedV2(hostAddress, port, session, method, path, body);
        if (resp.code == 401) {
            // Single transparent re-auth retry under per-host lock.
            synchronized (lockForHost(cacheKey)) {
                CachedSession current = getOrCreateSession(hostAddress, port, pin, hostKey, trustStore, false);
                if (current != null && !usedSessionId.equals(current.sessionId)) {
                    resp = sendSignedV2(hostAddress, port, current, method, path, body);
                } else {
                    SESSION_CACHE.remove(cacheKey);
                    AuthOutcome retryAuth = authenticateV2(hostAddress, port, pin, hostKey, trustStore);
                    if (retryAuth.ok && retryAuth.session != null) {
                        resp = sendSignedV2(hostAddress, port, retryAuth.session, method, path, body);
                    } else if (!retryAuth.errorCode.isEmpty()) {
                        int code = "locked_out".equals(retryAuth.errorCode) ? 429 : 403;
                        return syntheticError(code, retryAuth.errorCode, retryAuth.retryAfterSec,
                                retryAuth.observedFingerprint);
                    }
                }
            }
        }
        return resp;
    }

    private static CachedSession getOrCreateSession(String hostAddress, int port, String pin,
                                                    String hostKey, TrustStore trustStore,
                                                    boolean forceReauth) {
        String cacheKey = cacheKeyFor(hostAddress, port);
        CachedSession existing = SESSION_CACHE.get(cacheKey);
        long nowMs = System.currentTimeMillis();
        if (!forceReauth && existing != null && LuarIdeProtocol.isSessionStillUsable(existing.expiresAtMs, nowMs)) {
            return existing;
        }
        SESSION_CACHE.remove(cacheKey);
        return null;
    }

    private static RawResponse sendSignedV2(String hostAddress, int port, CachedSession session,
                                            String method, String path, byte[] body)
            throws IOException {
        String ts = String.valueOf(System.currentTimeMillis() / 1000L);
        String nonce = LuarIdeProtocol.generateNonceHex();
        String sig = LuarIdeProtocol.computeRequestSignatureHex(
                session.sessionSecret, method, path, ts, nonce, body);
        Map<String, String> headers = new HashMap<>();
        headers.put("X-Luar-Ide-Protocol", String.valueOf(LuarIdeProtocol.PROTOCOL_VERSION));
        headers.put("X-Luar-Ide-Session", session.sessionId);
        headers.put("X-Luar-Ide-Timestamp", ts);
        headers.put("X-Luar-Ide-Nonce", nonce);
        headers.put("X-Luar-Ide-Signature", sig);
        return executeRaw(hostAddress, port, method, path, headers, body, session.certFingerprint);
    }

    private static List<WindowEntry> parseWindowList(JSONArray winArr) {
        List<WindowEntry> windows = new ArrayList<>();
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
                            obj.optInt("monitor", 1),
                            obj.optInt("scalePercent", 100),
                            obj.optBoolean("elevated", false)));
                }
            }
        }
        return windows;
    }

    // --- Synchronous testable entry points (pure JVM JUnit compatible) ---

    /**
     * Performs a read-only TLS 1.2+ handshake against the Host PC to read its
     * X.509 certificate SHA-256 fingerprint without sending any PIN or auth proof.
     */
    public static CertProbeResult probeServerCertificateSync(String hostAddress, int port) {
        if (!LuarIdeProtocol.isAllowedIdeHostAddress(hostAddress)) {
            return new CertProbeResult(false, "host_not_private", "", "Host IP not allowed");
        }
        try {
            RawResponse resp = executeRaw(hostAddress, port, "GET", "/challenge", null, null, "");
            if (!LuarIdeProtocol.isValidSha256Hex(resp.peerCertFingerprint)) {
                return new CertProbeResult(false, "cert_pin_mismatch", "", "Missing or invalid server certificate");
            }
            return new CertProbeResult(true, "", resp.peerCertFingerprint, "");
        } catch (IOException | RuntimeException e) {
            return new CertProbeResult(false, "network_error", "",
                    e.getMessage() == null ? "" : e.getMessage());
        }
    }

    public static StatusResult fetchStatusSync(String hostAddress, int port, String pin,
                                               String hostKey, TrustStore trustStore) {
        try {
            RawResponse resp = executeAuthenticated(hostAddress, port, pin, hostKey, trustStore,
                    "GET", "/status", null);
            String errCode = LuarIdeProtocol.parseErrorCode(resp.body);
            int retry = LuarIdeProtocol.parseRetryAfterSec(resp.body);
            if (resp.code == 401 || resp.code == 403 || resp.code == 426 || resp.code == 429) {
                boolean isAuth = resp.code == 401 || resp.code == 429
                        || "invalid_pin".equals(errCode)
                        || "invalid_signature".equals(errCode)
                        || "invalid_challenge".equals(errCode)
                        || "challenge_expired".equals(errCode)
                        || "cert_pin_mismatch".equals(errCode)
                        || "cert_untrusted_first_use".equals(errCode);
                return new StatusResult(false, isAuth, errCode, 0, false, retry,
                        "HTTP " + resp.code,
                        new ArrayList<IdeEntry>(), new ArrayList<WindowEntry>(),
                        resp.peerCertFingerprint);
            } else if (resp.code < 200 || resp.code >= 300) {
                return new StatusResult(false, false, errCode, 0, false, retry,
                        "HTTP " + resp.code,
                        new ArrayList<IdeEntry>(), new ArrayList<WindowEntry>(),
                        resp.peerCertFingerprint);
            }
            JSONObject root = new JSONObject(resp.body);
            int protocol = root.optInt("protocol", 1);
            boolean upgradeRec = root.optBoolean("upgradeRecommended", false);
            List<IdeEntry> ides = new ArrayList<>();
            JSONArray ideArr = root.optJSONArray("ides");
            if (ideArr != null) {
                for (int i = 0; i < ideArr.length(); i++) {
                    JSONObject obj = ideArr.optJSONObject(i);
                    if (obj != null) {
                        boolean running = obj.optBoolean("running", false);
                        ides.add(new IdeEntry(
                                obj.optString("id"),
                                obj.optString("name"),
                                obj.optString("family", ""),
                                obj.optString("version", ""),
                                running,
                                obj.optInt("runningCount", running ? 1 : 0)));
                    }
                }
            }
            List<WindowEntry> windows = parseWindowList(root.optJSONArray("windows"));
            return new StatusResult(true, false, "", protocol, upgradeRec, 0, "", ides, windows);
        } catch (CertPinMismatchException e) {
            return new StatusResult(false, true, "cert_pin_mismatch", 0, false, 0,
                    e.getMessage(), new ArrayList<IdeEntry>(), new ArrayList<WindowEntry>());
        } catch (IOException | JSONException | RuntimeException e) {
            return new StatusResult(false, false, "network_error", 0, false, 0,
                    e.getMessage() == null ? "" : e.getMessage(),
                    new ArrayList<IdeEntry>(), new ArrayList<WindowEntry>());
        }
    }

    public static ActionResult sendPostActionSync(String hostAddress, int port, String pin,
                                                  String hostKey, TrustStore trustStore,
                                                  String path, String jsonBody) {
        try {
            byte[] bodyBytes = jsonBody == null
                    ? new byte[0]
                    : jsonBody.getBytes(StandardCharsets.UTF_8);
            RawResponse resp = executeAuthenticated(hostAddress, port, pin, hostKey, trustStore,
                    "POST", path, bodyBytes);
            String errCode = LuarIdeProtocol.parseErrorCode(resp.body);
            int retry = LuarIdeProtocol.parseRetryAfterSec(resp.body);
            if (resp.code >= 200 && resp.code < 300) {
                JSONObject root = resp.body.isEmpty() ? new JSONObject() : new JSONObject(resp.body);
                return new ActionResult(true, false, "", root.optString("action", ""), 0, "",
                        parseWindowList(root.optJSONArray("matchingWindows")));
            }
            boolean isAuth = resp.code == 401 || resp.code == 429
                    || "invalid_pin".equals(errCode)
                    || "invalid_signature".equals(errCode)
                    || "cert_pin_mismatch".equals(errCode)
                    || "cert_untrusted_first_use".equals(errCode);
            return new ActionResult(false, isAuth, errCode, "", retry, "HTTP " + resp.code,
                    new ArrayList<WindowEntry>(), resp.peerCertFingerprint);
        } catch (CertPinMismatchException e) {
            return new ActionResult(false, true, "cert_pin_mismatch", "", 0, e.getMessage(),
                    new ArrayList<WindowEntry>());
        } catch (IOException | JSONException | RuntimeException e) {
            return new ActionResult(false, false, "network_error", "", 0,
                    e.getMessage() == null ? "" : e.getMessage(),
                    new ArrayList<WindowEntry>());
        }
    }

    public static ActionResult logoutSync(String hostAddress, int port, String hostKey, TrustStore trustStore) {
        String cacheKey = cacheKeyFor(hostAddress, port);
        CachedSession session = SESSION_CACHE.remove(cacheKey);
        if (session == null) {
            return new ActionResult(true, false, "", "revoked", "");
        }
        try {
            RawResponse resp = sendSignedV2(hostAddress, port, session, "POST", "/logout", new byte[0]);
            return new ActionResult(resp.code >= 200 && resp.code < 300, false,
                    LuarIdeProtocol.parseErrorCode(resp.body), "revoked", "HTTP " + resp.code);
        } catch (IOException | RuntimeException e) {
            return new ActionResult(true, false, "", "revoked_local",
                    e.getMessage() == null ? "" : e.getMessage());
        }
    }

    // --- Asynchronous Android UI wrappers ---

    public static void fetchStatus(final Activity activity, final String hostAddress,
                                   final String hostKey, final String pin, final StatusCallback callback) {
        if (activity == null || callback == null) {
            return;
        }
        final LuarIdeSecureStore store = new LuarIdeSecureStore(activity);
        new Thread(new Runnable() {
            @Override
            public void run() {
                final StatusResult finalResult = fetchStatusSync(
                        hostAddress, IDE_COMPANION_PORT, pin, hostKey, store);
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

    public static void focusWindow(Activity activity, String hostAddress, String hostKey,
                                   String pin, String hwnd, ActionCallback callback) {
        JSONObject payload = new JSONObject();
        try {
            payload.put("hwnd", hwnd);
        } catch (JSONException ignored) {
        }
        sendPostAction(activity, hostAddress, hostKey, pin, "/focus", payload.toString(), callback);
    }

    public static void launchIde(Activity activity, String hostAddress, String hostKey,
                                 String pin, String ideId, ActionCallback callback) {
        JSONObject payload = new JSONObject();
        try {
            payload.put("id", ideId);
        } catch (JSONException ignored) {
        }
        sendPostAction(activity, hostAddress, hostKey, pin, "/launch", payload.toString(), callback);
    }

    public static void logoutSession(final Activity activity, final String hostAddress,
                                     final String hostKey, final ActionCallback callback) {
        if (activity == null || callback == null) {
            return;
        }
        final LuarIdeSecureStore store = new LuarIdeSecureStore(activity);
        new Thread(new Runnable() {
            @Override
            public void run() {
                final ActionResult finalResult = logoutSync(
                        hostAddress, IDE_COMPANION_PORT, hostKey, store);
                activity.runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        if (!isActivityGone(activity)) {
                            callback.onComplete(finalResult);
                        }
                    }
                });
            }
        }, "LuarIdeLogout").start();
    }

    private static void sendPostAction(final Activity activity, final String hostAddress,
                                       final String hostKey, final String pin, final String path,
                                       final String jsonBody, final ActionCallback callback) {
        if (activity == null || callback == null) {
            return;
        }
        final LuarIdeSecureStore store = new LuarIdeSecureStore(activity);
        new Thread(new Runnable() {
            @Override
            public void run() {
                final ActionResult finalResult = sendPostActionSync(
                        hostAddress, IDE_COMPANION_PORT, pin, hostKey, store, path, jsonBody);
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
