package com.limelight.utils;

import org.json.JSONArray;
import org.json.JSONObject;
import org.junit.After;
import org.junit.Before;
import org.junit.Test;

import java.io.BufferedInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.net.InetAddress;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.security.KeyStore;
import java.security.cert.X509Certificate;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.Callable;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicInteger;

import javax.net.ssl.KeyManagerFactory;
import javax.net.ssl.SSLContext;
import javax.net.ssl.SSLServerSocket;
import javax.net.ssl.SSLSocket;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

/**
 * Real TLS 1.2+ integration tests for LuarIdeClient using a local SSLServerSocket
 * backed by an ephemeral keytool-generated certificate (no static keys in git).
 */
public class LuarIdeClientTest {
    private static final String TEST_PIN = "482913";
    private static final String TEST_SALT = "00112233445566778899aabbccddeeff";
    private static final int TEST_ITERS = 1000;

    private static final class InMemoryTrustStore implements LuarIdeClient.TrustStore {
        final Map<String, String> pins = new HashMap<>();
        final Map<String, Integer> minProtos = new HashMap<>();
        boolean allowLegacyV1 = false;
        boolean requireExplicitFirstTrust = false;

        @Override
        public String getPinnedFingerprint(String hostKey) {
            String v = pins.get(hostKey);
            return v == null ? "" : v;
        }

        @Override
        public void setPinnedFingerprint(String hostKey, String sha256Hex) {
            if (sha256Hex == null || sha256Hex.isEmpty()) {
                pins.remove(hostKey);
            } else {
                pins.put(hostKey, sha256Hex);
            }
        }

        @Override
        public int getMinProtocol(String hostKey) {
            Integer v = minProtos.get(hostKey);
            return v == null ? 0 : v;
        }

        @Override
        public void setMinProtocol(String hostKey, int minProtocol) {
            int cur = getMinProtocol(hostKey);
            if (minProtocol > cur) {
                minProtos.put(hostKey, minProtocol);
            }
        }

        @Override
        public boolean isLegacyV1ExplicitlyAllowed() {
            return allowLegacyV1;
        }

        @Override
        public boolean isExplicitFirstTrustRequired() {
            return requireExplicitFirstTrust;
        }
    }

    private File tempKeystoreFile;
    private SSLServerSocket serverSocket;
    private Thread serverThread;
    private volatile boolean running;
    private String serverCertFp;

    private final AtomicInteger authCount = new AtomicInteger(0);
    private final AtomicBoolean force404Challenge = new AtomicBoolean(false);
    private final AtomicBoolean forceWeakKdfChallenge = new AtomicBoolean(false);
    private final AtomicBoolean forceTamperedBodyFp = new AtomicBoolean(false);
    private final AtomicBoolean force401Once = new AtomicBoolean(false);
    private final AtomicBoolean force429LockedOut = new AtomicBoolean(false);
    private final AtomicBoolean forceAbruptClose = new AtomicBoolean(false);
    private final AtomicBoolean sawLegacyPinHeader = new AtomicBoolean(false);
    private final AtomicBoolean sawLogout = new AtomicBoolean(false);
    private final AtomicBoolean sessionActive = new AtomicBoolean(false);
    private String activeSessionId = "sess-01";
    private String activeSessionSecret = "aabbccddeeff00112233445566778899aabbccddeeff00112233445566778899";

