package com.limelight.utils;

import android.content.Context;
import android.content.SharedPreferences;
import android.view.InputDevice;

import com.limelight.R;

import java.util.Locale;

/**
 * Detects attached Bluetooth/USB controller families and lets the user cycle
 * active button glyph prompts (Auto -> Xbox -> PlayStation -> Nintendo -> Touch).
 * Pure static helpers are kept Android-free for fast JVM unit testing.
 */
public final class LuarControllerPrompts {
    public static final String STYLE_AUTO = "auto";
    public static final String STYLE_XBOX = "xbox";
    public static final String STYLE_PLAYSTATION = "playstation";
    public static final String STYLE_NINTENDO = "nintendo";
    public static final String STYLE_TOUCH = "touch";

    public static final int VENDOR_SONY = 0x054C;
    public static final int VENDOR_MICROSOFT = 0x045E;
    public static final int VENDOR_NINTENDO = 0x057E;

    private static final String PREFS_NAME = "luar_play_ui";
    private static final String KEY_PROMPT_STYLE = "controller_prompt_style";

    private LuarControllerPrompts() {
    }

    public static String normalizeManualStyle(String raw) {
        if (raw == null) {
            return STYLE_AUTO;
        }
        String lower = raw.trim().toLowerCase(Locale.ROOT);
        if (STYLE_XBOX.equals(lower)
                || STYLE_PLAYSTATION.equals(lower)
                || STYLE_NINTENDO.equals(lower)
                || STYLE_TOUCH.equals(lower)) {
            return lower;
        }
        return STYLE_AUTO;
    }

    public static String cycleManualStyle(String current) {
        String normalized = normalizeManualStyle(current);
        if (STYLE_AUTO.equals(normalized)) {
            return STYLE_XBOX;
        }
        if (STYLE_XBOX.equals(normalized)) {
            return STYLE_PLAYSTATION;
        }
        if (STYLE_PLAYSTATION.equals(normalized)) {
            return STYLE_NINTENDO;
        }
        if (STYLE_NINTENDO.equals(normalized)) {
            return STYLE_TOUCH;
        }
        return STYLE_AUTO;
    }

    public static String classifyController(int vendorId, String deviceName) {
        String name = deviceName == null ? "" : deviceName.toLowerCase(Locale.ROOT);
        if (vendorId == VENDOR_SONY
                || name.contains("dualsense")
                || name.contains("dualshock")
                || name.contains("playstation")
                || name.contains("ps5")
                || name.contains("ps4")
                || name.contains("ps3")
                || name.contains("sony")) {
            return STYLE_PLAYSTATION;
        }
        if (vendorId == VENDOR_NINTENDO
                || name.contains("nintendo")
                || name.contains("joy-con")
                || name.contains("joycon")
                || name.contains("switch")
                || name.contains("pro controller")) {
            return STYLE_NINTENDO;
        }
        if (vendorId == VENDOR_MICROSOFT
                || name.contains("xbox")
                || name.contains("x-box")
                || name.contains("xinput")) {
            return STYLE_XBOX;
        }
        return STYLE_XBOX;
    }

    public static String resolveEffectiveStyle(String manualStyle, String detectedStyle) {
        String normalizedManual = normalizeManualStyle(manualStyle);
        if (!STYLE_AUTO.equals(normalizedManual)) {
            return normalizedManual;
        }
        if (STYLE_PLAYSTATION.equals(detectedStyle)
                || STYLE_NINTENDO.equals(detectedStyle)
                || STYLE_XBOX.equals(detectedStyle)) {
            return detectedStyle;
        }
        return STYLE_TOUCH;
    }

    public static String getManualStyle(Context ctx) {
        if (ctx == null) {
            return STYLE_AUTO;
        }
        SharedPreferences sp = ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
        return normalizeManualStyle(sp.getString(KEY_PROMPT_STYLE, STYLE_AUTO));
    }

    public static void setManualStyle(Context ctx, String style) {
        if (ctx == null) {
            return;
        }
        ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
                .edit()
                .putString(KEY_PROMPT_STYLE, normalizeManualStyle(style))
                .apply();
    }

    public static String cycleAndSaveManualStyle(Context ctx) {
        String next = cycleManualStyle(getManualStyle(ctx));
        setManualStyle(ctx, next);
        return next;
    }

    public static String detectConnectedControllerStyle(Context ctx) {
        int[] deviceIds = InputDevice.getDeviceIds();
        if (deviceIds == null || deviceIds.length == 0) {
            return STYLE_TOUCH;
        }
        for (int id : deviceIds) {
            InputDevice dev = InputDevice.getDevice(id);
            if (dev == null || dev.isVirtual()) {
                continue;
            }
            int sources = dev.getSources();
            boolean isGamepad = (sources & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD;
            boolean isJoystick = (sources & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
            if (isGamepad || isJoystick) {
                return classifyController(dev.getVendorId(), dev.getName());
            }
        }
        return STYLE_TOUCH;
    }

    public static String getEffectiveStyle(Context ctx) {
        return resolveEffectiveStyle(getManualStyle(ctx), detectConnectedControllerStyle(ctx));
    }

    public static String formatPillLabel(Context ctx, String effectiveStyle) {
        if (STYLE_PLAYSTATION.equals(effectiveStyle)) {
            return ctx.getString(R.string.ultimate_prompt_pill_ps);
        }
        if (STYLE_NINTENDO.equals(effectiveStyle)) {
            return ctx.getString(R.string.ultimate_prompt_pill_switch);
        }
        if (STYLE_XBOX.equals(effectiveStyle)) {
            return ctx.getString(R.string.ultimate_prompt_pill_xbox);
        }
        return ctx.getString(R.string.ultimate_prompt_pill_touch);
    }

    public static String formatSwitchToast(Context ctx, String manualStyle, String effectiveStyle) {
        String desc;
        if (STYLE_PLAYSTATION.equals(effectiveStyle)) {
            desc = ctx.getString(R.string.ultimate_prompt_desc_ps);
        } else if (STYLE_NINTENDO.equals(effectiveStyle)) {
            desc = ctx.getString(R.string.ultimate_prompt_desc_switch);
        } else if (STYLE_XBOX.equals(effectiveStyle)) {
            desc = ctx.getString(R.string.ultimate_prompt_desc_xbox);
        } else {
            desc = ctx.getString(R.string.ultimate_prompt_desc_touch);
        }
        if (STYLE_AUTO.equals(normalizeManualStyle(manualStyle))) {
            return ctx.getString(R.string.ultimate_prompt_mode_auto, desc);
        }
        return ctx.getString(R.string.ultimate_prompt_switched, desc);
    }
}
