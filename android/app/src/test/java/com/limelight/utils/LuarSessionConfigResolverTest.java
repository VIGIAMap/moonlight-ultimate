package com.limelight.utils;

import com.limelight.preferences.PreferenceConfiguration;

import org.junit.Test;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

public class LuarSessionConfigResolverTest {

    private static LuarHardwareProbe.HardwareSnapshot highEndSnapshot() {
        long mb = 1024L * 1024L;
        return new LuarHardwareProbe.HardwareSnapshot(
                LuarHardwareProbe.parseCpuInfo(8, new String[] { "arm64-v8a" }),
                LuarHardwareProbe.parseRamInfo(12288L * mb, 6000L * mb, false, false),
                new LuarHardwareProbe.DisplayInfo(3120, 1440, 120, 60,
                        LuarHardwareProbe.parseHdrCapabilities(new int[] { LuarHardwareProbe.HDR_TYPE_HDR10 }, false)),
                new LuarHardwareProbe.CodecInfo(LuarHardwareProbe.MIME_AVC, "c2.qti.avc.decoder", true, true, false, false, 3840, 2160, 120),
                new LuarHardwareProbe.CodecInfo(LuarHardwareProbe.MIME_HEVC, "c2.qti.hevc.decoder", true, true, false, true, 3840, 2160, 120),
                new LuarHardwareProbe.CodecInfo(LuarHardwareProbe.MIME_AV1, "c2.qti.av1.decoder", true, true, false, true, 3840, 2160, 120),
                0);
    }

    private static LuarHardwareProbe.HardwareSnapshot limitedSnapshot() {
        long mb = 1024L * 1024L;
        return new LuarHardwareProbe.HardwareSnapshot(
                LuarHardwareProbe.parseCpuInfo(4, new String[] { "armeabi-v7a" }),
                LuarHardwareProbe.parseRamInfo(2048L * mb, 700L * mb, true, true),
                new LuarHardwareProbe.DisplayInfo(1280, 720, 60, 60,
                        LuarHardwareProbe.parseHdrCapabilities(new int[0], false)),
                new LuarHardwareProbe.CodecInfo(LuarHardwareProbe.MIME_AVC, "OMX.vendor.avc", true, true, false, false, 1280, 720, 60),
                LuarHardwareProbe.CodecInfo.unavailable(LuarHardwareProbe.MIME_HEVC),
                LuarHardwareProbe.CodecInfo.unavailable(LuarHardwareProbe.MIME_AV1),
                0);
    }

    @Test
    public void appliesAdaptiveProfileWhenUserHasNoExplicitPreferences() {
        LuarSessionConfigResolver.ResolvedSessionConfig high = LuarSessionConfigResolver.resolve(
                1280, 720, 60, 10000, PreferenceConfiguration.FormatOption.AUTO, false, false,
                false, 0, highEndSnapshot());
        assertEquals(2560, high.width);
        assertEquals(1440, high.height);
        assertEquals(120, high.fps);
        assertTrue(high.enableHdr);
        assertEquals(PreferenceConfiguration.FormatOption.AUTO, high.videoFormat);

        LuarSessionConfigResolver.ResolvedSessionConfig low = LuarSessionConfigResolver.resolve(
                1920, 1080, 60, 20000, PreferenceConfiguration.FormatOption.AUTO, true, false,
                false, 0, limitedSnapshot());
        assertEquals(1280, low.width);
        assertEquals(720, low.height);
        assertFalse(low.enableHdr);
        assertEquals(PreferenceConfiguration.FormatOption.FORCE_H264, low.videoFormat);
    }

    @Test
    public void preservesValidExplicitUserPreferences() {
        LuarSessionConfigResolver.ResolvedSessionConfig res = LuarSessionConfigResolver.resolve(
                1920, 1080, 120, 25000, PreferenceConfiguration.FormatOption.FORCE_HEVC, true, false,
                true, 0, highEndSnapshot());
        assertEquals(1920, res.width);
        assertEquals(1080, res.height);
        assertEquals(120, res.fps);
        assertEquals(25000, res.bitrateKbps);
        assertEquals(PreferenceConfiguration.FormatOption.FORCE_HEVC, res.videoFormat);
        assertTrue(res.enableHdr);
        assertFalse(res.fallbackApplied);
    }

    @Test
    public void triggersSafeFallbackAfterRepeatedDecoderCrashes() {
        LuarSessionConfigResolver.ResolvedSessionConfig res = LuarSessionConfigResolver.resolve(
                3840, 2160, 120, 50000, PreferenceConfiguration.FormatOption.FORCE_AV1, true, true,
                true, 2, highEndSnapshot());
        assertTrue(res.fallbackApplied);
        assertEquals(PreferenceConfiguration.FormatOption.FORCE_H264, res.videoFormat);
        assertFalse(res.enableHdr);
        assertTrue(res.width <= 1280);
        assertTrue(res.bitrateKbps <= LuarSessionConfigResolver.CRASH_FALLBACK_MAX_BITRATE_KBPS);
    }

    @Test
    public void fallsBackUnavailableCodecsClampsLimitsAndDisablesUnsupportedHdr() {
        LuarSessionConfigResolver.ResolvedSessionConfig res = LuarSessionConfigResolver.resolve(
                3840, 2160, 120, 40000, PreferenceConfiguration.FormatOption.FORCE_AV1, true, false,
                true, 0, limitedSnapshot());
        assertTrue(res.fallbackApplied);
        assertEquals(PreferenceConfiguration.FormatOption.FORCE_H264, res.videoFormat);
        assertEquals(1280, res.width);
        assertEquals(720, res.height);
        assertEquals(60, res.fps);
        assertFalse(res.enableHdr);

        // Unlocked FPS keeps user target above display refresh if codec supports it.
        LuarHardwareProbe.HardwareSnapshot snap60Hz120Codec = new LuarHardwareProbe.HardwareSnapshot(
                highEndSnapshot().cpu,
                highEndSnapshot().ram,
                new LuarHardwareProbe.DisplayInfo(1920, 1080, 60, 60,
                        LuarHardwareProbe.parseHdrCapabilities(new int[0], false)),
                highEndSnapshot().avc,
                highEndSnapshot().hevc,
                highEndSnapshot().av1,
                0);
        LuarSessionConfigResolver.ResolvedSessionConfig unlocked = LuarSessionConfigResolver.resolve(
                1920, 1080, 120, 20000, PreferenceConfiguration.FormatOption.FORCE_HEVC, true, true,
                true, 0, snap60Hz120Codec);
        assertEquals(120, unlocked.fps);
        assertFalse(unlocked.enableHdr);
    }

    @Test
    public void handlesNullSnapshotSafely() {
        LuarSessionConfigResolver.ResolvedSessionConfig res = LuarSessionConfigResolver.resolve(
                1920, 1080, 60, 15000, PreferenceConfiguration.FormatOption.AUTO, false, false,
                true, 0, null);
        assertEquals(1920, res.width);
        assertEquals(1080, res.height);
        assertEquals(60, res.fps);
        assertFalse(res.fallbackApplied);
    }
}