    @Before
    public void setUp() throws Exception {
        LuarIdeClient.clearSessions();
        tempKeystoreFile = Files.createTempFile("luar-ide-test-", ".p12").toFile();
        tempKeystoreFile.delete();

        String javaHome = System.getProperty("java.home");
        File keytoolBin = new File(javaHome, "bin/keytool");
        if (!keytoolBin.exists()) {
            keytoolBin = new File(javaHome, "bin/keytool.exe");
        }
        String keytoolCmd = keytoolBin.exists() ? keytoolBin.getAbsolutePath() : "keytool";

        ProcessBuilder pb = new ProcessBuilder(
                keytoolCmd, "-genkeypair",
                "-alias", "test",
                "-keyalg", "EC",
                "-groupname", "secp256r1",
                "-sigalg", "SHA256withECDSA",
                "-validity", "7",
                "-dname", "CN=localhost",
                "-ext", "SAN=ip:127.0.0.1,dns:localhost",
                "-storetype", "PKCS12",
                "-keystore", tempKeystoreFile.getAbsolutePath(),
                "-storepass", "changeit",
                "-keypass", "changeit");
        pb.redirectErrorStream(true);
        Process proc = pb.start();
        assertEquals("keytool failed", 0, proc.waitFor());

        KeyStore ks = KeyStore.getInstance("PKCS12");
        try (FileInputStream fis = new FileInputStream(tempKeystoreFile)) {
            ks.load(fis, "changeit".toCharArray());
        }
        X509Certificate cert = (X509Certificate) ks.getCertificate("test");
        serverCertFp = LuarIdeProtocol.sha256FingerprintOfCert(cert);

        KeyManagerFactory kmf = KeyManagerFactory.getInstance(KeyManagerFactory.getDefaultAlgorithm());
        kmf.init(ks, "changeit".toCharArray());
        SSLContext sslCtx = SSLContext.getInstance("TLSv1.2");
        sslCtx.init(kmf.getKeyManagers(), null, null);

        serverSocket = (SSLServerSocket) sslCtx.getServerSocketFactory()
                .createServerSocket(0, 16, InetAddress.getByName("127.0.0.1"));
        serverSocket.setEnabledProtocols(new String[] { "TLSv1.2", "TLSv1.3" });
        running = true;
        serverThread = new Thread(this::serveLoop, "LuarIdeTestServer");
        serverThread.setDaemon(true);
        serverThread.start();
    }

    @After
    public void tearDown() throws Exception {
        running = false;
        if (serverSocket != null) {
            serverSocket.close();
        }
        if (serverThread != null) {
            serverThread.join(2000);
        }
        if (tempKeystoreFile != null) {
            tempKeystoreFile.delete();
        }
        LuarIdeClient.clearSessions();
    }

    private void serveLoop() {
        while (running) {
            try {
                final Socket raw = serverSocket.accept();
                if (raw instanceof SSLSocket) {
                    new Thread(() -> handleClient((SSLSocket) raw), "LuarIdeTestConn").start();
                } else {
                    raw.close();
                }
            } catch (IOException e) {
                if (running) {
                    e.printStackTrace();
                }
            }
        }
    }

    private void handleClient(SSLSocket socket) {
        try (SSLSocket s = socket) {
            s.setSoTimeout(3000);
            if (forceAbruptClose.get()) {
                s.close();
                return;
            }
            BufferedInputStream in = new BufferedInputStream(s.getInputStream());
            ByteArrayOutputStream headerBuf = new ByteArrayOutputStream();
            int curr;
            int state = 0;
            while ((curr = in.read()) != -1) {
                headerBuf.write(curr);
                if (state == 0 && curr == '\r') state = 1;
                else if (state == 1 && curr == '\n') state = 2;
                else if (state == 2 && curr == '\r') state = 3;
                else if (state == 3 && curr == '\n') break;
                else state = 0;
            }
            if (headerBuf.size() == 0) {
                return;
            }
            String headerText = headerBuf.toString(StandardCharsets.UTF_8);
            String[] lines = headerText.split("\r\n");
            String[] reqParts = lines[0].split(" ");
            String method = reqParts[0].toUpperCase();
            String path = reqParts[1];
            Map<String, String> headers = new HashMap<>();
            for (int i = 1; i < lines.length; i++) {
                int idx = lines[i].indexOf(':');
                if (idx > 0) {
                    headers.put(lines[i].substring(0, idx).trim().toLowerCase(),
                            lines[i].substring(idx + 1).trim());
                }
            }
            if (headers.containsKey("x-luar-ide-pin")) {
                sawLegacyPinHeader.set(true);
            }
            int contentLen = 0;
            if (headers.containsKey("content-length")) {
                contentLen = Integer.parseInt(headers.get("content-length"));
            }
            byte[] bodyBytes = new byte[contentLen];
            int read = 0;
            while (read < contentLen) {
                int r = in.read(bodyBytes, read, contentLen - read);
                if (r < 0) break;
                read += r;
            }
            String body = new String(bodyBytes, StandardCharsets.UTF_8);
            routeRequest(s.getOutputStream(), method, path, headers, body);
        } catch (IOException ignored) {
        }
    }

