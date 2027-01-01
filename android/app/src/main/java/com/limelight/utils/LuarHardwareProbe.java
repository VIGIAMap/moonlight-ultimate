package com.limelight.utils;

import android.app.ActivityManager;
import android.content.Context;
import android.hardware.display.DisplayManager;
import android.media.MediaCodecInfo;
import android.media.MediaCodecList;
import android.os.Build;
import android.os.PowerManager;
import android.util.DisplayMetrics;
import android.util.Range;
import android.view.Display;
import android.view.WindowManager;

import com.limelight.preferences.PreferenceConfiguration;

import java.util.Arrays;
import java.util.Locale;

/**
 * Real Android hardware capability probe (API 21+, zero AndroidX).
 *
 * Uses explicit unavailability sentinels (-1 for numeric values, "unknown" for
 * strings) instead of fabricated defaults so callers can distinguish measured
 * data from unavailable APIs.
 */
public final class LuarHardwareProbe {
    public static final int UNKNOWN_INT = -1;
    public static final long UNKNOWN_LONG = -1L;
    public static final String UNKNOWN_STR = "unknown";

    public static final String MIME_AVC = "video/avc";
    public static final String MIME_HEVC = "video/hevc";
    public static final String MIME_AV1 = "video/av01";

    // Stable AOSP Display.HdrCapabilities constants (safe for JVM unit tests).
    static final int HDR_TYPE_DOLBY_VISION = 1;
    static final int HDR_TYPE_HDR10 = 2;
    static final int HDR_TYPE_HLG = 3;
    static final int HDR_TYPE_HDR10_PLUS = 4;

    // Stable AOSP CodecProfileLevel constants for HEVC / AV1 Main10 HDR10(+).
    static final int PROFILE_HDR10 = 0x1000;
    static final int PROFILE_HDR10_PLUS = 0x2000;

    public static final class CpuInfo {
        public final int cores;
        public final String primaryAbi;
        public final String[] supportedAbis;
        public final boolean is64Bit;

        public CpuInfo(int cores, String primaryAbi, String[] supportedAbis, boolean is64Bit) {
            this.cores = cores;
            this.primaryAbi = primaryAbi == null || primaryAbi.isEmpty() ? UNKNOWN_STR : primaryAbi;
            this.supportedAbis = supportedAbis == null ? new String[0] : Arrays.copyOf(supportedAbis, supportedAbis.length);
            this.is64Bit = is64Bit;
        }
    }

    public static final class RamInfo {
        public final long totalRamMb;
        public final long availableRamMb;
        public final boolean lowMemory;
        public final boolean isLowRamDevice;

        public RamInfo(long totalRamMb, long availableRamMb, boolean lowMemory, boolean isLowRamDevice) {
            this.totalRamMb = totalRamMb;
            this.availableRamMb = availableRamMb;
            this.lowMemory = lowMemory;
            this.isLowRamDevice = isLowRamDevice;
        }
    }

    public static final class HdrInfo {
        public final boolean hdrKnown;
        public final boolean hdr10Supported;
        public final boolean hdr10PlusSupported;
        public final boolean dolbyVisionSupported;
        public final boolean hlgSupported;

        public HdrInfo(boolean hdrKnown,
                       boolean hdr10Supported,
                       boolean hdr10PlusSupported,
                       boolean dolbyVisionSupported,
                       boolean hlgSupported) {
            this.hdrKnown = hdrKnown;
            this.hdr10Supported = hdr10Supported;
            this.hdr10PlusSupported = hdr10PlusSupported;
            this.dolbyVisionSupported = dolbyVisionSupported;
            this.hlgSupported = hlgSupported;
        }
    }

    public static final class DisplayInfo {
        public final int maxPhysicalWidth;
        public final int maxPhysicalHeight;
        public final int maxRefreshHz;
        public final int currentRefreshHz;
        public final HdrInfo hdr;

