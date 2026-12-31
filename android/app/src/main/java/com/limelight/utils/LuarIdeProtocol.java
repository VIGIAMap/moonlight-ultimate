package com.limelight.utils;

import java.net.Inet4Address;
import java.net.Inet6Address;
import java.net.InetAddress;
import java.net.UnknownHostException;
import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.security.MessageDigest;
import java.security.SecureRandom;
import java.security.cert.CertificateEncodingException;
import java.security.cert.X509Certificate;
import java.util.Locale;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import javax.crypto.Mac;
import javax.crypto.SecretKeyFactory;
import javax.crypto.spec.PBEKeySpec;
import javax.crypto.spec.SecretKeySpec;

/**
 * Pure Java cryptographic helpers and protocol formatting for Luar Play
 * IDE Companion Protocol v2 (TLS 1.2+ + PBKDF2-HMAC-SHA256 channel-bound
 * challenge-response + replay defense).
 * Exact byte-for-byte match to Desktop app/backend/luarideutils.h.
 */
public final class LuarIdeProtocol {
    public static final int PROTOCOL_VERSION = 2;
    public static final int DEFAULT_PBKDF2_ITERATIONS = 100_000;
    private static final int PBKDF2_KEY_BITS = 256;
    private static final long SESSION_REFRESH_MARGIN_MS = 30_000L;
    private static final SecureRandom SECURE_RANDOM = new SecureRandom();
    private static final Pattern ERROR_CODE_PATTERN =
            Pattern.compile("\"error\"\\s*:\\s*\"([A-Za-z0-9_\\-]+)\"");
    private static final Pattern RETRY_AFTER_PATTERN =
            Pattern.compile("\"retryAfterSec\"\\s*:\\s*(\\d+)");

    private LuarIdeProtocol() {
    }

    public static byte[] sha256Bytes(byte[] data) {
        try {
            MessageDigest md = MessageDigest.getInstance("SHA-256");
            return md.digest(data == null ? new byte[0] : data);
        } catch (GeneralSecurityException e) {
            throw new IllegalStateException("SHA-256 unavailable", e);
        }
    }

    public static String sha256Hex(byte[] data) {
        return toLowerHex(sha256Bytes(data));
    }

    public static String sha256FingerprintOfCert(X509Certificate cert) {
        if (cert == null) {
            return "";
        }
        try {
            return sha256Hex(cert.getEncoded());
        } catch (CertificateEncodingException e) {
            return "";
        }
    }

    public static boolean isValidSha256Hex(String value) {
        if (value == null || value.length() != 64) {
            return false;
        }
        for (int i = 0; i < 64; i++) {
            char ch = value.charAt(i);
            boolean ok = (ch >= '0' && ch <= '9')
                    || (ch >= 'a' && ch <= 'f')
                    || (ch >= 'A' && ch <= 'F');
            if (!ok) {
                return false;
            }
        }
        return true;
    }

    public static String formatFingerprintShort(String sha256Hex) {
        if (sha256Hex == null || sha256Hex.isEmpty()) {
            return "";
        }
        String upper = sha256Hex.trim().toUpperCase(Locale.ROOT);
        if (upper.length() < 16) {
            return upper;
        }
        StringBuilder sb = new StringBuilder(23);
        for (int i = 0; i < 16; i += 2) {
            if (i > 0) {
                sb.append(':');
            }
            sb.append(upper, i, i + 2);
        }
        return sb.toString();
    }

    /** Formats a 64-char SHA-256 fingerprint for out-of-band human verification. */
    public static String formatFingerprintForVerification(String sha256Hex) {
        if (!isValidSha256Hex(sha256Hex)) {
            return "";
        }
        String upper = sha256Hex.trim().toUpperCase(Locale.ROOT);
        StringBuilder sb = new StringBuilder(upper.length() + 36);
        for (int i = 0; i < 64; i += 4) {
            if (i > 0) {
                sb.append((i % 16 == 0) ? '\n' : ' ');
            }
            sb.append(upper, i, i + 4);
        }
        return sb.toString();
    }

    // Legacy single-round derivation (kept only for cross-platform compatibility tests).
    public static byte[] derivePinKey(String pin) {
        String safePin = pin == null ? "" : pin;
        return sha256Bytes(("luar-ide-v2:" + safePin).getBytes(StandardCharsets.UTF_8));
    }

