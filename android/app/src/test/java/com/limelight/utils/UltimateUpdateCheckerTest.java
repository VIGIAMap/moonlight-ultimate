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
}
