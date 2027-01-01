package com.limelight.utils;

import org.junit.Test;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

public class LuarHardwareProbeTest {

    @Test
    public void parsesCpuAndAbiInfoSafely() {
        LuarHardwareProbe.CpuInfo arm64 = LuarHardwareProbe.parseCpuInfo(
                8, new String[] { "arm64-v8a", "armeabi-v7a" });
        assertEquals(8, arm64.cores);
        assertEquals("arm64-v8a", arm64.primaryAbi);
        assertTrue(arm64.is64Bit);
        assertEquals(2, arm64.supportedAbis.length);

        LuarHardwareProbe.CpuInfo arm32 = LuarHardwareProbe.parseCpuInfo(
                4, new String[] { "armeabi-v7a" });
        assertFalse(arm32.is64Bit);
        assertEquals("armeabi-v7a", arm32.primaryAbi);

        LuarHardwareProbe.CpuInfo unknown = LuarHardwareProbe.parseCpuInfo(0, null);
        assertEquals(LuarHardwareProbe.UNKNOWN_INT, unknown.cores);
        assertEquals(LuarHardwareProbe.UNKNOWN_STR, unknown.primaryAbi);
        assertFalse(unknown.is64Bit);
        assertEquals(0, unknown.supportedAbis.length);
    }

    @Test
    public void parsesRamInfoAndClampsCorruptAvailability() {
        long mb = 1024L * 1024L;
        LuarHardwareProbe.RamInfo ok = LuarHardwareProbe.parseRamInfo(
                8192L * mb, 3500L * mb, false, false);
        assertEquals(8192L, ok.totalRamMb);
        assertEquals(3500L, ok.availableRamMb);
        assertFalse(ok.lowMemory);

        LuarHardwareProbe.RamInfo clamped = LuarHardwareProbe.parseRamInfo(
                4096L * mb, 9000L * mb, true, true);
        assertEquals(4096L, clamped.totalRamMb);
        assertEquals(4096L, clamped.availableRamMb);
        assertTrue(clamped.lowMemory);
        assertTrue(clamped.isLowRamDevice);

        LuarHardwareProbe.RamInfo missing = LuarHardwareProbe.parseRamInfo(0L, -1L, false, false);
        assertEquals(LuarHardwareProbe.UNKNOWN_LONG, missing.totalRamMb);
        assertEquals(LuarHardwareProbe.UNKNOWN_LONG, missing.availableRamMb);
    }

    @Test
    public void selectsBestDisplayModeAndFallsBackCleanly() {
        int[][] modes = new int[][] {
                { 1080, 2340, 60000 },
                { 1440, 3120, 60000 },
                { 1440, 3120, 120000 },
                null,
                { -1, 720, 90000 }
        };
        int[] best = LuarHardwareProbe.selectBestDisplayMetrics(modes, 1080, 2340, 60f);
        assertEquals(1440, best[0]);
        assertEquals(3120, best[1]);
        assertEquals(120, best[2]);
        assertEquals(60, best[3]);

        int[] fallback = LuarHardwareProbe.selectBestDisplayMetrics(null, 0, 0, 0f);
        assertEquals(LuarHardwareProbe.UNKNOWN_INT, fallback[0]);
        assertEquals(LuarHardwareProbe.UNKNOWN_INT, fallback[1]);
        assertEquals(LuarHardwareProbe.UNKNOWN_INT, fallback[2]);
        assertEquals(LuarHardwareProbe.UNKNOWN_INT, fallback[3]);
    }

    @Test
    public void parsesHdrCapabilitiesAndBrokenFirmwareOverride() {
        LuarHardwareProbe.HdrInfo hdr = LuarHardwareProbe.parseHdrCapabilities(
                new int[] { LuarHardwareProbe.HDR_TYPE_HDR10, LuarHardwareProbe.HDR_TYPE_HLG }, false);
        assertTrue(hdr.hdrKnown);
        assertTrue(hdr.hdr10Supported);
        assertTrue(hdr.hlgSupported);
        assertFalse(hdr.hdr10PlusSupported);
        assertFalse(hdr.dolbyVisionSupported);

        LuarHardwareProbe.HdrInfo broken = LuarHardwareProbe.parseHdrCapabilities(
                new int[] { LuarHardwareProbe.HDR_TYPE_HDR10 }, true);
        assertTrue(broken.hdrKnown);
        assertFalse(broken.hdr10Supported);

        LuarHardwareProbe.HdrInfo unknown = LuarHardwareProbe.parseHdrCapabilities(null, false);
        assertFalse(unknown.hdrKnown);
        assertFalse(unknown.hdr10Supported);
    }

