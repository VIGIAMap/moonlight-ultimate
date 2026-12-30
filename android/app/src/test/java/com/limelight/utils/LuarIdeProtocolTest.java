package com.limelight.utils;

import org.junit.Test;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotEquals;
import static org.junit.Assert.assertTrue;

public class LuarIdeProtocolTest {

    @Test
    public void crossPlatformHmacVectors_matchDesktopExactly() {
        // Exact golden vectors shared with Desktop tests/desktop_unit_tests.cpp
        assertEquals(
                "edd4ef99a0facd1971d742f7324c891b4b80dd7f883c2e1cccf8f18721aeb2a3",
                LuarIdeProtocol.computeChallengeProofHex(
                        "482913",
                        "ch-test-01",
                        "00112233445566778899aabbccddeeff"));

        assertEquals(
                "9704dfbeef7eeeea67d3e410311d8aa0082429c44b523868fa8ed0a9113ff535",
                LuarIdeProtocol.sha256Hex("{\"hwnd\":\"42\"}".getBytes()));

        assertEquals(
                "8b2dbd56cc7e56ed2d3d82196299ef1d8f73dc80fb738f73052d99bb8f260297",
                LuarIdeProtocol.computeRequestSignatureHex(
                        "aabbccddeeff00112233445566778899aabbccddeeff00112233445566778899",
                        "POST",
                        "/focus",
                        "1700000000",
                        "fedcba9876543210fedcba9876543210",
                        "{\"hwnd\":\"42\"}".getBytes()));

        // PBKDF2-HMAC-SHA256 (100k) + TLS channel-bound golden vectors (matches desktop_unit_tests.cpp)
        String fp = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
        assertEquals(
                "1faabb3c8ee8f38345433317fef44e6904bf158bed9bad52c62dadfd4e55eb1e",
                LuarIdeProtocol.toLowerHex(
                        LuarIdeProtocol.derivePinKeyPbkdf2("482913", "00112233445566778899aabbccddeeff", 100_000)));
        assertEquals(
                "36d57c81126d91b8e0e07172146ad312b0a630364e1b1764f3e5f699ed48d162",
                LuarIdeProtocol.computeChallengeProofV2Hex(
                        "482913", "00112233445566778899aabbccddeeff", 100_000,
                        "ch-test-01", "ffeeddccbbaa99887766554433221100", fp));
    }

    @Test
    public void hostAddressAllowlist_acceptsPrivateAndBlocksPublicWan() {
        assertTrue(LuarIdeProtocol.isAllowedIdeHostAddress("127.0.0.1"));
        assertTrue(LuarIdeProtocol.isAllowedIdeHostAddress("localhost"));
        assertTrue(LuarIdeProtocol.isAllowedIdeHostAddress("192.168.1.42"));
        assertTrue(LuarIdeProtocol.isAllowedIdeHostAddress("10.0.0.15"));
        assertTrue(LuarIdeProtocol.isAllowedIdeHostAddress("172.16.5.9"));
        assertTrue(LuarIdeProtocol.isAllowedIdeHostAddress("100.80.12.34"));
        assertTrue(LuarIdeProtocol.isAllowedIdeHostAddress("::1"));
        assertTrue(LuarIdeProtocol.isAllowedIdeHostAddress("[fe80::1]"));
        assertTrue(LuarIdeProtocol.isAllowedIdeHostAddress("fd7a:115c:a1e0::1"));

        assertFalse(LuarIdeProtocol.isAllowedIdeHostAddress("8.8.8.8"));
        assertFalse(LuarIdeProtocol.isAllowedIdeHostAddress("1.1.1.1"));
        assertFalse(LuarIdeProtocol.isAllowedIdeHostAddress("203.0.113.5"));
        assertFalse(LuarIdeProtocol.isAllowedIdeHostAddress("169.254.1.1"));
        assertFalse(LuarIdeProtocol.isAllowedIdeHostAddress("0.0.0.0"));
        assertFalse(LuarIdeProtocol.isAllowedIdeHostAddress("224.0.0.1"));
        assertFalse(LuarIdeProtocol.isAllowedIdeHostAddress("2001:4860:4860::8888"));
        assertFalse(LuarIdeProtocol.isAllowedIdeHostAddress("evil.example.com"));
        assertFalse(LuarIdeProtocol.isAllowedIdeHostAddress(""));
    }

