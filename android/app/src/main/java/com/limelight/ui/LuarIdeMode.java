package com.limelight.ui;

import android.content.Context;
import android.content.SharedPreferences;

/**
 * Pure focus-region math and lightweight opt-in preferences for the
 * Experimental IDE & Window Companion Mode (OFF by default).
 */
public final class LuarIdeMode {
    public static final String FOCUS_FULL = "full";
    public static final String FOCUS_CHAT_RIGHT = "chat_right";
    public static final String FOCUS_CHAT_LEFT = "chat_left";
    public static final String FOCUS_CODE_CENTER = "code_center";
    public static final String FOCUS_TERMINAL_BOTTOM = "terminal_bottom";

    private static final String PREFS_NAME = "luar_play_ui";
    private static final String KEY_AUTO_FOCUS_PORTRAIT = "ide_auto_focus_portrait";
    private static final String KEY_PREFERRED_PORTRAIT_FOCUS = "ide_preferred_portrait_focus";
    private static final String KEY_PIN_PREFIX = "ide_pc_pin_";

    public static final class FocusTarget {
        public final float scale;
        public final float normCenterX;
        public final float normCenterY;

        public FocusTarget(float scale, float normCenterX, float normCenterY) {
            this.scale = scale;
            this.normCenterX = normCenterX;
            this.normCenterY = normCenterY;
        }
    }

    private LuarIdeMode() {
    }

    public static boolean isValidFocusId(String focusId) {
        return FOCUS_FULL.equals(focusId)
                || FOCUS_CHAT_RIGHT.equals(focusId)
                || FOCUS_CHAT_LEFT.equals(focusId)
                || FOCUS_CODE_CENTER.equals(focusId)
                || FOCUS_TERMINAL_BOTTOM.equals(focusId);
    }

    public static FocusTarget computeFocusTarget(String focusId, boolean isPortrait) {
        if (FOCUS_CHAT_RIGHT.equals(focusId)) {
            return new FocusTarget(isPortrait ? 2.4f : 2.0f, 0.84f, 0.50f);
        }
        if (FOCUS_CHAT_LEFT.equals(focusId)) {
            return new FocusTarget(isPortrait ? 2.4f : 2.0f, 0.16f, 0.50f);
        }
        if (FOCUS_CODE_CENTER.equals(focusId)) {
            return new FocusTarget(isPortrait ? 2.0f : 1.6f, 0.50f, 0.45f);
        }
        if (FOCUS_TERMINAL_BOTTOM.equals(focusId)) {
            return new FocusTarget(isPortrait ? 2.2f : 1.85f, 0.50f, 0.82f);
        }
        return new FocusTarget(1.0f, 0.50f, 0.50f);
    }

    public static void applyFocusToZoomController(LuarStreamZoomController zoom,
                                                  String focusId,
                                                  boolean isPortrait,
                                                  float viewWidth,
                                                  float viewHeight) {
        if (zoom == null) {
            return;
        }
        zoom.reset();
        if (FOCUS_FULL.equals(focusId) || viewWidth <= 0.0f || viewHeight <= 0.0f) {
            return;
        }
        FocusTarget target = computeFocusTarget(focusId, isPortrait);
        zoom.applyZoomAtFocalPoint(target.scale,
                viewWidth * 0.5f, viewHeight * 0.5f,
                0.0f, 0.0f, viewWidth, viewHeight);
        float panX = (0.5f - target.normCenterX) * viewWidth * target.scale;
        float panY = (0.5f - target.normCenterY) * viewHeight * target.scale;
        zoom.applyPanDelta(panX, panY, viewWidth, viewHeight);
    }

    public static String resolveFocusForOrientation(boolean isPortrait,
                                                    boolean autoFocusPortrait,
                                                    String preferredPortraitFocus) {
        if (!isPortrait) {
            return FOCUS_FULL;
        }
        if (!autoFocusPortrait) {
            return FOCUS_FULL;
        }
        if (isValidFocusId(preferredPortraitFocus) && !FOCUS_FULL.equals(preferredPortraitFocus)) {
            return preferredPortraitFocus;
        }
        return FOCUS_CHAT_RIGHT;
    }

    public static boolean isAutoFocusChatInPortrait(Context ctx) {
        if (ctx == null) {
            return true;
        }
        return ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
                .getBoolean(KEY_AUTO_FOCUS_PORTRAIT, true);
    }

    public static void setAutoFocusChatInPortrait(Context ctx, boolean enabled) {
        if (ctx == null) {
            return;
        }
        ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
                .edit().putBoolean(KEY_AUTO_FOCUS_PORTRAIT, enabled).apply();
    }

    public static String getPreferredPortraitFocus(Context ctx) {
        if (ctx == null) {
            return FOCUS_CHAT_RIGHT;
        }
        String stored = ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
                .getString(KEY_PREFERRED_PORTRAIT_FOCUS, FOCUS_CHAT_RIGHT);
        return (isValidFocusId(stored) && !FOCUS_FULL.equals(stored)) ? stored : FOCUS_CHAT_RIGHT;
    }

    public static void setPreferredPortraitFocus(Context ctx, String focusId) {
        if (ctx == null || !isValidFocusId(focusId) || FOCUS_FULL.equals(focusId)) {
            return;
        }
        ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
                .edit().putString(KEY_PREFERRED_PORTRAIT_FOCUS, focusId).apply();
    }

    public static String getSavedPinForComputer(Context ctx, String computerUuid) {
        if (ctx == null || computerUuid == null || computerUuid.trim().isEmpty()) {
            return "";
        }
        return ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
                .getString(KEY_PIN_PREFIX + computerUuid.trim(), "");
    }

    public static void savePinForComputer(Context ctx, String computerUuid, String pin) {
        if (ctx == null || computerUuid == null || computerUuid.trim().isEmpty()) {
            return;
        }
        ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
                .edit().putString(KEY_PIN_PREFIX + computerUuid.trim(), pin == null ? "" : pin.trim()).apply();
    }

    public static boolean isValidSixDigitPin(String pin) {
        if (pin == null || pin.length() != 6) {
            return false;
        }
        for (int i = 0; i < 6; i++) {
            char ch = pin.charAt(i);
            if (ch < '0' || ch > '9') {
                return false;
            }
        }
        return true;
    }
}