    private void routeRequest(OutputStream out, String method, String path,
                              Map<String, String> headers, String body) throws IOException {
        try {
            routeRequestInner(out, method, path, headers, body);
        } catch (org.json.JSONException e) {
            throw new IOException(e);
        }
    }

    private void routeRequestInner(OutputStream out, String method, String path,
                                   Map<String, String> headers, String body)
            throws IOException, org.json.JSONException {
        if (force429LockedOut.get()) {
            sendJson(out, 429, "Too Many Requests",
                    "{\"ok\":false,\"error\":\"locked_out\",\"retryAfterSec\":60}");
            return;
        }
        if ("GET".equals(method) && "/challenge".equals(path)) {
            if (force404Challenge.get()) {
                sendJson(out, 404, "Not Found", "{\"ok\":false,\"error\":\"not_found\"}");
                return;
            }
            JSONObject obj = new JSONObject();
            obj.put("ok", true);
            obj.put("protocol", 2);
            obj.put("tls", true);
            obj.put("kdf", forceWeakKdfChallenge.get() ? "sha256" : "pbkdf2-sha256");
            obj.put("kdfIterations", TEST_ITERS);
            obj.put("salt", TEST_SALT);
            obj.put("certFingerprint", forceTamperedBodyFp.get()
                    ? "0000000000000000000000000000000000000000000000000000000000000000"
                    : serverCertFp);
            obj.put("challengeId", "cid-01");
            obj.put("nonce", "00112233445566778899aabbccddeeff");
            obj.put("expiresIn", 30);
            sendJson(out, 200, "OK", obj.toString());
            return;
        }
        if ("POST".equals(method) && "/auth".equals(path)) {
            JSONObject req = new JSONObject(body);
            String expected = LuarIdeProtocol.computeChallengeProofV2Hex(
                    TEST_PIN, TEST_SALT, TEST_ITERS,
                    "cid-01", "00112233445566778899aabbccddeeff", serverCertFp);
            if (!expected.equals(req.optString("proof"))) {
                sendJson(out, 403, "Forbidden", "{\"ok\":false,\"error\":\"invalid_pin\"}");
                return;
            }
            try {
                Thread.sleep(60); // amplify concurrency test to verify single-flight lock
            } catch (InterruptedException ignored) {
            }
            authCount.incrementAndGet();
            sessionActive.set(true);
            JSONObject obj = new JSONObject();
            obj.put("ok", true);
            obj.put("protocol", 2);
            obj.put("sessionId", activeSessionId);
            obj.put("sessionSecret", activeSessionSecret);
            obj.put("expiresIn", 1800);
            sendJson(out, 200, "OK", obj.toString());
            return;
        }
        // Protected routes
        if (force401Once.compareAndSet(true, false) || !sessionActive.get()) {
            sendJson(out, 401, "Unauthorized", "{\"ok\":false,\"error\":\"session_expired\"}");
            return;
        }
        if ("POST".equals(method) && "/logout".equals(path)) {
            sawLogout.set(true);
            sessionActive.set(false);
            sendJson(out, 200, "OK", "{\"ok\":true,\"revoked\":true}");
            return;
        }
        if ("GET".equals(method) && "/status".equals(path)) {
            JSONObject ide = new JSONObject()
                    .put("id", "vscode")
                    .put("name", "Visual Studio Code")
                    .put("family", "electron")
                    .put("version", "1.99.0")
                    .put("running", true)
                    .put("runningCount", 2);
            JSONObject win = new JSONObject()
                    .put("hwnd", "1001")
                    .put("title", "app - Visual Studio Code")
                    .put("process", "Code.exe")
                    .put("category", "ide")
                    .put("ideId", "vscode")
                    .put("monitor", 2)
                    .put("scalePercent", 125)
                    .put("elevated", false);
            JSONObject resp = new JSONObject()
                    .put("ok", true)
                    .put("protocol", 2)
                    .put("tls", true)
                    .put("ides", new JSONArray().put(ide))
                    .put("windows", new JSONArray().put(win));
            sendJson(out, 200, "OK", resp.toString());
            return;
        }
        if ("POST".equals(method) && "/launch".equals(path)) {
            JSONObject w1 = new JSONObject().put("hwnd", "1001").put("title", "A")
                    .put("process", "Code.exe").put("category", "ide").put("ideId", "vscode");
            JSONObject w2 = new JSONObject().put("hwnd", "1002").put("title", "B")
                    .put("process", "Code.exe").put("category", "ide").put("ideId", "vscode");
            JSONObject resp = new JSONObject()
                    .put("ok", true)
                    .put("action", "focused_existing")
                    .put("matchingWindows", new JSONArray().put(w1).put(w2));
            sendJson(out, 200, "OK", resp.toString());
            return;
        }
        sendJson(out, 404, "Not Found", "{\"ok\":false,\"error\":\"not_found\"}");
    }