    @Test
    public void fingerprintHelpers_andRetryAfterParsing() {
        String fp = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
        assertTrue(LuarIdeProtocol.isValidSha256Hex(fp));
        assertFalse(LuarIdeProtocol.isValidSha256Hex("deadbeef"));
        assertEquals("01:23:45:67:89:AB:CD:EF", LuarIdeProtocol.formatFingerprintShort(fp));
        assertEquals(180, LuarIdeProtocol.parseRetryAfterSec(
                "{\"ok\":false,\"error\":\"locked_out\",\"retryAfterSec\":180}"));
        assertEquals(0, LuarIdeProtocol.parseRetryAfterSec("{\"ok\":true}"));
    }

    @Test
    public void signaturesChangeOnAnyTamperedField() {
        String base = LuarIdeProtocol.computeRequestSignatureHex(
                "00112233", "POST", "/focus", "100", "abcd", "{\"hwnd\":\"1\"}".getBytes());
        assertNotEquals(base, LuarIdeProtocol.computeRequestSignatureHex(
                "00112234", "POST", "/focus", "100", "abcd", "{\"hwnd\":\"1\"}".getBytes()));
        assertNotEquals(base, LuarIdeProtocol.computeRequestSignatureHex(
                "00112233", "GET", "/focus", "100", "abcd", "{\"hwnd\":\"1\"}".getBytes()));
        assertNotEquals(base, LuarIdeProtocol.computeRequestSignatureHex(
                "00112233", "POST", "/launch", "100", "abcd", "{\"hwnd\":\"1\"}".getBytes()));
        assertNotEquals(base, LuarIdeProtocol.computeRequestSignatureHex(
                "00112233", "POST", "/focus", "101", "abcd", "{\"hwnd\":\"1\"}".getBytes()));
        assertNotEquals(base, LuarIdeProtocol.computeRequestSignatureHex(
                "00112233", "POST", "/focus", "100", "abce", "{\"hwnd\":\"1\"}".getBytes()));
        assertNotEquals(base, LuarIdeProtocol.computeRequestSignatureHex(
                "00112233", "POST", "/focus", "100", "abcd", "{\"hwnd\":\"2\"}".getBytes()));
    }

    @Test
    public void generateNonceHex_producesUnique32CharHexStrings() {
        String n1 = LuarIdeProtocol.generateNonceHex();
        String n2 = LuarIdeProtocol.generateNonceHex();
        assertEquals(32, n1.length());
        assertEquals(32, n2.length());
        assertTrue(n1.matches("^[0-9a-f]{32}$"));
        assertTrue(n2.matches("^[0-9a-f]{32}$"));
        assertNotEquals(n1, n2);
    }

    @Test
    public void isSessionStillUsable_enforcesRefreshMargin() {
        assertTrue(LuarIdeProtocol.isSessionStillUsable(100_000L, 60_000L));
        assertFalse(LuarIdeProtocol.isSessionStillUsable(100_000L, 70_000L));
        assertFalse(LuarIdeProtocol.isSessionStillUsable(100_000L, 120_000L));
    }

    @Test
    public void parseErrorCode_extractsCodesAndHandlesInvalidJson() {
        assertEquals("locked_out",
                LuarIdeProtocol.parseErrorCode("{\"ok\":false,\"error\":\"locked_out\"}"));
        assertEquals("elevated_window_requires_admin",
                LuarIdeProtocol.parseErrorCode("{\"ok\":false,\"error\":\"elevated_window_requires_admin\"}"));
        assertEquals("protocol_upgrade_required",
                LuarIdeProtocol.parseErrorCode("{\"ok\":false,\"error\":\"protocol_upgrade_required\",\"minProtocol\":2}"));
        assertEquals("", LuarIdeProtocol.parseErrorCode("{\"ok\":true}"));
        assertEquals("", LuarIdeProtocol.parseErrorCode("not json"));
        assertEquals("", LuarIdeProtocol.parseErrorCode(null));
    }

    @Test
    public void formatWindowLabel_displaysCategoryActiveMinimizedAndMonitor() {
        assertEquals("[IDE] main.cpp • ★ [M2]",
                LuarIdeProtocol.formatWindowLabel("main.cpp", "ide", true, false, 2));
        assertEquals("[TERM] PowerShell (Min)",
                LuarIdeProtocol.formatWindowLabel("PowerShell", "terminal", false, true, 1));
        assertEquals("[WEB] GitHub",
                LuarIdeProtocol.formatWindowLabel("GitHub", "browser", false, false, 1));
        assertEquals("Notes",
                LuarIdeProtocol.formatWindowLabel("Notes", "app", false, false, 1));
    }
}
