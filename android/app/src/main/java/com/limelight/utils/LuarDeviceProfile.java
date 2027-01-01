package com.limelight.utils;

import android.app.ActivityManager;
import android.content.Context;
import android.os.Build;
import android.os.PowerManager;

/**
 * Capability-driven device profile helper for universal Android compatibility
 * (API 21+, zero AndroidX, no manufacturer/model hardcoding).
 */
public final class LuarDeviceProfile {
    public enum DeviceTier {
        LOW_END,
        MID_RANGE,
        HIGH_END
    }

    public enum CodecChoice {
        NONE,
        H264,
        HEVC,
        AV1
    }

    public static final class DeviceCapabilities {
        public final long totalRamMb;
        public final long availableRamMb;
        public final boolean isLowRamDevice;
        public final int cpuCores;
        public final String primaryAbi;
        public final boolean is64Bit;
        public final int screenWidth;
        public final int screenHeight;
        public final int refreshHz;
        public final boolean supportsHevcHw;
        public final boolean supportsAv1Hw;
        public final boolean supportsHdr;
        public final boolean decoderSupportsHdr10;
        public final int maxCodecWidth;
        public final int maxCodecHeight;
        public final int maxCodecFps;
        public final int thermalStatus;

        public DeviceCapabilities(long totalRamMb,
                                  boolean isLowRamDevice,
                                  int cpuCores,
                                  int screenWidth,
                                  int screenHeight,
                                  int refreshHz,
                                  boolean supportsHevcHw,
                                  boolean supportsAv1Hw,
                                  boolean supportsHdr,
                                  int thermalStatus) {
            this(totalRamMb, isLowRamDevice, cpuCores, screenWidth, screenHeight, refreshHz,
                    supportsHevcHw, supportsAv1Hw, supportsHdr, thermalStatus,
                    -1L, "unknown", false, supportsHdr, -1, -1, -1);
        }

        public DeviceCapabilities(long totalRamMb,
                                  boolean isLowRamDevice,
                                  int cpuCores,
                                  int screenWidth,
                                  int screenHeight,
                                  int refreshHz,
                                  boolean supportsHevcHw,
                                  boolean supportsAv1Hw,
                                  boolean supportsHdr,
                                  int thermalStatus,
                                  long availableRamMb,
                                  String primaryAbi,
                                  boolean is64Bit,
                                  boolean decoderSupportsHdr10,
                                  int maxCodecWidth,
                                  int maxCodecHeight,
                                  int maxCodecFps) {
            this.totalRamMb = Math.max(0L, totalRamMb);
            this.availableRamMb = availableRamMb;
            this.isLowRamDevice = isLowRamDevice;
            this.cpuCores = Math.max(1, cpuCores);
            this.primaryAbi = primaryAbi == null || primaryAbi.isEmpty() ? "unknown" : primaryAbi;
            this.is64Bit = is64Bit;
            this.screenWidth = Math.max(0, screenWidth);
            this.screenHeight = Math.max(0, screenHeight);
            this.refreshHz = Math.max(30, refreshHz);
            this.supportsHevcHw = supportsHevcHw;
            this.supportsAv1Hw = supportsAv1Hw;
            this.supportsHdr = supportsHdr;
            this.decoderSupportsHdr10 = decoderSupportsHdr10;
            this.maxCodecWidth = maxCodecWidth;
            this.maxCodecHeight = maxCodecHeight;
            this.maxCodecFps = maxCodecFps;
            this.thermalStatus = thermalStatus;
        }
    }

    public static final class RecommendedStreamConfig {
        public final DeviceTier tier;
        public final int width;
        public final int height;
        public final int fps;
        public final int bitrateKbps;
        public final CodecChoice preferredCodec;
        public final boolean enableHdr;
        public final boolean conservativeBuffers;

        public RecommendedStreamConfig(DeviceTier tier,
                                       int width,
                                       int height,
                                       int fps,
                                       int bitrateKbps,
                                       CodecChoice preferredCodec,
                                       boolean enableHdr,
                                       boolean conservativeBuffers) {
            this.tier = tier;
            this.width = width;
            this.height = height;
            this.fps = fps;
            this.bitrateKbps = bitrateKbps;
            this.preferredCodec = preferredCodec;
            this.enableHdr = enableHdr;
            this.conservativeBuffers = conservativeBuffers;
        }
    }

    /**
     * Stateful codec selector with per-codec circuit breaker to avoid infinite
     * decoder restart loops when a hardware codec fails at runtime.
     */
    public static final class CodecSelector {
        private final int maxFailuresPerCodec;
        private int av1Failures;
        private int hevcFailures;
        private int h264Failures;

        public CodecSelector(int maxFailuresPerCodec) {
            this.maxFailuresPerCodec = Math.max(1, maxFailuresPerCodec);
        }