        public DisplayInfo(int maxPhysicalWidth,
                           int maxPhysicalHeight,
                           int maxRefreshHz,
                           int currentRefreshHz,
                           HdrInfo hdr) {
            this.maxPhysicalWidth = maxPhysicalWidth;
            this.maxPhysicalHeight = maxPhysicalHeight;
            this.maxRefreshHz = maxRefreshHz;
            this.currentRefreshHz = currentRefreshHz;
            this.hdr = hdr == null ? new HdrInfo(false, false, false, false, false) : hdr;
        }
    }

    public static final class CodecInfo {
        public final String mimeType;
        public final String decoderName;
        public final boolean available;
        public final boolean hardwareAccelerated;
        public final boolean softwareOnly;
        public final boolean supportsHdr10Profile;
        public final int maxWidth;
        public final int maxHeight;
        public final int maxFps;

        public CodecInfo(String mimeType,
                         String decoderName,
                         boolean available,
                         boolean hardwareAccelerated,
                         boolean softwareOnly,
                         boolean supportsHdr10Profile,
                         int maxWidth,
                         int maxHeight,
                         int maxFps) {
            this.mimeType = mimeType == null ? UNKNOWN_STR : mimeType;
            this.decoderName = decoderName == null || decoderName.isEmpty() ? UNKNOWN_STR : decoderName;
            this.available = available;
            this.hardwareAccelerated = hardwareAccelerated;
            this.softwareOnly = softwareOnly;
            this.supportsHdr10Profile = supportsHdr10Profile;
            this.maxWidth = maxWidth;
            this.maxHeight = maxHeight;
            this.maxFps = maxFps;
        }

        public static CodecInfo unavailable(String mimeType) {
            return new CodecInfo(mimeType, UNKNOWN_STR, false, false, false, false,
                    UNKNOWN_INT, UNKNOWN_INT, UNKNOWN_INT);
        }
    }

    public static final class HardwareSnapshot {
        public final CpuInfo cpu;
        public final RamInfo ram;
        public final DisplayInfo display;
        public final CodecInfo avc;
        public final CodecInfo hevc;
        public final CodecInfo av1;
        public final int thermalStatus;

        public HardwareSnapshot(CpuInfo cpu,
                                RamInfo ram,
                                DisplayInfo display,
                                CodecInfo avc,
                                CodecInfo hevc,
                                CodecInfo av1,
                                int thermalStatus) {
            this.cpu = cpu == null ? parseCpuInfo(UNKNOWN_INT, null) : cpu;
            this.ram = ram == null ? parseRamInfo(UNKNOWN_LONG, UNKNOWN_LONG, false, false) : ram;
            this.display = display == null
                    ? new DisplayInfo(UNKNOWN_INT, UNKNOWN_INT, UNKNOWN_INT, UNKNOWN_INT,
                    new HdrInfo(false, false, false, false, false))
                    : display;
            this.avc = avc == null ? CodecInfo.unavailable(MIME_AVC) : avc;
            this.hevc = hevc == null ? CodecInfo.unavailable(MIME_HEVC) : hevc;
            this.av1 = av1 == null ? CodecInfo.unavailable(MIME_AV1) : av1;
            this.thermalStatus = thermalStatus;
        }

        public boolean anyDecoderSupportsHdr10() {
            return (hevc.available && hevc.supportsHdr10Profile)
                    || (av1.available && av1.supportsHdr10Profile);
        }

        public LuarDeviceProfile.DeviceCapabilities toDeviceCapabilities() {
            int maxCodecW = Math.max(avc.maxWidth, Math.max(hevc.maxWidth, av1.maxWidth));
            int maxCodecH = Math.max(avc.maxHeight, Math.max(hevc.maxHeight, av1.maxHeight));
            int maxCodecFps = Math.max(avc.maxFps, Math.max(hevc.maxFps, av1.maxFps));
            return new LuarDeviceProfile.DeviceCapabilities(
                    ram.totalRamMb > 0 ? ram.totalRamMb : 0L,
                    ram.isLowRamDevice,
                    cpu.cores > 0 ? cpu.cores : 1,
                    display.maxPhysicalWidth > 0 ? display.maxPhysicalWidth : 0,
                    display.maxPhysicalHeight > 0 ? display.maxPhysicalHeight : 0,
                    display.maxRefreshHz > 0 ? display.maxRefreshHz : 60,
                    hevc.available && hevc.hardwareAccelerated,
                    av1.available && av1.hardwareAccelerated,
                    display.hdr.hdr10Supported && anyDecoderSupportsHdr10(),
                    thermalStatus >= 0 ? thermalStatus : 0,
                    ram.availableRamMb,
                    cpu.primaryAbi,
                    cpu.is64Bit,
                    anyDecoderSupportsHdr10(),
                    maxCodecW,
                    maxCodecH,
                    maxCodecFps);
        }

