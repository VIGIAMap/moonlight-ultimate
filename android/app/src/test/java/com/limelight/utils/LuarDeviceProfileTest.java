package com.limelight.utils;

import org.junit.Test;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

public class LuarDeviceProfileTest {

    @Test
    public void classifiesTiersAndRespectsThermalThrottling() {
        LuarDeviceProfile.DeviceCapabilities lowRam = new LuarDeviceProfile.DeviceCapabilities(
                2048, true, 4, 1280, 720, 60, false, false, false, 0);
        assertEquals(LuarDeviceProfile.DeviceTier.LOW_END, LuarDeviceProfile.classifyTier(lowRam));
        LuarDeviceProfile.RecommendedStreamConfig lowCfg = LuarDeviceProfile.recommendConfig(lowRam);
        assertTrue(lowCfg.conservativeBuffers);
        assertEquals(1280, lowCfg.width);
        assertFalse(lowCfg.enableHdr);

        LuarDeviceProfile.DeviceCapabilities mid = new LuarDeviceProfile.DeviceCapabilities(
                6144, false, 8, 2400, 1080, 60, true, false, false, 0);
        assertEquals(LuarDeviceProfile.DeviceTier.MID_RANGE, LuarDeviceProfile.classifyTier(mid));

        LuarDeviceProfile.DeviceCapabilities high = new LuarDeviceProfile.DeviceCapabilities(
                12288, false, 8, 3120, 1440, 120, true, true, true, 0);
        assertEquals(LuarDeviceProfile.DeviceTier.HIGH_END, LuarDeviceProfile.classifyTier(high));
        LuarDeviceProfile.RecommendedStreamConfig highCfg = LuarDeviceProfile.recommendConfig(high);
        assertEquals(LuarDeviceProfile.CodecChoice.AV1, highCfg.preferredCodec);
        assertEquals(120, highCfg.fps);
        assertTrue(highCfg.enableHdr);

        // Severe thermal throttling downgrades cleanly to protect stability.
        LuarDeviceProfile.DeviceCapabilities hot = new LuarDeviceProfile.DeviceCapabilities(
                12288, false, 8, 3120, 1440, 120, true, true, true, 3);
        assertEquals(LuarDeviceProfile.DeviceTier.LOW_END, LuarDeviceProfile.classifyTier(hot));
    }

    @Test
    public void codecSelectorBreaksFailureLoopsCleanly() {
        LuarDeviceProfile.CodecSelector sel = new LuarDeviceProfile.CodecSelector(2);
        assertEquals(LuarDeviceProfile.CodecChoice.AV1,
                sel.select(true, true, true, true, true, true, true));

        sel.recordFailure(LuarDeviceProfile.CodecChoice.AV1);
        assertEquals(LuarDeviceProfile.CodecChoice.HEVC,
                sel.select(true, true, true, true, true, true, true));

        sel.recordFailure(LuarDeviceProfile.CodecChoice.HEVC);
        assertEquals(LuarDeviceProfile.CodecChoice.H264,
                sel.select(true, true, true, true, true, true, true));

        sel.recordFailure(LuarDeviceProfile.CodecChoice.H264);
        assertEquals(LuarDeviceProfile.CodecChoice.NONE,
                sel.select(true, true, true, true, true, true, true));
    }

    @Test
    public void reconnectBackoffCapsAndStops() {
        assertEquals(1000, LuarDeviceProfile.computeReconnectBackoffMs(0, 6));
        assertEquals(2000, LuarDeviceProfile.computeReconnectBackoffMs(1, 6));
        assertEquals(4000, LuarDeviceProfile.computeReconnectBackoffMs(2, 6));
        assertEquals(15000, LuarDeviceProfile.computeReconnectBackoffMs(5, 6));
        assertEquals(-1, LuarDeviceProfile.computeReconnectBackoffMs(6, 6));
        assertEquals(-1, LuarDeviceProfile.computeReconnectBackoffMs(-1, 6));
    }
}
