package com.limelight.utils;

import com.limelight.preferences.PreferenceConfiguration;

/**
 * Resolves the effective Android streaming session configuration from real
 * hardware probe data, persisted user preferences, and crash history.
 *
 * Pure JVM-testable class (no Android framework dependencies) so every fallback
 * rule can be verified deterministically in unit tests.
 */
public final class LuarSessionConfigResolver {
    public static final int CRASH_FALLBACK_THRESHOLD = 2;
    public static final int MIN_BITRATE_KBPS = 500;
    public static final int CRASH_FALLBACK_MAX_BITRATE_KBPS = 8000;

    private static final int[][] RESOLUTION_LADDER = new int[][] {
            { 3840, 2160 },
            { 2560, 1440 },
            { 1920, 1080 },
            { 1280, 720 },
            { 854, 480 },
            { 640, 360 }
    };

    public static final class ResolvedSessionConfig {
        public final int width;
        public final int height;
        public final int fps;
        public final int bitrateKbps;
        public final PreferenceConfiguration.FormatOption videoFormat;
        public final boolean enableHdr;
        public final boolean fallbackApplied;
        public final String fallbackReason;

        public ResolvedSessionConfig(int width,
                                     int height,
                                     int fps,
                                     int bitrateKbps,
                                     PreferenceConfiguration.FormatOption videoFormat,
                                     boolean enableHdr,
                                     boolean fallbackApplied,
                                     String fallbackReason) {
            this.width = width;
            this.height = height;
            this.fps = fps;
            this.bitrateKbps = Math.max(MIN_BITRATE_KBPS, bitrateKbps);
            this.videoFormat = videoFormat == null ? PreferenceConfiguration.FormatOption.AUTO : videoFormat;
            this.enableHdr = enableHdr;
            this.fallbackApplied = fallbackApplied;
            this.fallbackReason = fallbackReason == null ? "" : fallbackReason;
        }
    }

    private LuarSessionConfigResolver() {
    }

    private static int[] clampToLadder(int reqW, int reqH, int maxW, int maxH) {
        int capW = maxW > 0 ? Math.min(reqW, maxW) : reqW;
        int capH = maxH > 0 ? Math.min(reqH, maxH) : reqH;
        for (int[] res : RESOLUTION_LADDER) {
            if (res[0] <= capW && res[1] <= capH) {
                return res;
            }
        }
        return RESOLUTION_LADDER[RESOLUTION_LADDER.length - 1];
    }

    private static void appendReason(StringBuilder sb, String part) {
        if (sb.length() > 0) {
            sb.append("; ");
        }
        sb.append(part);
    }

