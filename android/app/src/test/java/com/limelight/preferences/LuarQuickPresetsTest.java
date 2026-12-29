package com.limelight.preferences;

import org.junit.Test;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

public class LuarQuickPresetsTest {

    @Test
    public void exposesFourExpectedPresetsAlignedWithDesktop() {
        LuarQuickPresets.Preset[] all = LuarQuickPresets.all();
        assertEquals(4, all.length);

        LuarQuickPresets.Preset mobile = LuarQuickPresets.findById(LuarQuickPresets.ID_MOBILE);
        assertNotNull(mobile);
        assertEquals("1280x720", mobile.resolution);
        assertEquals("60", mobile.fps);
        assertEquals(10000, mobile.bitrateKbps);
        assertFalse(mobile.enableHdr);
        assertEquals("latency", mobile.framePacing);

        LuarQuickPresets.Preset portable = LuarQuickPresets.findById(LuarQuickPresets.ID_PORTABLE);
        assertNotNull(portable);
        assertEquals("1920x1080", portable.resolution);
        assertEquals("60", portable.fps);
        assertEquals(20000, portable.bitrateKbps);
        assertFalse(portable.enableHdr);
        assertEquals("latency", portable.framePacing);

        LuarQuickPresets.Preset tv4k = LuarQuickPresets.findById(LuarQuickPresets.ID_TV4K);
        assertNotNull(tv4k);
        assertEquals("3840x2160", tv4k.resolution);
        assertEquals("60", tv4k.fps);
        assertEquals(50000, tv4k.bitrateKbps);
        assertTrue(tv4k.enableHdr);
        assertEquals("balanced", tv4k.framePacing);

        LuarQuickPresets.Preset competitive = LuarQuickPresets.findById(LuarQuickPresets.ID_COMPETITIVE);
        assertNotNull(competitive);
        assertEquals("1920x1080", competitive.resolution);
        assertEquals("120", competitive.fps);
        assertEquals(35000, competitive.bitrateKbps);
        assertFalse(competitive.enableHdr);
        assertEquals("latency", competitive.framePacing);

        assertNull(LuarQuickPresets.findById("unknown"));
        assertNull(LuarQuickPresets.findById(null));
    }

    @Test
    public void detectsMatchingPresetAndReturnsNullForCustomValues() {
        assertEquals(LuarQuickPresets.ID_MOBILE,
                LuarQuickPresets.detectActivePreset("1280x720", "60", 10000));
        assertEquals(LuarQuickPresets.ID_PORTABLE,
                LuarQuickPresets.detectActivePreset("1920x1080", "60", 20000));
        assertEquals(LuarQuickPresets.ID_TV4K,
                LuarQuickPresets.detectActivePreset("3840x2160", "60", 50000));
        assertEquals(LuarQuickPresets.ID_COMPETITIVE,
                LuarQuickPresets.detectActivePreset("1920x1080", "120", 35000));

        assertNull(LuarQuickPresets.detectActivePreset("1920x1080", "60", 25000));
        assertNull(LuarQuickPresets.detectActivePreset("2560x1440", "60", 20000));
        assertNull(LuarQuickPresets.detectActivePreset(null, "60", 10000));
        assertNull(LuarQuickPresets.detectActivePreset("1280x720", null, 10000));
    }

    @Test
    public void checksHdrVideoFormatAndUnlockFpsThresholds() {
        assertTrue(LuarQuickPresets.shouldSwitchVideoFormatForHdr("neverh265"));
        assertFalse(LuarQuickPresets.shouldSwitchVideoFormatForHdr("auto"));
        assertFalse(LuarQuickPresets.shouldSwitchVideoFormatForHdr("forceh265"));
        assertFalse(LuarQuickPresets.shouldSwitchVideoFormatForHdr("forceav1"));

        assertTrue(LuarQuickPresets.shouldUnlockFpsForDisplay(60f, 120));
        assertTrue(LuarQuickPresets.shouldUnlockFpsForDisplay(90f, 120));
        assertFalse(LuarQuickPresets.shouldUnlockFpsForDisplay(120f, 120));
        assertFalse(LuarQuickPresets.shouldUnlockFpsForDisplay(144f, 120));
        assertFalse(LuarQuickPresets.shouldUnlockFpsForDisplay(60f, 60));
        assertFalse(LuarQuickPresets.shouldUnlockFpsForDisplay(0f, 120));
    }
}