    @Test
    public void classifiesCodecsAndPrefersHardwareWithHdr10() {
        assertTrue(LuarHardwareProbe.isSoftwareCodecName("OMX.google.h264.decoder"));
        assertTrue(LuarHardwareProbe.isSoftwareCodecName("c2.android.hevc.decoder"));
        assertFalse(LuarHardwareProbe.isSoftwareCodecName("c2.qti.av1.decoder"));

        assertTrue(LuarHardwareProbe.codecProfileSupportsHdr10(
                LuarHardwareProbe.MIME_HEVC, new int[] { LuarHardwareProbe.PROFILE_HDR10 }));
        assertTrue(LuarHardwareProbe.codecProfileSupportsHdr10(
                LuarHardwareProbe.MIME_AV1, new int[] { LuarHardwareProbe.PROFILE_HDR10_PLUS }));
        assertFalse(LuarHardwareProbe.codecProfileSupportsHdr10(
                LuarHardwareProbe.MIME_AVC, new int[] { LuarHardwareProbe.PROFILE_HDR10 }));

        LuarHardwareProbe.CodecInfo sw = new LuarHardwareProbe.CodecInfo(
                LuarHardwareProbe.MIME_HEVC, "c2.android.hevc.decoder", true, false, true, true, 3840, 2160, 60);
        LuarHardwareProbe.CodecInfo hwSdr = new LuarHardwareProbe.CodecInfo(
                LuarHardwareProbe.MIME_HEVC, "c2.qti.hevc.decoder", true, true, false, false, 3840, 2160, 60);
        LuarHardwareProbe.CodecInfo hwHdr = new LuarHardwareProbe.CodecInfo(
                LuarHardwareProbe.MIME_HEVC, "c2.qti.hevc.decoder.hdr", true, true, false, true, 3840, 2160, 120);

        assertEquals(hwSdr, LuarHardwareProbe.choosePreferredCodec(sw, hwSdr));
        assertEquals(hwHdr, LuarHardwareProbe.choosePreferredCodec(hwSdr, hwHdr));
    }

    @Test
    public void buildsHonestSnapshotSummaryAndCapabilities() {
        long mb = 1024L * 1024L;
        LuarHardwareProbe.HardwareSnapshot snap = new LuarHardwareProbe.HardwareSnapshot(
                LuarHardwareProbe.parseCpuInfo(8, new String[] { "arm64-v8a" }),
                LuarHardwareProbe.parseRamInfo(12288L * mb, 6000L * mb, false, false),
                new LuarHardwareProbe.DisplayInfo(3120, 1440, 120, 60,
                        LuarHardwareProbe.parseHdrCapabilities(new int[] { LuarHardwareProbe.HDR_TYPE_HDR10 }, false)),
                new LuarHardwareProbe.CodecInfo(LuarHardwareProbe.MIME_AVC, "c2.qti.avc.decoder", true, true, false, false, 3840, 2160, 120),
                new LuarHardwareProbe.CodecInfo(LuarHardwareProbe.MIME_HEVC, "c2.qti.hevc.decoder", true, true, false, true, 3840, 2160, 120),
                new LuarHardwareProbe.CodecInfo(LuarHardwareProbe.MIME_AV1, "c2.qti.av1.decoder", true, true, false, true, 3840, 2160, 120),
                0);

        LuarDeviceProfile.DeviceCapabilities caps = snap.toDeviceCapabilities();
        assertTrue(caps.supportsHevcHw);
        assertTrue(caps.supportsAv1Hw);
        assertTrue(caps.supportsHdr);
        assertEquals(6000L, caps.availableRamMb);
        assertEquals("arm64-v8a", caps.primaryAbi);
        assertTrue(caps.is64Bit);
        assertEquals(LuarDeviceProfile.DeviceTier.HIGH_END, LuarDeviceProfile.classifyTier(caps));
        assertTrue(snap.formatDiagnosticSummary().contains("AV1:HW+HDR10"));

        LuarHardwareProbe.HardwareSnapshot empty = new LuarHardwareProbe.HardwareSnapshot(
                null, null, null, null, null, null, LuarHardwareProbe.UNKNOWN_INT);
        assertTrue(empty.formatDiagnosticSummary().contains("unknown"));
    }
}
