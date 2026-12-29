package com.limelight.preferences;

import android.app.Activity;
import android.content.Context;
import android.content.SharedPreferences;
import android.os.Build;
import android.preference.PreferenceManager;
import android.view.Display;

import com.limelight.utils.UiHelper;

/**
 * Four 1-tap streaming presets aligned with Luar Play Desktop v6.2.0-ultimate.14.
 * Pure helper methods are kept Android-free for fast JVM unit testing.
 */
public final class LuarQuickPresets {
    public static final String ID_MOBILE = "mobile";
    public static final String ID_PORTABLE = "portable";
    public static final String ID_TV4K = "tv4k";
    public static final String ID_COMPETITIVE = "competitive";

    private static final String LIST_PRESET_PREF_STRING = "list_preset";
    private static final String LIST_PRESET_CUSTOM = "custom";
    private static final String VIDEO_FORMAT_AUTO = "auto";

    public static final class Preset {
        public final String id;
        public final String resolution;
        public final String fps;
        public final int bitrateKbps;
        public final boolean enableHdr;
        public final String framePacing;

        public Preset(String id, String resolution, String fps, int bitrateKbps,
                      boolean enableHdr, String framePacing) {
            this.id = id;
            this.resolution = resolution;
            this.fps = fps;
            this.bitrateKbps = bitrateKbps;
            this.enableHdr = enableHdr;
            this.framePacing = framePacing;
        }
    }

    public static final class ApplyResult {
        public final Preset preset;
        public final boolean hdrApplied;
        public final boolean hdrDowngradedToSdr;
        public final boolean unlockedFps;

        public ApplyResult(Preset preset, boolean hdrApplied,
                           boolean hdrDowngradedToSdr, boolean unlockedFps) {
            this.preset = preset;
            this.hdrApplied = hdrApplied;
            this.hdrDowngradedToSdr = hdrDowngradedToSdr;
            this.unlockedFps = unlockedFps;
        }
    }

    private static final Preset[] ALL_PRESETS = new Preset[] {
            new Preset(ID_MOBILE, PreferenceConfiguration.RES_720P, "60", 10000, false, "latency"),
            new Preset(ID_PORTABLE, PreferenceConfiguration.RES_1080P, "60", 20000, false, "latency"),
            new Preset(ID_TV4K, PreferenceConfiguration.RES_4K, "60", 50000, true, "balanced"),
            new Preset(ID_COMPETITIVE, PreferenceConfiguration.RES_1080P, "120", 35000, false, "latency")
    };

    private LuarQuickPresets() {
    }

    public static Preset[] all() {
        Preset[] copy = new Preset[ALL_PRESETS.length];
        System.arraycopy(ALL_PRESETS, 0, copy, 0, ALL_PRESETS.length);
        return copy;
    }

    public static Preset findById(String id) {
        if (id == null) {
            return null;
        }
        for (Preset preset : ALL_PRESETS) {
            if (preset.id.equals(id)) {
                return preset;
            }
        }
        return null;
    }

    /**
     * Matches current persisted streaming parameters against the 4 quick presets.
     * HDR is intentionally excluded so "tv4k" stays highlighted on SDR-only displays.
     */
    public static String detectActivePreset(String resolution, String fps, int bitrateKbps) {
        if (resolution == null || fps == null) {
            return null;
        }
        for (Preset preset : ALL_PRESETS) {
            if (preset.resolution.equals(resolution)
                    && preset.fps.equals(fps)
                    && preset.bitrateKbps == bitrateKbps) {
                return preset.id;
            }
        }
        return null;
    }

    public static boolean shouldSwitchVideoFormatForHdr(String currentVideoFormat) {
        return QualityPresetSelector.isHdrIncompatibleVideoFormat(currentVideoFormat);
    }

    public static boolean shouldUnlockFpsForDisplay(float maxDisplayRefreshHz, int targetFps) {
        return targetFps >= 120 && maxDisplayRefreshHz > 0f && maxDisplayRefreshHz < 118f;
    }

