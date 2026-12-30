package com.limelight.preferences;

import org.junit.Test;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;

public class LuarNetworkProfilesTest {

    @Test
    public void computeMedian_handlesOddEvenUnsortedAndInvalidSamples() {
        assertEquals(-1L, LuarNetworkProfiles.computeMedian(null));
        assertEquals(-1L, LuarNetworkProfiles.computeMedian(new long[0]));
        assertEquals(-1L, LuarNetworkProfiles.computeMedian(new long[] { -1L, -5L }));
        assertEquals(8L, LuarNetworkProfiles.computeMedian(new long[] { 20L, 3L, 8L }));
        assertEquals(6L, LuarNetworkProfiles.computeMedian(new long[] { 10L, 2L, 8L, 4L }));
        assertEquals(7L, LuarNetworkProfiles.computeMedian(new long[] { -1L, 12L, 2L, -1L }));
    }

    @Test
    public void computeJitter_handlesSteadyVaryingAndSingleSamples() {
        assertEquals(0L, LuarNetworkProfiles.computeJitter(null));
        assertEquals(0L, LuarNetworkProfiles.computeJitter(new long[] { 5L }));
        assertEquals(0L, LuarNetworkProfiles.computeJitter(new long[] { 4L, 4L, 4L, 4L }));
        assertEquals(4L, LuarNetworkProfiles.computeJitter(new long[] { 2L, 6L, 2L, 6L }));
        assertEquals(3L, LuarNetworkProfiles.computeJitter(new long[] { 1L, -1L, 4L, 7L }));
    }

    @Test
    public void recommendPresetForLatency_matchesAllBands() {
        assertEquals(LuarQuickPresets.ID_MOBILE,
                LuarNetworkProfiles.recommendPresetForLatency(2L, 0L, true));
        assertEquals(LuarQuickPresets.ID_COMPETITIVE,
                LuarNetworkProfiles.recommendPresetForLatency(3L, 1L, false));
        assertEquals(LuarQuickPresets.ID_COMPETITIVE,
                LuarNetworkProfiles.recommendPresetForLatency(4L, 2L, false));
        assertEquals(LuarQuickPresets.ID_PORTABLE,
                LuarNetworkProfiles.recommendPresetForLatency(4L, 4L, false));
        assertEquals(LuarQuickPresets.ID_PORTABLE,
                LuarNetworkProfiles.recommendPresetForLatency(12L, 5L, false));
        assertEquals(LuarQuickPresets.ID_MOBILE,
                LuarNetworkProfiles.recommendPresetForLatency(15L, 7L, false));
        assertEquals(LuarQuickPresets.ID_MOBILE,
                LuarNetworkProfiles.recommendPresetForLatency(28L, 3L, false));
        assertEquals(LuarQuickPresets.ID_PORTABLE,
                LuarNetworkProfiles.recommendPresetForLatency(-1L, 0L, false));
    }

    @Test
    public void resolveZoneSwitchPreset_switchesOnlyOnActualZoneChange() {
        assertNull(LuarNetworkProfiles.resolveZoneSwitchPreset(
                null, LuarNetworkProfiles.ZONE_HOME, null, null));
        assertNull(LuarNetworkProfiles.resolveZoneSwitchPreset(
                "", LuarNetworkProfiles.ZONE_AWAY, null, null));
        assertNull(LuarNetworkProfiles.resolveZoneSwitchPreset(
                LuarNetworkProfiles.ZONE_HOME, LuarNetworkProfiles.ZONE_HOME,
                LuarQuickPresets.ID_COMPETITIVE, LuarQuickPresets.ID_MOBILE));

        assertEquals(LuarQuickPresets.ID_MOBILE,
                LuarNetworkProfiles.resolveZoneSwitchPreset(
                        LuarNetworkProfiles.ZONE_HOME, LuarNetworkProfiles.ZONE_AWAY,
                        LuarQuickPresets.ID_COMPETITIVE, null));
        assertEquals(LuarQuickPresets.ID_PORTABLE,
                LuarNetworkProfiles.resolveZoneSwitchPreset(
                        LuarNetworkProfiles.ZONE_HOME, LuarNetworkProfiles.ZONE_AWAY,
                        LuarQuickPresets.ID_COMPETITIVE, LuarQuickPresets.ID_PORTABLE));
        assertEquals(LuarQuickPresets.ID_PORTABLE,
                LuarNetworkProfiles.resolveZoneSwitchPreset(
                        LuarNetworkProfiles.ZONE_AWAY, LuarNetworkProfiles.ZONE_HOME,
                        null, LuarQuickPresets.ID_MOBILE));
        assertEquals(LuarQuickPresets.ID_TV4K,
                LuarNetworkProfiles.resolveZoneSwitchPreset(
                        LuarNetworkProfiles.ZONE_AWAY, LuarNetworkProfiles.ZONE_HOME,
                        LuarQuickPresets.ID_TV4K, LuarQuickPresets.ID_MOBILE));
        assertEquals(LuarQuickPresets.ID_PORTABLE,
                LuarNetworkProfiles.resolveZoneSwitchPreset(
                        LuarNetworkProfiles.ZONE_AWAY, LuarNetworkProfiles.ZONE_HOME,
                        "invalid-preset", LuarQuickPresets.ID_MOBILE));
    }
}