    public static byte[] derivePinKeyPbkdf2(String pin, String saltHex, int iterations) {
        String safePin = pin == null ? "" : pin;
        String safeSalt = (saltHex == null ? "" : saltHex.trim().toLowerCase(Locale.ROOT));
        int safeIter = Math.max(1000, iterations);
        byte[] saltBytes = ("luar-ide-v2:" + safeSalt).getBytes(StandardCharsets.UTF_8);
        PBEKeySpec spec = new PBEKeySpec(safePin.toCharArray(), saltBytes, safeIter, PBKDF2_KEY_BITS);
        try {
            SecretKeyFactory skf = SecretKeyFactory.getInstance("PBKDF2WithHmacSHA256");
            return skf.generateSecret(spec).getEncoded();
        } catch (GeneralSecurityException e) {
            throw new IllegalStateException("PBKDF2WithHmacSHA256 unavailable", e);
        } finally {
            spec.clearPassword();
        }
    }

    private static String hmacSha256Hex(byte[] key, byte[] message) {
        try {
            Mac mac = Mac.getInstance("HmacSHA256");
            mac.init(new SecretKeySpec(key, "HmacSHA256"));
            return toLowerHex(mac.doFinal(message));
        } catch (GeneralSecurityException e) {
            throw new IllegalStateException("HmacSHA256 unavailable", e);
        }
    }

    public static String computeChallengeProofHex(String pin, String challengeId, String nonce) {
        String cid = challengeId == null ? "" : challengeId;
        String n = nonce == null ? "" : nonce;
        byte[] message = (cid + ":" + n).getBytes(StandardCharsets.UTF_8);
        return hmacSha256Hex(derivePinKey(pin), message);
    }

    public static String computeChallengeProofV2Hex(String pin, String saltHex, int iterations,
                                                    String challengeId, String nonce,
                                                    String certFingerprintHex) {
        String cid = challengeId == null ? "" : challengeId;
        String n = nonce == null ? "" : nonce;
        String fp = certFingerprintHex == null ? "" : certFingerprintHex.trim().toLowerCase(Locale.ROOT);
        byte[] message = (cid + ":" + n + ":" + fp).getBytes(StandardCharsets.UTF_8);
        byte[] key = derivePinKeyPbkdf2(pin, saltHex, iterations);
        return hmacSha256Hex(key, message);
    }

    public static String computeRequestSignatureHex(String sessionSecretHex,
                                                    String method,
                                                    String path,
                                                    String timestampSec,
                                                    String nonceHex,
                                                    byte[] body) {
        String upperMethod = (method == null ? "" : method).toUpperCase(Locale.ROOT);
        String safePath = path == null ? "" : path;
        String safeTs = timestampSec == null ? "" : timestampSec;
        String safeNonce = nonceHex == null ? "" : nonceHex;
        String canonical = upperMethod + "\n" + safePath + "\n" + safeTs + "\n"
                + safeNonce + "\n" + sha256Hex(body);
        byte[] key = (sessionSecretHex == null ? "" : sessionSecretHex).getBytes(StandardCharsets.UTF_8);
        return hmacSha256Hex(key, canonical.getBytes(StandardCharsets.UTF_8));
    }

    public static boolean constantTimeHexEquals(String a, String b) {
        if (a == null || b == null) {
            return false;
        }
        byte[] ab = a.trim().toLowerCase(Locale.ROOT).getBytes(StandardCharsets.UTF_8);
        byte[] bb = b.trim().toLowerCase(Locale.ROOT).getBytes(StandardCharsets.UTF_8);
        return MessageDigest.isEqual(ab, bb);
    }