    private static void sendJson(OutputStream out, int code, String reason, String json) throws IOException {
        byte[] bytes = json.getBytes(StandardCharsets.UTF_8);
        String headers = "HTTP/1.1 " + code + " " + reason + "\r\n"
                + "Content-Type: application/json\r\n"
                + "Content-Length: " + bytes.length + "\r\n"
                + "Connection: close\r\n\r\n";
        out.write(headers.getBytes(StandardCharsets.UTF_8));
        out.write(bytes);
        out.flush();
    }

    @Test
    public void fullTlsTofuPinning_status_launch_andLogout() {
        InMemoryTrustStore store = new InMemoryTrustStore();
        int port = serverSocket.getLocalPort();

        LuarIdeClient.StatusResult status = LuarIdeClient.fetchStatusSync(
                "127.0.0.1", port, TEST_PIN, "pc-1", store);
        assertTrue(status.ok);
        assertEquals(2, status.protocolVersion);
        assertEquals(serverCertFp, store.getPinnedFingerprint("pc-1"));
        assertEquals(2, store.getMinProtocol("pc-1"));
        assertEquals(1, status.ides.size());
        assertEquals("1.99.0", status.ides.get(0).version);
        assertEquals(2, status.ides.get(0).runningCount);
        assertEquals(125, status.windows.get(0).scalePercent);

        LuarIdeClient.ActionResult launch = LuarIdeClient.sendPostActionSync(
                "127.0.0.1", port, TEST_PIN, "pc-1", store, "/launch", "{\"id\":\"vscode\"}");
        assertTrue(launch.ok);
        assertEquals("focused_existing", launch.action);
        assertEquals(2, launch.matchingWindows.size());

        // Single 401 retry re-authenticates seamlessly
        force401Once.set(true);
        LuarIdeClient.StatusResult retried = LuarIdeClient.fetchStatusSync(
                "127.0.0.1", port, TEST_PIN, "pc-1", store);
        assertTrue(retried.ok);
        assertEquals(2, authCount.get());

        // Logout calls POST /logout and clears session
        LuarIdeClient.ActionResult logout = LuarIdeClient.logoutSync("127.0.0.1", port, "pc-1", store);
        assertTrue(logout.ok);
        assertTrue(sawLogout.get());
    }

    @Test
    public void certPinMismatch_isRejectedImmediately() {
        InMemoryTrustStore store = new InMemoryTrustStore();
        store.setPinnedFingerprint("pc-1", "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff");
        LuarIdeClient.StatusResult status = LuarIdeClient.fetchStatusSync(
                "127.0.0.1", serverSocket.getLocalPort(), TEST_PIN, "pc-1", store);
        assertFalse(status.ok);
        assertTrue(status.authError);
        assertEquals("cert_pin_mismatch", status.errorCode);
        assertEquals(0, authCount.get());
    }