        public CodecChoice select(boolean hostAv1, boolean clientAv1Hw,
                                  boolean hostHevc, boolean clientHevcHw,
                                  boolean hostH264, boolean clientH264Hw,
                                  boolean allowSoftwareFallback) {
            if (hostAv1 && clientAv1Hw && av1Failures < maxFailuresPerCodec) {
                return CodecChoice.AV1;
            }
            if (hostHevc && clientHevcHw && hevcFailures < maxFailuresPerCodec) {
                return CodecChoice.HEVC;
            }
            if (hostH264 && clientH264Hw && h264Failures < maxFailuresPerCodec) {
                return CodecChoice.H264;
            }
            if (allowSoftwareFallback) {
                if (hostH264 && h264Failures < maxFailuresPerCodec) {
                    return CodecChoice.H264;
                }
                if (hostHevc && hevcFailures < maxFailuresPerCodec) {
                    return CodecChoice.HEVC;
                }
                if (hostAv1 && av1Failures < maxFailuresPerCodec) {
                    return CodecChoice.AV1;
                }
            }
            return CodecChoice.NONE;
        }

        public void recordFailure(CodecChoice failed) {
            if (failed == CodecChoice.AV1) {
                av1Failures = Math.max(av1Failures + 1, maxFailuresPerCodec);
            } else if (failed == CodecChoice.HEVC) {
                hevcFailures = Math.max(hevcFailures + 1, maxFailuresPerCodec);
            } else if (failed == CodecChoice.H264) {
                h264Failures = Math.max(h264Failures + 1, maxFailuresPerCodec);
            }
        }
    }

    private LuarDeviceProfile() {
    }

    private static final int[][] RESOLUTION_LADDER = new int[][] {
            { 3840, 2160 },
            { 2560, 1440 },
            { 1920, 1080 },
            { 1280, 720 },
            { 854, 480 },
            { 640, 360 }
    };

    private static int[] clampResolution(int targetW, int targetH, int maxW, int maxH) {
        int capW = maxW > 0 ? Math.min(targetW, maxW) : targetW;
        int capH = maxH > 0 ? Math.min(targetH, maxH) : targetH;
        for (int[] res : RESOLUTION_LADDER) {
            if (res[0] <= capW && res[1] <= capH) {
                return res;
            }
        }
        return RESOLUTION_LADDER[RESOLUTION_LADDER.length - 1];
    }

    private static int computeEffectiveMaxWidth(DeviceCapabilities caps) {
        if (caps == null) {
            return 1280;
        }
        int maxW = -1;
        if (caps.screenWidth > 0 && caps.screenHeight > 0) {
            maxW = Math.max(caps.screenWidth, caps.screenHeight);
        }
        if (caps.maxCodecWidth > 0) {
            maxW = maxW > 0 ? Math.min(maxW, caps.maxCodecWidth) : caps.maxCodecWidth;
        }
        return maxW;
    }

    private static int computeEffectiveMaxHeight(DeviceCapabilities caps) {
        if (caps == null) {
            return 720;
        }
        int maxH = -1;
        if (caps.screenWidth > 0 && caps.screenHeight > 0) {
            maxH = Math.min(caps.screenWidth, caps.screenHeight);
        }
        if (caps.maxCodecHeight > 0) {
            maxH = maxH > 0 ? Math.min(maxH, caps.maxCodecHeight) : caps.maxCodecHeight;
        }
        return maxH;
    }

    private static int computeEffectiveMaxHz(DeviceCapabilities caps) {
        if (caps == null) {
            return 60;
        }
        int maxHz = caps.refreshHz > 0 ? caps.refreshHz : 60;
        if (caps.maxCodecFps > 0) {
            maxHz = Math.min(maxHz, caps.maxCodecFps);
        }
        return Math.max(30, maxHz);
    }

    public static DeviceTier classifyTier(DeviceCapabilities caps) {
        if (caps == null) {
            return DeviceTier.LOW_END;
        }
        boolean hasKnownAbi = caps.primaryAbi != null && !"unknown".equals(caps.primaryAbi);
        // Conservative LOW_END triggers: low RAM, limited free memory, few cores,
        // severe/critical thermal throttling, 32-bit constrained RAM, or sub-1080p codec.
        if (caps.isLowRamDevice
                || (caps.totalRamMb > 0 && caps.totalRamMb < 3584)
                || (caps.availableRamMb >= 0 && caps.availableRamMb < 768)
                || caps.cpuCores <= 4
                || caps.thermalStatus >= 3
                || (!caps.is64Bit && hasKnownAbi && caps.totalRamMb > 0 && caps.totalRamMb < 4096)
                || (caps.maxCodecHeight > 0 && caps.maxCodecHeight < 1080)) {
            return DeviceTier.LOW_END;
        }
        // HIGH_END requires ample RAM, 8+ cores, HW HEVC/AV1, no moderate+ throttling,
        // enough free RAM, and 64-bit ABI when known (legacy 10-arg constructor stays compatible).
        if (caps.totalRamMb >= 7168
                && caps.cpuCores >= 8
                && (caps.supportsHevcHw || caps.supportsAv1Hw)
                && caps.thermalStatus < 2
                && (caps.availableRamMb < 0 || caps.availableRamMb >= 1536)
                && (caps.is64Bit || !hasKnownAbi)) {
            return DeviceTier.HIGH_END;
        }
        return DeviceTier.MID_RANGE;
    }