    public static String getActivePresetId(Context ctx) {
        if (ctx == null) {
            return null;
        }
        SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(ctx);
        String res = prefs.getString(
                PreferenceConfiguration.RESOLUTION_PREF_STRING,
                PreferenceConfiguration.DEFAULT_RESOLUTION);
        String fps = prefs.getString(
                PreferenceConfiguration.FPS_PREF_STRING,
                PreferenceConfiguration.DEFAULT_FPS);
        int bitrate = prefs.getInt(PreferenceConfiguration.BITRATE_PREF_STRING, 0);
        if (bitrate == 0) {
            bitrate = PreferenceConfiguration.getDefaultBitrate(res, fps);
        }
        return detectActivePreset(res, fps, bitrate);
    }

    public static ApplyResult applyPreset(Activity activity, String presetId) {
        Preset preset = findById(presetId);
        if (activity == null || preset == null) {
            return null;
        }

        SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(activity);
        SharedPreferences.Editor editor = prefs.edit();
        editor.putString(PreferenceConfiguration.RESOLUTION_PREF_STRING, preset.resolution);
        editor.putString(PreferenceConfiguration.FPS_PREF_STRING, preset.fps);
        editor.putInt(PreferenceConfiguration.BITRATE_PREF_STRING, preset.bitrateKbps);
        editor.putString(PreferenceConfiguration.FRAME_PACING_PREF_STRING, preset.framePacing);
        editor.putString(LIST_PRESET_PREF_STRING, LIST_PRESET_CUSTOM);

        boolean hdrApplied = false;
        boolean hdrDowngradedToSdr = false;
        if (preset.enableHdr) {
            if (isHdr10Supported(activity)) {
                editor.putBoolean(PreferenceConfiguration.ENABLE_HDR_PREF_STRING, true);
                String currentFormat = prefs.getString(
                        PreferenceConfiguration.VIDEO_FORMAT_PREF_STRING, VIDEO_FORMAT_AUTO);
                if (shouldSwitchVideoFormatForHdr(currentFormat)) {
                    editor.putString(PreferenceConfiguration.VIDEO_FORMAT_PREF_STRING, VIDEO_FORMAT_AUTO);
                }
                hdrApplied = true;
            } else {
                editor.putBoolean(PreferenceConfiguration.ENABLE_HDR_PREF_STRING, false);
                hdrDowngradedToSdr = true;
            }
        } else {
            editor.putBoolean(PreferenceConfiguration.ENABLE_HDR_PREF_STRING, false);
        }

        boolean unlockedFps = false;
        int targetFps = Integer.parseInt(preset.fps);
        if (targetFps >= 120) {
            float maxRefreshHz = getMaxDisplayRefreshRate(activity);
            if (shouldUnlockFpsForDisplay(maxRefreshHz, targetFps)) {
                editor.putBoolean(PreferenceConfiguration.UNLOCK_FPS_STRING, true);
                unlockedFps = true;
            }
        }

        editor.apply();
        return new ApplyResult(preset, hdrApplied, hdrDowngradedToSdr, unlockedFps);
    }

    private static boolean isHdr10Supported(Activity activity) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.N
                || PreferenceConfiguration.isShieldAtvFirmwareWithBrokenHdr()) {
            return false;
        }
        Display display = UiHelper.getDisplay(activity);
        if (display == null) {
            return false;
        }
        Display.HdrCapabilities hdrCaps = display.getHdrCapabilities();
        if (hdrCaps == null) {
            return false;
        }
        int[] types = hdrCaps.getSupportedHdrTypes();
        if (types == null) {
            return false;
        }
        for (int hdrType : types) {
            if (hdrType == Display.HdrCapabilities.HDR_TYPE_HDR10) {
                return true;
            }
        }
        return false;
    }

    private static float getMaxDisplayRefreshRate(Activity activity) {
        Display display = UiHelper.getDisplay(activity);
        if (display == null) {
            return 0f;
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
            Display.Mode[] modes = display.getSupportedModes();
            float max = 0f;
            if (modes != null) {
                for (Display.Mode mode : modes) {
                    if (mode != null && mode.getRefreshRate() > max) {
                        max = mode.getRefreshRate();
                    }
                }
            }
            return max > 0f ? max : display.getRefreshRate();
        }
        return display.getRefreshRate();
    }
}