        public String formatDiagnosticSummary() {
            String ramText = ram.totalRamMb > 0
                    ? (ram.availableRamMb >= 0
                    ? ram.availableRamMb + "/" + ram.totalRamMb + " MB"
                    : ram.totalRamMb + " MB")
                    : UNKNOWN_STR;
            String displayText = (display.maxPhysicalWidth > 0 && display.maxPhysicalHeight > 0)
                    ? display.maxPhysicalWidth + "x" + display.maxPhysicalHeight
                    + (display.maxRefreshHz > 0 ? "@" + display.maxRefreshHz + "Hz" : "")
                    : UNKNOWN_STR;
            String hdrText = display.hdr.hdrKnown
                    ? (display.hdr.hdr10Supported ? "HDR10" : "SDR")
                    : UNKNOWN_STR;
            String codecText = "AVC:" + shortCodecFlag(avc)
                    + " HEVC:" + shortCodecFlag(hevc)
                    + " AV1:" + shortCodecFlag(av1);
            String thermalText = thermalStatus >= 0 ? String.valueOf(thermalStatus) : UNKNOWN_STR;
            return cpu.primaryAbi + (cpu.cores > 0 ? " " + cpu.cores + "c" : "")
                    + ", RAM " + ramText
                    + ", Display " + displayText + " " + hdrText
                    + ", Codecs [" + codecText + "]"
                    + ", Thermal " + thermalText;
        }

        private static String shortCodecFlag(CodecInfo info) {
            if (!info.available) {
                return "no";
            }
            String base = info.hardwareAccelerated ? "HW" : (info.softwareOnly ? "SW" : "yes");
            return info.supportsHdr10Profile ? base + "+HDR10" : base;
        }
    }

    private LuarHardwareProbe() {
    }

    // ---- Pure JVM-testable helpers ----

    public static CpuInfo parseCpuInfo(int rawCores, String[] supportedAbis) {
        int cores = rawCores > 0 ? rawCores : UNKNOWN_INT;
        String[] clean = new String[0];
        String primary = UNKNOWN_STR;
        boolean is64Bit = false;
        if (supportedAbis != null && supportedAbis.length > 0) {
            int count = 0;
            String[] tmp = new String[supportedAbis.length];
            for (String abi : supportedAbis) {
                if (abi != null && !abi.trim().isEmpty()) {
                    tmp[count++] = abi.trim();
                }
            }
            clean = Arrays.copyOf(tmp, count);
            if (clean.length > 0) {
                primary = clean[0];
                is64Bit = primary.contains("64");
            }
        }
        return new CpuInfo(cores, primary, clean, is64Bit);
    }

    public static RamInfo parseRamInfo(long totalBytes,
                                       long availBytes,
                                       boolean lowMemory,
                                       boolean isLowRamDevice) {
        long totalMb = totalBytes > 0L ? (totalBytes / (1024L * 1024L)) : UNKNOWN_LONG;
        long availMb = availBytes >= 0L ? (availBytes / (1024L * 1024L)) : UNKNOWN_LONG;
        if (totalMb >= 0L && availMb > totalMb) {
            availMb = totalMb;
        }
        return new RamInfo(totalMb, availMb, lowMemory, isLowRamDevice);
    }