    /**
     * Client-side guard matching Desktop LuarIdeUtils::classifyClientAddress().
     * Blocks public WAN IPs, multicast, broadcast, unspecified, APIPA, and documentation ranges.
     */
    public static boolean isAllowedIdeHostAddress(String rawHost) {
        if (rawHost == null) {
            return false;
        }
        String host = rawHost.trim();
        if (host.startsWith("[") && host.endsWith("]") && host.length() > 2) {
            host = host.substring(1, host.length() - 1);
        }
        if (host.isEmpty()) {
            return false;
        }
        if ("localhost".equalsIgnoreCase(host)) {
            return true;
        }
        // Reject bare hostnames from triggering arbitrary DNS lookups / SSRF on non-IP inputs.
        int zoneIdx = host.indexOf('%');
        String literal = zoneIdx >= 0 ? host.substring(0, zoneIdx) : host;
        if (!literal.matches("^[0-9a-fA-F:.]+$")) {
            return false;
        }
        try {
            InetAddress addr = InetAddress.getByName(literal);
            byte[] b = addr.getAddress();
            if (addr instanceof Inet4Address || b.length == 4) {
                int b0 = b[0] & 0xFF;
                int b1 = b[1] & 0xFF;
                int b2 = b[2] & 0xFF;
                if (b0 == 0 || b0 >= 224) {
                    return false;
                }
                if (b0 == 169 && b1 == 254) {
                    return false;
                }
                if ((b0 == 192 && b1 == 0 && b2 == 2)
                        || (b0 == 198 && b1 == 51 && b2 == 100)
                        || (b0 == 203 && b1 == 0 && b2 == 113)) {
                    return false;
                }
                if (b0 == 127) {
                    return true;
                }
                if (b0 == 10) {
                    return true;
                }
                if (b0 == 172 && b1 >= 16 && b1 <= 31) {
                    return true;
                }
                if (b0 == 192 && b1 == 168) {
                    return true;
                }
                // Tailscale / CGNAT VPN (100.64.0.0/10)
                if (b0 == 100 && b1 >= 64 && b1 <= 127) {
                    return true;
                }
                return false;
            }
            if (addr instanceof Inet6Address) {
                if (addr.isAnyLocalAddress() || addr.isMulticastAddress()) {
                    return false;
                }
                if (addr.isLoopbackAddress()) {
                    return true;
                }
                int v0 = b[0] & 0xFF;
                int v1 = b[1] & 0xFF;
                // fe80::/10 link-local
                if (v0 == 0xFE && (v1 & 0xC0) == 0x80) {
                    return true;
                }
                // fc00::/7 ULA (covers Tailscale fd7a::/48)
                return (v0 & 0xFE) == 0xFC;
            }
        } catch (UnknownHostException ignored) {
            return false;
        }
        return false;
    }

    public static String generateNonceHex() {
        byte[] buf = new byte[16];
        SECURE_RANDOM.nextBytes(buf);
        return toLowerHex(buf);
    }

    public static String toLowerHex(byte[] bytes) {
        if (bytes == null || bytes.length == 0) {
            return "";
        }
        char[] hexChars = "0123456789abcdef".toCharArray();
        char[] out = new char[bytes.length * 2];
        for (int i = 0; i < bytes.length; i++) {
            int v = bytes[i] & 0xFF;
            out[i * 2] = hexChars[v >>> 4];
            out[i * 2 + 1] = hexChars[v & 0x0F];
        }
        return new String(out);
    }

    public static boolean isSessionStillUsable(long expiresAtMs, long nowMs) {
        return (expiresAtMs - nowMs) > SESSION_REFRESH_MARGIN_MS;
    }

    public static String parseErrorCode(String jsonBody) {
        if (jsonBody == null || jsonBody.isEmpty()) {
            return "";
        }
        Matcher m = ERROR_CODE_PATTERN.matcher(jsonBody);
        return m.find() ? m.group(1) : "";
    }

    public static int parseRetryAfterSec(String jsonBody) {
        if (jsonBody == null || jsonBody.isEmpty()) {
            return 0;
        }
        Matcher m = RETRY_AFTER_PATTERN.matcher(jsonBody);
        if (!m.find()) {
            return 0;
        }
        try {
            return Integer.parseInt(m.group(1));
        } catch (NumberFormatException ignored) {
            return 0;
        }
    }

    public static String formatWindowLabel(String title, String category,
                                           boolean focused, boolean minimized, int monitorIndex) {
        String badge;
        if ("ide".equals(category)) {
            badge = "[IDE] ";
        } else if ("terminal".equals(category)) {
            badge = "[TERM] ";
        } else if ("browser".equals(category)) {
            badge = "[WEB] ";
        } else {
            badge = "";
        }
        StringBuilder sb = new StringBuilder();
        sb.append(badge).append(title == null ? "" : title);
        if (focused) {
            sb.append(" • ★");
        }
        if (minimized) {
            sb.append(" (Min)");
        }
        if (monitorIndex > 1) {
            sb.append(" [M").append(monitorIndex).append(']');
        }
        return sb.toString();
    }
}