    @Test
    public void silentDowngradeToLegacyV1_isBlocked() {
        InMemoryTrustStore store = new InMemoryTrustStore();
        force404Challenge.set(true);
        LuarIdeClient.StatusResult status = LuarIdeClient.fetchStatusSync(
                "127.0.0.1", serverSocket.getLocalPort(), TEST_PIN, "pc-1", store);
        assertFalse(status.ok);
        assertEquals("legacy_v1_disabled", status.errorCode);
        assertFalse(sawLegacyPinHeader.get());
    }

    @Test
    public void publicWanHost_isRejectedClientSide() {
        InMemoryTrustStore store = new InMemoryTrustStore();
        LuarIdeClient.StatusResult status = LuarIdeClient.fetchStatusSync(
                "8.8.8.8", serverSocket.getLocalPort(), TEST_PIN, "pc-wan", store);
        assertFalse(status.ok);
        assertEquals("host_not_private", status.errorCode);
    }

    @Test
    public void lockoutReturnsRetryAfterSec() {
        InMemoryTrustStore store = new InMemoryTrustStore();
        force429LockedOut.set(true);
        LuarIdeClient.StatusResult status = LuarIdeClient.fetchStatusSync(
                "127.0.0.1", serverSocket.getLocalPort(), TEST_PIN, "pc-1", store);
        assertFalse(status.ok);
        assertTrue(status.authError);
        assertEquals("locked_out", status.errorCode);
        assertEquals(60, status.retryAfterSec);
    }

    @Test
    public void concurrentRequests_performSingleAuthHandshake() throws Exception {
        final InMemoryTrustStore store = new InMemoryTrustStore();
        final int port = serverSocket.getLocalPort();
        ExecutorService pool = Executors.newFixedThreadPool(4);
        List<Future<LuarIdeClient.StatusResult>> futures = new ArrayList<>();
        for (int i = 0; i < 4; i++) {
            futures.add(pool.submit(new Callable<LuarIdeClient.StatusResult>() {
                @Override
                public LuarIdeClient.StatusResult call() {
                    return LuarIdeClient.fetchStatusSync("127.0.0.1", port, TEST_PIN, "pc-1", store);
                }
            }));
        }
        for (Future<LuarIdeClient.StatusResult> f : futures) {
            assertTrue(f.get().ok);
        }
        pool.shutdownNow();
        assertEquals("Expected single-flight lock to perform exactly 1 /auth", 1, authCount.get());
    }

    @Test
    public void abruptServerDisconnect_returnsNetworkErrorWithoutCrash() {
        InMemoryTrustStore store = new InMemoryTrustStore();
        forceAbruptClose.set(true);
        LuarIdeClient.StatusResult status = LuarIdeClient.fetchStatusSync(
                "127.0.0.1", serverSocket.getLocalPort(), TEST_PIN, "pc-1", store);
        assertFalse(status.ok);
        assertEquals("network_error", status.errorCode);
    }

    @Test
    public void explicitFirstTrust_requiresConfirmationBeforeSendingPinProof() {
        InMemoryTrustStore store = new InMemoryTrustStore();
        store.requireExplicitFirstTrust = true;
        int port = serverSocket.getLocalPort();

        // First contact MUST stop before POST /auth and expose observed fingerprint
        LuarIdeClient.StatusResult first = LuarIdeClient.fetchStatusSync(
                "127.0.0.1", port, TEST_PIN, "pc-confirm", store);
        assertFalse(first.ok);
        assertTrue(first.authError);
        assertEquals("cert_untrusted_first_use", first.errorCode);
        assertEquals(serverCertFp, first.observedFingerprint);
        assertEquals(0, authCount.get());
        assertEquals("", store.getPinnedFingerprint("pc-confirm"));

        // After user explicitly confirms & pins fingerprint, auth succeeds
        store.setPinnedFingerprint("pc-confirm", first.observedFingerprint);
        LuarIdeClient.StatusResult second = LuarIdeClient.fetchStatusSync(
                "127.0.0.1", port, TEST_PIN, "pc-confirm", store);
        assertTrue(second.ok);
        assertEquals(1, authCount.get());
        assertEquals(2, store.getMinProtocol("pc-confirm"));
    }

