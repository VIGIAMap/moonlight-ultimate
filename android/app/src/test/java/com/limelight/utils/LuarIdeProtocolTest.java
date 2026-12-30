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