    public static ResolvedSessionConfig resolve(int requestedWidth,
                                                int requestedHeight,
                                                int requestedFps,
                                                int requestedBitrateKbps,
                                                PreferenceConfiguration.FormatOption requestedFormat,
                                                boolean requestedHdr,
                                                boolean unlockFps,
                                                boolean userExplicitlyConfigured,
                                                int consecutiveCrashCount,
                                                LuarHardwareProbe.HardwareSnapshot snapshot) {
        PreferenceConfiguration.FormatOption safeFormat =
                requestedFormat == null ? PreferenceConfiguration.FormatOption.AUTO : requestedFormat;
        int safeBitrate = Math.max(MIN_BITRATE_KBPS, requestedBitrateKbps);
        int safeFps = requestedFps > 0 ? requestedFps : 60;
        int safeW = requestedWidth > 0 ? requestedWidth : 1280;
        int safeH = requestedHeight > 0 ? requestedHeight : 720;

        // Repeated decoder crashes trigger a safe H.264 SDR fallback profile.
        if (consecutiveCrashCount >= CRASH_FALLBACK_THRESHOLD) {
            LuarDeviceProfile.DeviceCapabilities caps = snapshot == null ? null : snapshot.toDeviceCapabilities();
            LuarDeviceProfile.RecommendedStreamConfig fb = LuarDeviceProfile.fallbackConfigForLimitedDevice(caps);
            int fbBitrate = Math.min(safeBitrate, Math.min(fb.bitrateKbps, CRASH_FALLBACK_MAX_BITRATE_KBPS));
            return new ResolvedSessionConfig(
                    fb.width,
                    fb.height,
                    Math.min(safeFps, fb.fps),
                    fbBitrate,
                    PreferenceConfiguration.FormatOption.FORCE_H264,
                    false,
                    true,
                    "Safe H.264 fallback after " + consecutiveCrashCount + " decoder crashes");
        }

        if (snapshot == null) {
            return new ResolvedSessionConfig(safeW, safeH, safeFps, safeBitrate, safeFormat, requestedHdr, false, "");
        }

        // First-run / auto defaults adapt to measured device capabilities.
        if (!userExplicitlyConfigured) {
            LuarDeviceProfile.RecommendedStreamConfig rec = LuarDeviceProfile.recommendForSnapshot(snapshot);
            PreferenceConfiguration.FormatOption autoFormat =
                    rec.preferredCodec == LuarDeviceProfile.CodecChoice.H264
                            ? PreferenceConfiguration.FormatOption.FORCE_H264
                            : PreferenceConfiguration.FormatOption.AUTO;
            return new ResolvedSessionConfig(
                    rec.width,
                    rec.height,
                    rec.fps,
                    rec.bitrateKbps,
                    autoFormat,
                    rec.enableHdr,
                    false,
                    "Auto profile " + rec.tier.name());
        }

        // Preserve explicit user preferences while applying real hardware safeguards.
        int outW = safeW;
        int outH = safeH;
        int outFps = safeFps;
        int outBitrate = safeBitrate;
        PreferenceConfiguration.FormatOption outFormat = safeFormat;
        boolean outHdr = requestedHdr;
        boolean fallbackApplied = false;
        StringBuilder reason = new StringBuilder();

        // 1. Codec fallback when forced codec has no available decoder.
        if (outFormat == PreferenceConfiguration.FormatOption.FORCE_AV1 && !snapshot.av1.available) {
            if (snapshot.hevc.available) {
                outFormat = PreferenceConfiguration.FormatOption.FORCE_HEVC;
                appendReason(reason, "AV1 unavailable -> HEVC");
            } else {
                outFormat = PreferenceConfiguration.FormatOption.FORCE_H264;
                appendReason(reason, "AV1 unavailable -> H.264");
            }
            fallbackApplied = true;
        } else if (outFormat == PreferenceConfiguration.FormatOption.FORCE_HEVC && !snapshot.hevc.available) {
            outFormat = PreferenceConfiguration.FormatOption.FORCE_H264;
            appendReason(reason, "HEVC unavailable -> H.264");
            fallbackApplied = true;
        }

        // 2. Clamp resolution/FPS to active codec capabilities when measured.
        LuarHardwareProbe.CodecInfo activeCodec =
                outFormat == PreferenceConfiguration.FormatOption.FORCE_AV1 ? snapshot.av1
                        : (outFormat == PreferenceConfiguration.FormatOption.FORCE_HEVC ? snapshot.hevc
                        : (outFormat == PreferenceConfiguration.FormatOption.FORCE_H264 ? snapshot.avc
                        : (snapshot.av1.available && snapshot.av1.hardwareAccelerated ? snapshot.av1
                        : (snapshot.hevc.available && snapshot.hevc.hardwareAccelerated ? snapshot.hevc : snapshot.avc))));

        if (activeCodec != null && activeCodec.available) {
            if (activeCodec.maxWidth > 0 && activeCodec.maxHeight > 0
                    && (outW > activeCodec.maxWidth || outH > activeCodec.maxHeight)) {
                int[] clamped = clampToLadder(outW, outH, activeCodec.maxWidth, activeCodec.maxHeight);
                outW = clamped[0];
                outH = clamped[1];
                appendReason(reason, "Resolution clamped to decoder limit " + outW + "x" + outH);
                fallbackApplied = true;
            }
            if (activeCodec.maxFps > 0 && outFps > activeCodec.maxFps) {
                outFps = activeCodec.maxFps;
                appendReason(reason, "FPS clamped to decoder limit " + outFps);
                fallbackApplied = true;
            }
        }

        // 3. Respect display refresh rate unless user explicitly unlocked FPS.
        if (!unlockFps && snapshot.display.maxRefreshHz > 0 && outFps > snapshot.display.maxRefreshHz + 3) {
            outFps = snapshot.display.maxRefreshHz;
            appendReason(reason, "FPS matched to display " + outFps + " Hz");
            fallbackApplied = true;
        }

        // 4. Disable HDR10 when codec, display, or decoder cannot support it.
        if (outHdr) {
            if (outFormat == PreferenceConfiguration.FormatOption.FORCE_H264) {
                outHdr = false;
                appendReason(reason, "HDR disabled for H.264");
                fallbackApplied = true;
            } else if (snapshot.display.hdr.hdrKnown && !snapshot.display.hdr.hdr10Supported) {
                outHdr = false;
                appendReason(reason, "HDR10 not supported by display");
                fallbackApplied = true;
            } else if (!snapshot.anyDecoderSupportsHdr10()) {
                outHdr = false;
                appendReason(reason, "HDR10 not supported by decoder");
                fallbackApplied = true;
            }
        }

        return new ResolvedSessionConfig(
                outW, outH, outFps, outBitrate, outFormat, outHdr, fallbackApplied, reason.toString());
    }
}