    @Test
    public void probeServerCertificate_readsFingerprintWithoutAuthAndBlocksWan() {
        LuarIdeClient.CertProbeResult okProbe = LuarIdeClient.probeServerCertificateSync(
                "127.0.0.1", serverSocket.getLocalPort());
        assertTrue(okProbe.ok);
        assertEquals(serverCertFp, okProbe.fingerprintSha256);
        assertEquals(0, authCount.get());

        LuarIdeClient.CertProbeResult wanProbe = LuarIdeClient.probeServerCertificateSync(
                "8.8.8.8", serverSocket.getLocalPort());
        assertFalse(wanProbe.ok);
        assertEquals("host_not_private", wanProbe.errorCode);
    }

    @Test
    public void downgradeAttack_weakKdfAndPinnedFloorAreBlocked() {
        // 1. Weak non-PBKDF2 KDF rejected without sending proof
        InMemoryTrustStore store = new InMemoryTrustStore();
        forceWeakKdfChallenge.set(true);
        LuarIdeClient.StatusResult weak = LuarIdeClient.fetchStatusSync(
                "127.0.0.1", serverSocket.getLocalPort(), TEST_PIN, "pc-kdf", store);
        forceWeakKdfChallenge.set(false);
        assertFalse(weak.ok);
        assertEquals("protocol_upgrade_required", weak.errorCode);
        assertEquals(0, authCount.get());

        // 2. Even with allowLegacyV1=true, pinned minProtocol >= 2 refuses v1 downgrade
        InMemoryTrustStore floorStore = new InMemoryTrustStore();
        floorStore.allowLegacyV1 = true;
        floorStore.setMinProtocol("pc-floor", 2);
        force404Challenge.set(true);
        LuarIdeClient.StatusResult downgraded = LuarIdeClient.fetchStatusSync(
                "127.0.0.1", serverSocket.getLocalPort(), TEST_PIN, "pc-floor", floorStore);
        force404Challenge.set(false);
        assertFalse(downgraded.ok);
        assertEquals("legacy_v1_disabled", downgraded.errorCode);
        assertFalse(sawLegacyPinHeader.get());
    }

    @Test
    public void tamperedBodyFingerprint_isRejectedBeforeSendingPinProof() {
        InMemoryTrustStore store = new InMemoryTrustStore();
        forceTamperedBodyFp.set(true);
        LuarIdeClient.StatusResult res = LuarIdeClient.fetchStatusSync(
                "127.0.0.1", serverSocket.getLocalPort(), TEST_PIN, "pc-tamper", store);
        forceTamperedBodyFp.set(false);
        assertFalse(res.ok);
        assertTrue(res.authError);
        assertEquals("cert_pin_mismatch", res.errorCode);
        assertEquals(0, authCount.get());
    }

    @Test
    public void plaintextServer_tlsStrippingAttackFailsClosed() throws Exception {
        java.net.ServerSocket plainServer = new java.net.ServerSocket(0, 4, InetAddress.getByName("127.0.0.1"));
        Thread t = new Thread(() -> {
            try (Socket s = plainServer.accept()) {
                byte[] resp = "HTTP/1.1 200 OK\r\nContent-Length: 11\r\n\r\n{\"ok\":true}".getBytes(StandardCharsets.UTF_8);
                s.getOutputStream().write(resp);
                s.getOutputStream().flush();
            } catch (IOException ignored) {
            }
        });
        t.setDaemon(true);
        t.start();
        try {
            InMemoryTrustStore store = new InMemoryTrustStore();
            LuarIdeClient.StatusResult res = LuarIdeClient.fetchStatusSync(
                    "127.0.0.1", plainServer.getLocalPort(), TEST_PIN, "pc-plain", store);
            assertFalse(res.ok);
            assertEquals("network_error", res.errorCode);
            assertFalse(sawLegacyPinHeader.get());
            assertEquals(0, authCount.get());
        } finally {
            plainServer.close();
            t.join(1000);
        }
    }
}