    /**
     * Picks the best display metrics from candidate [width, height, refreshMilliHz] tuples.
     * Falls back cleanly to current display size/refresh when modes are unavailable.
     */
    public static int[] selectBestDisplayMetrics(int[][] modesWHHzMilli,
                                                 int fallbackW,
                                                 int fallbackH,
                                                 float fallbackHz) {
        int bestW = fallbackW > 0 ? fallbackW : UNKNOWN_INT;
        int bestH = fallbackH > 0 ? fallbackH : UNKNOWN_INT;
        int bestHz = fallbackHz > 0f ? Math.round(fallbackHz) : UNKNOWN_INT;
        long bestPixels = (bestW > 0 && bestH > 0) ? ((long) bestW * bestH) : -1L;
        int maxHz = bestHz;

        if (modesWHHzMilli != null) {
            for (int[] mode : modesWHHzMilli) {
                if (mode == null || mode.length < 3) {
                    continue;
                }
                int w = mode[0];
                int h = mode[1];
                int hz = Math.round(mode[2] / 1000f);
                if (w > 0 && h > 0) {
                    long pixels = (long) w * h;
                    if (pixels > bestPixels) {
                        bestPixels = pixels;
                        bestW = w;
                        bestH = h;
                    }
                }
                if (hz > maxHz) {
                    maxHz = hz;
                }
            }
        }
        return new int[] { bestW, bestH, maxHz, bestHz };
    }

    public static HdrInfo parseHdrCapabilities(int[] hdrTypes, boolean brokenHdrFirmware) {
        if (brokenHdrFirmware) {
            return new HdrInfo(true, false, false, false, false);
        }
        if (hdrTypes == null) {
            return new HdrInfo(false, false, false, false, false);
        }
        boolean hdr10 = false;
        boolean hdr10Plus = false;
        boolean dv = false;
        boolean hlg = false;
        for (int t : hdrTypes) {
            if (t == HDR_TYPE_HDR10) {
                hdr10 = true;
            } else if (t == HDR_TYPE_HDR10_PLUS) {
                hdr10Plus = true;
            } else if (t == HDR_TYPE_DOLBY_VISION) {
                dv = true;
            } else if (t == HDR_TYPE_HLG) {
                hlg = true;
            }
        }
        return new HdrInfo(true, hdr10, hdr10Plus, dv, hlg);
    }

    public static boolean isSoftwareCodecName(String codecName) {
        if (codecName == null) {
            return true;
        }
        String lower = codecName.toLowerCase(Locale.ROOT);
        return lower.startsWith("omx.google.")
                || lower.startsWith("c2.android.")
                || lower.startsWith("omx.ffmpeg.")
                || lower.contains(".sw.")
                || lower.contains("software");
    }

    public static boolean codecProfileSupportsHdr10(String mimeType, int[] profiles) {
        if (mimeType == null || profiles == null) {
            return false;
        }
        if (!MIME_HEVC.equalsIgnoreCase(mimeType) && !MIME_AV1.equalsIgnoreCase(mimeType)) {
            return false;
        }
        for (int p : profiles) {
            if (p == PROFILE_HDR10 || p == PROFILE_HDR10_PLUS) {
                return true;
            }
        }
        return false;
    }

    public static CodecInfo choosePreferredCodec(CodecInfo current, CodecInfo candidate) {
        if (candidate == null || !candidate.available) {
            return current;
        }
        if (current == null || !current.available) {
            return candidate;
        }
        // Prefer hardware-accelerated decoders over software-only decoders.
        if (candidate.hardwareAccelerated != current.hardwareAccelerated) {
            return candidate.hardwareAccelerated ? candidate : current;
        }
        // Among equally accelerated decoders, prefer HDR10 support.
        if (candidate.supportsHdr10Profile != current.supportsHdr10Profile) {
            return candidate.supportsHdr10Profile ? candidate : current;
        }
        // Then prefer higher max pixel area, breaking ties by max FPS.
        long candArea = (candidate.maxWidth > 0 && candidate.maxHeight > 0)
                ? ((long) candidate.maxWidth * candidate.maxHeight) : -1L;
        long currArea = (current.maxWidth > 0 && current.maxHeight > 0)
                ? ((long) current.maxWidth * current.maxHeight) : -1L;
        if (candArea != currArea) {
            return candArea > currArea ? candidate : current;
        }
        return candidate.maxFps > current.maxFps ? candidate : current;
    }

    // ---- Android runtime probe ----

