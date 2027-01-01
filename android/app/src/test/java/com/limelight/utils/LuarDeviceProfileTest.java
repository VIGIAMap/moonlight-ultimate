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

        // Moderate thermal throttling (2) prevents HIGH_END without forcing LOW_END.
        LuarDeviceProfile.DeviceCapabilities warm = new LuarDeviceProfile.DeviceCapabilities(
                12288, false, 8, 3120, 1440, 120, true, true, true, 2,
                5000L, "arm64-v8a", true, true, 3840, 2160, 120);
        assertEquals(LuarDeviceProfile.DeviceTier.MID_RANGE, LuarDeviceProfile.classifyTier(warm));

        // Low free RAM drops tier to LOW_END even when total RAM is large.
        LuarDeviceProfile.DeviceCapabilities starved = new LuarDeviceProfile.DeviceCapabilities(
                8192, false, 8, 2400, 1080, 120, true, false, false, 0,
                512L, "arm64-v8a", true, false, 1920, 1080, 60);
        assertEquals(LuarDeviceProfile.DeviceTier.LOW_END, LuarDeviceProfile.classifyTier(starved));

        // 32-bit constrained device classifies LOW_END.
        LuarDeviceProfile.DeviceCapabilities abi32 = new LuarDeviceProfile.DeviceCapabilities(
                3072, false, 8, 1280, 720, 60, false, false, false, 0,
                1200L, "armeabi-v7a", false, false, 1280, 720, 60);
        assertEquals(LuarDeviceProfile.DeviceTier.LOW_END, LuarDeviceProfile.classifyTier(abi32));
    }

    @Test
    public void respectsCodecLimitsDisplayLimitsAndHdrDecoderSupport() {
        // Codec capped at 854x480@30 must clamp recommendations and drop to LOW_END.
        LuarDeviceProfile.DeviceCapabilities limitedCodec = new LuarDeviceProfile.DeviceCapabilities(
                6144, false, 8, 1920, 1080, 60, false, false, false, 0,
                3000L, "arm64-v8a", true, false, 854, 480, 30);
        LuarDeviceProfile.RecommendedStreamConfig limitedCfg = LuarDeviceProfile.recommendConfig(limitedCodec);
        assertEquals(LuarDeviceProfile.DeviceTier.LOW_END, limitedCfg.tier);
        assertEquals(854, limitedCfg.width);
        assertEquals(480, limitedCfg.height);
        assertEquals(30, limitedCfg.fps);
        assertTrue(limitedCfg.conservativeBuffers);
        assertFalse(limitedCfg.enableHdr);

        // Display supports HDR10 but decoder does not -> HDR must stay off.
        LuarDeviceProfile.DeviceCapabilities noHdrDecoder = new LuarDeviceProfile.DeviceCapabilities(
                12288, false, 8, 3840, 2160, 60, true, false, true, 0,
                6000L, "arm64-v8a", true, false, 3840, 2160, 60);
        LuarDeviceProfile.RecommendedStreamConfig noHdrCfg = LuarDeviceProfile.recommendConfig(noHdrDecoder);
        assertEquals(LuarDeviceProfile.DeviceTier.HIGH_END, noHdrCfg.tier);
        assertEquals(3840, noHdrCfg.width);
        assertEquals(2160, noHdrCfg.height);
        assertEquals(60, noHdrCfg.fps);
        assertFalse(noHdrCfg.enableHdr);

        // Null snapshot and limited fallback remain safe and H.264/SDR.
        LuarDeviceProfile.RecommendedStreamConfig emptyCfg = LuarDeviceProfile.recommendForSnapshot(null);
        assertEquals(LuarDeviceProfile.DeviceTier.LOW_END, emptyCfg.tier);
        assertEquals(LuarDeviceProfile.CodecChoice.H264, emptyCfg.preferredCodec);
        assertFalse(emptyCfg.enableHdr);
        assertTrue(emptyCfg.conservativeBuffers);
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
