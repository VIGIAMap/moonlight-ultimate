package com.limelight.utils;

import org.junit.Test;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

public class UltimateUpdateCheckerTest {
    @Test
    public void extractsUltimateBuildNumber() {
        assertEquals(15, UltimateUpdateChecker.extractUltimateBuildNumber("12.2-ultimate.15"));
        assertEquals(16, UltimateUpdateChecker.extractUltimateBuildNumber("android-12.2-ultimate.16"));
        assertEquals(102, UltimateUpdateChecker.extractUltimateBuildNumber("ANDROID-12.2-ULTIMATE.102-rc1"));
        assertEquals(-1, UltimateUpdateChecker.extractUltimateBuildNumber("12.2"));
        assertEquals(-1, UltimateUpdateChecker.extractUltimateBuildNumber("android-12.2-ultimate."));
        assertEquals(-1, UltimateUpdateChecker.extractUltimateBuildNumber(null));
    }

    @Test
    public void comparesAndroidReleasesOnly() {
        assertTrue(UltimateUpdateChecker.isNewerAndroidRelease("12.2-ultimate.15", "android-12.2-ultimate.16"));
        assertFalse(UltimateUpdateChecker.isNewerAndroidRelease("12.2-ultimate.15", "android-12.2-ultimate.15"));
        assertFalse(UltimateUpdateChecker.isNewerAndroidRelease("12.2-ultimate.15", "android-12.2-ultimate.14"));
        assertFalse(UltimateUpdateChecker.isNewerAndroidRelease("12.2-ultimate.15", "v6.1.0-ultimate.99"));
        assertFalse(UltimateUpdateChecker.isNewerAndroidRelease("12.2-ultimate.15", null));
        assertFalse(UltimateUpdateChecker.isNewerAndroidRelease("12.2-ultimate.15", "android-broken"));
    }

    @Test
    public void validatesAllowedDownloadUrls() {
        assertTrue(UltimateUpdateChecker.isAllowedDownloadUrl(
                "https://github.com/VIGIAMap/moonlight-ultimate/releases/download/android-12.2-ultimate.16/Luar-Play.apk"));
        assertTrue(UltimateUpdateChecker.isAllowedDownloadUrl(
                "https://objects.githubusercontent.com/github-production-release-asset-123/Luar-Play.apk"));
        assertTrue(UltimateUpdateChecker.isAllowedDownloadUrl(
                "https://release-assets.githubusercontent.com/github-production-release-asset/Luar-Play.apk"));
        assertFalse(UltimateUpdateChecker.isAllowedDownloadUrl(
                "http://github.com/VIGIAMap/moonlight-ultimate/releases/download/android-12.2-ultimate.16/Luar-Play.apk"));
        assertFalse(UltimateUpdateChecker.isAllowedDownloadUrl(
                "https://evil.example.com/Luar-Play.apk"));
        assertFalse(UltimateUpdateChecker.isAllowedDownloadUrl(
                "https://github.com.evil.example/Luar-Play.apk"));
        assertFalse(UltimateUpdateChecker.isAllowedDownloadUrl(null));
        assertFalse(UltimateUpdateChecker.isAllowedDownloadUrl("not-a-url"));
    }

    @Test
    public void parsesSha256Digests() {
        String valid = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
        assertEquals(valid, UltimateUpdateChecker.parseSha256Digest("sha256:" + valid));
        assertEquals(valid, UltimateUpdateChecker.parseSha256Digest("SHA256:" + valid.toUpperCase()));
        assertEquals(valid, UltimateUpdateChecker.parseSha256Digest(valid));
        assertEquals("", UltimateUpdateChecker.parseSha256Digest("sha256:short"));
        assertEquals("", UltimateUpdateChecker.parseSha256Digest("sha256:" + valid.substring(0, 63) + "z"));
        assertEquals("", UltimateUpdateChecker.parseSha256Digest(null));
    }
}