    public static HardwareSnapshot probe(Context context) {
        CpuInfo cpu = probeCpu();
        RamInfo ram = probeRam(context);
        DisplayInfo display = probeDisplay(context);
        CodecInfo avc = CodecInfo.unavailable(MIME_AVC);
        CodecInfo hevc = CodecInfo.unavailable(MIME_HEVC);
        CodecInfo av1 = CodecInfo.unavailable(MIME_AV1);
        try {
            MediaCodecInfo[] infos = new MediaCodecList(MediaCodecList.REGULAR_CODECS).getCodecInfos();
            if (infos != null) {
                avc = findBestDecoderForMime(infos, MIME_AVC);
                hevc = findBestDecoderForMime(infos, MIME_HEVC);
                av1 = findBestDecoderForMime(infos, MIME_AV1);
            }
        } catch (RuntimeException ignored) {
        }
        int thermal = probeThermalStatus(context);
        return new HardwareSnapshot(cpu, ram, display, avc, hevc, av1, thermal);
    }

    private static CpuInfo probeCpu() {
        try {
            int cores = Runtime.getRuntime().availableProcessors();
            return parseCpuInfo(cores, Build.SUPPORTED_ABIS);
        } catch (RuntimeException ignored) {
            return parseCpuInfo(UNKNOWN_INT, null);
        }
    }

    private static RamInfo probeRam(Context context) {
        if (context == null) {
            return parseRamInfo(UNKNOWN_LONG, UNKNOWN_LONG, false, false);
        }
        try {
            ActivityManager am = (ActivityManager) context.getSystemService(Context.ACTIVITY_SERVICE);
            if (am == null) {
                return parseRamInfo(UNKNOWN_LONG, UNKNOWN_LONG, false, false);
            }
            ActivityManager.MemoryInfo mi = new ActivityManager.MemoryInfo();
            am.getMemoryInfo(mi);
            return parseRamInfo(mi.totalMem, mi.availMem, mi.lowMemory, am.isLowRamDevice());
        } catch (RuntimeException ignored) {
            return parseRamInfo(UNKNOWN_LONG, UNKNOWN_LONG, false, false);
        }
    }

    @SuppressWarnings("deprecation")
    private static Display resolveDisplaySafely(Context context) {
        if (context == null) {
            return null;
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            try {
                Display d = context.getDisplay();
                if (d != null) {
                    return d;
                }
            } catch (RuntimeException ignored) {
            }
        }
        try {
            DisplayManager dm = (DisplayManager) context.getSystemService(Context.DISPLAY_SERVICE);
            if (dm != null) {
                Display d = dm.getDisplay(Display.DEFAULT_DISPLAY);
                if (d != null) {
                    return d;
                }
            }
        } catch (RuntimeException ignored) {
        }
        try {
            WindowManager wm = (WindowManager) context.getSystemService(Context.WINDOW_SERVICE);
            if (wm != null) {
                return wm.getDefaultDisplay();
            }
        } catch (RuntimeException ignored) {
        }
        return null;
    }

    @SuppressWarnings("deprecation")
    private static DisplayInfo probeDisplay(Context context) {
        Display display = resolveDisplaySafely(context);
        if (display == null) {
            return new DisplayInfo(UNKNOWN_INT, UNKNOWN_INT, UNKNOWN_INT, UNKNOWN_INT,
                    parseHdrCapabilities(null, false));
        }

        int fallbackW = UNKNOWN_INT;
        int fallbackH = UNKNOWN_INT;
        float fallbackHz = 0f;
        try {
            DisplayMetrics metrics = new DisplayMetrics();
            display.getRealMetrics(metrics);
            fallbackW = metrics.widthPixels;
            fallbackH = metrics.heightPixels;
            fallbackHz = display.getRefreshRate();
        } catch (RuntimeException ignored) {
        }

        int[][] modeTuples = null;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
            try {
                Display.Mode[] modes = display.getSupportedModes();
                if (modes != null && modes.length > 0) {
                    modeTuples = new int[modes.length][3];
                    for (int i = 0; i < modes.length; i++) {
                        Display.Mode m = modes[i];
                        if (m != null) {
                            modeTuples[i][0] = m.getPhysicalWidth();
                            modeTuples[i][1] = m.getPhysicalHeight();
                            modeTuples[i][2] = Math.round(m.getRefreshRate() * 1000f);
                        }
                    }
                }
            } catch (RuntimeException ignored) {
            }
        }

