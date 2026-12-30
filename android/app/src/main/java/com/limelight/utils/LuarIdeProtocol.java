package com.limelight.utils;

import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.security.MessageDigest;
import java.security.SecureRandom;
import java.util.Locale;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import javax.crypto.Mac;
import javax.crypto.spec.SecretKeySpec;

/**
 * Pure Java cryptographic helpers and protocol formatting for Luar Play
 * IDE Companion Protocol v2 (HMAC-SHA256 challenge-response + replay defense).
 * Exact byte-for-byte match to Desktop app/backend/luarideutils.h.
 */
public final class LuarIdeProtocol {
    public static final int PROTOCOL_VERSION = 2;
    private static final long SESSION_REFRESH_MARGIN_MS = 30_000L;
    private static final SecureRandom SECURE_RANDOM = new SecureRandom();
    private static final Pattern ERROR_CODE_PATTERN =
            Pattern.compile("\"error\"\\s*:\\s*\"([A-Za-z0-9_\\-]+)\"");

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

    public static byte[] derivePinKey(String pin) {
        String safePin = pin == null ? "" : pin;
        return sha256Bytes(("luar-ide-v2:" + safePin).getBytes(StandardCharsets.UTF_8));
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