    public static RecommendedStreamConfig recommendConfig(DeviceCapabilities caps) {
        if (caps == null) {
            return fallbackConfigForLimitedDevice(null);
        }

        DeviceTier tier = classifyTier(caps);
        CodecChoice codec = CodecChoice.H264;
        if (caps.supportsAv1Hw) {
            codec = CodecChoice.AV1;
        } else if (caps.supportsHevcHw) {
            codec = CodecChoice.HEVC;
        }

        int maxW = computeEffectiveMaxWidth(caps);
        int maxH = computeEffectiveMaxHeight(caps);
        int maxHz = computeEffectiveMaxHz(caps);

        if (tier == DeviceTier.LOW_END) {
            int[] res = clampResolution(1280, 720, maxW, maxH);
            int fps = (maxHz < 50 || caps.thermalStatus >= 4) ? 30 : 60;
            int bitrate = res[1] >= 720 ? 8000 : (res[1] >= 480 ? 5500 : 4000);
            if (fps <= 30) {
                bitrate = Math.max(4000, Math.round(bitrate * 0.75f));
            }
            CodecChoice lowCodec = caps.supportsHevcHw ? CodecChoice.HEVC : CodecChoice.H264;
            return new RecommendedStreamConfig(
                    tier, res[0], res[1], fps, bitrate, lowCodec, false, true);
        }

        if (tier == DeviceTier.HIGH_END) {
            int targetW = (maxW >= 3840 && maxH >= 2160) ? 3840 : ((maxW >= 2560 && maxH >= 1440) ? 2560 : 1920);
            int targetH = targetW == 3840 ? 2160 : (targetW == 2560 ? 1440 : 1080);
            int[] res = clampResolution(targetW, targetH, maxW, maxH);
            int fps = maxHz >= 120 ? 120 : (maxHz >= 90 ? 90 : (maxHz >= 50 ? 60 : 30));
            int bitrate = res[1] >= 2160 ? 50000 : (res[1] >= 1440 ? 35000 : 22000);
            boolean hdr = caps.supportsHdr && caps.decoderSupportsHdr10
                    && (caps.supportsHevcHw || caps.supportsAv1Hw);
            return new RecommendedStreamConfig(
                    tier, res[0], res[1], fps, bitrate, codec, hdr, false);
        }

        int[] res = clampResolution(1920, 1080, maxW, maxH);
        int fps = maxHz >= 50 ? 60 : 30;
        int bitrate = res[1] >= 1080 ? 18000 : (res[1] >= 720 ? 12000 : 8000);
        return new RecommendedStreamConfig(
                tier, res[0], res[1], fps, bitrate, codec, false, false);
    }

    /** Safe last-resort streaming profile for constrained or repeatedly failing devices. */
    public static RecommendedStreamConfig fallbackConfigForLimitedDevice(DeviceCapabilities caps) {
        int maxW = computeEffectiveMaxWidth(caps);
        int maxH = computeEffectiveMaxHeight(caps);
        int maxHz = computeEffectiveMaxHz(caps);
        int[] res = clampResolution(1280, 720, maxW, maxH);
        int fps = maxHz >= 50 ? 60 : 30;
        int bitrate = res[1] >= 720 ? 6000 : 4000;
        return new RecommendedStreamConfig(
                DeviceTier.LOW_END, res[0], res[1], fps, bitrate, CodecChoice.H264, false, true);
    }

    public static RecommendedStreamConfig recommendForSnapshot(LuarHardwareProbe.HardwareSnapshot snapshot) {
        if (snapshot == null) {
            return fallbackConfigForLimitedDevice(null);
        }
        return recommendConfig(snapshot.toDeviceCapabilities());
    }

    public static RecommendedStreamConfig probeAndRecommend(Context ctx) {
        if (ctx == null) {
            return fallbackConfigForLimitedDevice(null);
        }
        return recommendForSnapshot(LuarHardwareProbe.probe(ctx));
    }

    public static int computeReconnectBackoffMs(int attempt, int maxAttempts) {
        if (attempt < 0 || attempt >= maxAttempts) {
            return -1;
        }
        int shift = Math.min(attempt, 5);
        return Math.min(15000, 1000 * (1 << shift));
    }

    public static boolean isBatteryOptimizationWarningRelevant(boolean ignoringBatteryOptimizations) {
        return !ignoringBatteryOptimizations;
    }

    public static String describeSummary(Context ctx) {
        if (ctx == null) {
            return "unknown";
        }
        LuarHardwareProbe.HardwareSnapshot snap = LuarHardwareProbe.probe(ctx);
        DeviceCapabilities caps = snap.toDeviceCapabilities();
        DeviceTier tier = classifyTier(caps);
        return tier.name() + " (" + snap.formatDiagnosticSummary() + ")";
    }
}