        int[] best = selectBestDisplayMetrics(modeTuples, fallbackW, fallbackH, fallbackHz);

        HdrInfo hdr;
        boolean brokenHdr = false;
        try {
            brokenHdr = PreferenceConfiguration.isShieldAtvFirmwareWithBrokenHdr();
        } catch (RuntimeException ignored) {
        }
        if (brokenHdr) {
            hdr = parseHdrCapabilities(null, true);
        } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.N) {
            try {
                Display.HdrCapabilities hdrCaps = display.getHdrCapabilities();
                hdr = parseHdrCapabilities(hdrCaps != null ? hdrCaps.getSupportedHdrTypes() : null, false);
            } catch (RuntimeException ignored) {
                hdr = parseHdrCapabilities(null, false);
            }
        } else {
            hdr = parseHdrCapabilities(null, false);
        }

        return new DisplayInfo(best[0], best[1], best[2], best[3], hdr);
    }

    private static CodecInfo findBestDecoderForMime(MediaCodecInfo[] infos, String targetMime) {
        CodecInfo best = CodecInfo.unavailable(targetMime);
        for (MediaCodecInfo info : infos) {
            if (info == null || info.isEncoder()) {
                continue;
            }
            String[] types;
            try {
                types = info.getSupportedTypes();
            } catch (RuntimeException ignored) {
                continue;
            }
            boolean supportsMime = false;
            for (String t : types) {
                if (targetMime.equalsIgnoreCase(t)) {
                    supportsMime = true;
                    break;
                }
            }
            if (!supportsMime) {
                continue;
            }

            String name = info.getName();
            boolean hw;
            boolean swOnly;
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                hw = info.isHardwareAccelerated();
                swOnly = info.isSoftwareOnly();
            } else {
                swOnly = isSoftwareCodecName(name);
                hw = !swOnly;
            }

            int maxW = UNKNOWN_INT;
            int maxH = UNKNOWN_INT;
            int maxFps = UNKNOWN_INT;
            boolean hdr10Profile = false;
            try {
                MediaCodecInfo.CodecCapabilities caps = info.getCapabilitiesForType(targetMime);
                if (caps != null) {
                    MediaCodecInfo.VideoCapabilities vCaps = caps.getVideoCapabilities();
                    if (vCaps != null) {
                        Range<Integer> wRange = vCaps.getSupportedWidths();
                        Range<Integer> hRange = vCaps.getSupportedHeights();
                        Range<Integer> fRange = vCaps.getSupportedFrameRates();
                        if (wRange != null) {
                            maxW = wRange.getUpper();
                        }
                        if (hRange != null) {
                            maxH = hRange.getUpper();
                        }
                        if (fRange != null) {
                            maxFps = fRange.getUpper();
                        }
                    }
                    MediaCodecInfo.CodecProfileLevel[] profileLevels = caps.profileLevels;
                    if (profileLevels != null && profileLevels.length > 0) {
                        int[] profiles = new int[profileLevels.length];
                        for (int i = 0; i < profileLevels.length; i++) {
                            profiles[i] = profileLevels[i] != null ? profileLevels[i].profile : 0;
                        }
                        hdr10Profile = codecProfileSupportsHdr10(targetMime, profiles);
                    }
                }
            } catch (RuntimeException ignored) {
            }

            CodecInfo candidate = new CodecInfo(
                    targetMime, name, true, hw, swOnly, hdr10Profile, maxW, maxH, maxFps);
            best = choosePreferredCodec(best, candidate);
        }
        return best;
    }

    private static int probeThermalStatus(Context context) {
        if (context == null || Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) {
            return UNKNOWN_INT;
        }
        try {
            PowerManager pm = (PowerManager) context.getSystemService(Context.POWER_SERVICE);
            return pm != null ? pm.getCurrentThermalStatus() : UNKNOWN_INT;
        } catch (RuntimeException ignored) {
            return UNKNOWN_INT;
        }
    }
}
