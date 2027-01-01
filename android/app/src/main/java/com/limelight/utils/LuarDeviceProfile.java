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

    public static DeviceTier classifyTier(DeviceCapabilities caps) {
        if (caps == null) {
            return DeviceTier.MID_RANGE;
        }
        // Severe thermal throttling (PowerManager.THERMAL_STATUS_SEVERE == 3) temporarily drops tier.
        if (caps.isLowRamDevice || (caps.totalRamMb > 0 && caps.totalRamMb < 3584) || caps.cpuCores <= 4) {
            return DeviceTier.LOW_END;
        }
        if (caps.thermalStatus >= 3) {
            return DeviceTier.LOW_END;
        }
        if (caps.totalRamMb >= 7168 && caps.cpuCores >= 8 && (caps.supportsHevcHw || caps.supportsAv1Hw)) {
            return DeviceTier.HIGH_END;
        }
        return DeviceTier.MID_RANGE;
    }

    public static RecommendedStreamConfig recommendConfig(DeviceCapabilities caps) {
        DeviceTier tier = classifyTier(caps);
        CodecChoice codec = CodecChoice.H264;
        if (caps != null) {
            if (caps.supportsAv1Hw) {
                codec = CodecChoice.AV1;
            } else if (caps.supportsHevcHw) {
                codec = CodecChoice.HEVC;
            }
        }

        int screenMax = caps != null ? Math.max(caps.screenWidth, caps.screenHeight) : 1920;
        int hz = caps != null ? caps.refreshHz : 60;

        if (tier == DeviceTier.LOW_END) {
            return new RecommendedStreamConfig(
                    tier, 1280, 720, Math.min(hz, 60), 8000,
                    caps != null && caps.supportsHevcHw ? CodecChoice.HEVC : CodecChoice.H264,
                    false, true);
        }
        if (tier == DeviceTier.HIGH_END) {
            int w = screenMax >= 2560 ? 2560 : 1920;
            int h = w == 2560 ? 1440 : 1080;
            int fps = hz >= 120 ? 120 : (hz >= 90 ? 90 : 60);
            int bitrate = w >= 2560 ? 35000 : 22000;
            return new RecommendedStreamConfig(
                    tier, w, h, fps, bitrate, codec,
                    caps != null && caps.supportsHdr && caps.supportsHevcHw,
                    false);
        }
        return new RecommendedStreamConfig(
                tier, 1920, 1080, Math.min(hz, 60), 15000, codec, false, false);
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
