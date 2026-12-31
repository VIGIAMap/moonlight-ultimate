package com.limelight.utils;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.UiModeManager;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.DialogInterface;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.graphics.Color;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.os.Build;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowInsetsController;
import android.widget.TextView;
import android.widget.Toast;

import com.limelight.R;
import com.limelight.computers.ComputerDatabaseManager;

/**
 * Unified 14-token design system, 4 themes, What's New dialog, and safe
 * 1-click diagnostics report for Luar Play Android (zero AndroidX).
 * Shares exact color tokens with Luar Play Desktop (Qt/QML) and Web.
 */
public final class LuarTheme {
    public static final String THEME_SUNSET = "sunset";
    public static final String THEME_CRIMSON = "crimson";
    public static final String THEME_LUAR = "luar";
    public static final String THEME_OBSIDIAN = "obsidian";
    public static final String THEME_EMBER = "ember";
    public static final String THEME_PAPER = "paper";

    private static final String PREFS_NAME = "luar_play_ui";
    private static final String KEY_THEME_ID = "theme_id";
    private static final String KEY_MIGRATED_CRIMSON_V27 = "migrated_crimson_v27";
    private static final String KEY_MIGRATED_SUNSET_V34 = "migrated_sunset_v34";
    private static final String KEY_LAST_SEEN_VERSION = "last_seen_version";

    public static final class Palette {
        public final String id;
        public final boolean isLight;
        public final int bg;
        public final int bgElevated;
        public final int surface;
        public final int surfaceHover;
        public final int border;
        public final int borderStrong;
        public final int fg;
        public final int fgMuted;
        public final int fgSubtle;
        public final int accent;
        public final int accentFg;
        public final int ok;
        public final int warn;
        public final int danger;

        Palette(String id, boolean isLight,
                int bg, int bgElevated, int surface, int surfaceHover,
                int border, int borderStrong,
                int fg, int fgMuted, int fgSubtle,
                int accent, int accentFg,
                int ok, int warn, int danger) {
            this.id = id;
            this.isLight = isLight;
            this.bg = bg;
            this.bgElevated = bgElevated;
            this.surface = surface;
            this.surfaceHover = surfaceHover;
            this.border = border;
            this.borderStrong = borderStrong;
            this.fg = fg;
            this.fgMuted = fgMuted;
            this.fgSubtle = fgSubtle;
            this.accent = accent;
            this.accentFg = accentFg;
            this.ok = ok;
            this.warn = warn;
            this.danger = danger;
        }
    }

    private static final Palette PALETTE_SUNSET = new Palette(
            THEME_SUNSET, false,
            0xFF120B0F, 0xFF1A1116, 0xFF21161C, 0xFF2E1F27,
            0xFF34232C, 0xFF4E3643,
            0xFFFBF5EE, 0xFFBCA7B0, 0xFF86707A,
            0xFFF5A64B, 0xFF160D0B,
            0xFF4ADE80, 0xFFF5A64B, 0xFFFB7185);

    private static final Palette PALETTE_CRIMSON = new Palette(
            THEME_CRIMSON, false,
            0xFF0B0B0D, 0xFF111114, 0xFF16161B, 0xFF222229,
            0xFF24242B, 0xFF34343E,
            0xFFF2F2F5, 0xFF9898A6, 0xFF6A6A78,
            0xFFE52535, 0xFFFFFFFF,
            0xFF2FD17A, 0xFFF5A623, 0xFFFF5A6A);

    private static final Palette PALETTE_LUAR = new Palette(
            THEME_LUAR, false,
            0xFF0B1118, 0xFF0D1721, 0xFF12202E, 0xFF173746,
            0xFF1C3443, 0xFF315365,
            0xFFEAF2F8, 0xFF9FB2C2, 0xFF71899A,
            0xFF35D6E8, 0xFF08141B,
            0xFF27C58B, 0xFFF5A623, 0xFFFF6B7D);

    private static final Palette PALETTE_OBSIDIAN = new Palette(
            THEME_OBSIDIAN, false,
            0xFF0C0C0C, 0xFF121212, 0xFF1A1A1A, 0xFF242424,
            0xFF2B2B2B, 0xFF454545,
            0xFFEAF2F8, 0xFF9FB2C2, 0xFF71899A,
            0xFFE6EDF3, 0xFF0C0C0C,
            0xFF27C58B, 0xFFF5A623, 0xFFFF6B7D);

    private static final Palette PALETTE_EMBER = new Palette(
            THEME_EMBER, false,
            0xFF1B0D2A, 0xFF241236, 0xFF311847, 0xFF3F205A,
            0xFF4E2A6E, 0xFF7E4AA6,
            0xFFFFF4E8, 0xFFD6B6DD, 0xFFA686BA,
            0xFFFFB64D, 0xFF1B0D2A,
            0xFF6EE7B0, 0xFFFFDF7A, 0xFFFF6B7D);

    private static final Palette PALETTE_PAPER = new Palette(
            THEME_PAPER, true,
            0xFFF2F5F8, 0xFFFFFFFF, 0xFFE6ECF2, 0xFFD9E2EC,
            0xFFC7D2DE, 0xFF9FB0C2,
            0xFF13202B, 0xFF4A5D6E, 0xFF6E8294,
            0xFF0086A8, 0xFFFFFFFF,
            0xFF0E8A5F, 0xFFB86E00, 0xFFC6384B);

    private LuarTheme() {
    }

    public static String[] themeIds() {
        return new String[] { THEME_SUNSET, THEME_CRIMSON, THEME_LUAR, THEME_OBSIDIAN, THEME_EMBER, THEME_PAPER };
    }

    public static String normalizeThemeId(String raw) {
        if (raw == null) {
            return THEME_SUNSET;
        }
        String lower = raw.trim().toLowerCase(java.util.Locale.ROOT);
        if (THEME_CRIMSON.equals(lower) || THEME_LUAR.equals(lower)
                || THEME_OBSIDIAN.equals(lower) || THEME_EMBER.equals(lower)
                || THEME_PAPER.equals(lower)) {
            return lower;
        }
        return THEME_SUNSET;
    }

    public static Palette paletteFor(String rawId) {
        String id = normalizeThemeId(rawId);
        if (THEME_CRIMSON.equals(id)) {
            return PALETTE_CRIMSON;
        }
        if (THEME_LUAR.equals(id)) {
            return PALETTE_LUAR;
        }
        if (THEME_OBSIDIAN.equals(id)) {
            return PALETTE_OBSIDIAN;
        }
        if (THEME_EMBER.equals(id)) {
            return PALETTE_EMBER;
        }
        if (THEME_PAPER.equals(id)) {
            return PALETTE_PAPER;
        }
        return PALETTE_SUNSET;
    }

    public static String displayName(Context ctx, String rawId) {
        String id = normalizeThemeId(rawId);
        if (THEME_CRIMSON.equals(id)) {
            return ctx.getString(R.string.ultimate_theme_crimson);
        }
        if (THEME_LUAR.equals(id)) {
            return ctx.getString(R.string.ultimate_theme_luar);
        }
        if (THEME_OBSIDIAN.equals(id)) {
            return ctx.getString(R.string.ultimate_theme_obsidian);
        }
        if (THEME_EMBER.equals(id)) {
            return ctx.getString(R.string.ultimate_theme_ember);
        }
        if (THEME_PAPER.equals(id)) {
            return ctx.getString(R.string.ultimate_theme_paper);
        }
        return ctx.getString(R.string.ultimate_theme_sunset);
    }

    public static String getThemeId(Context ctx) {
        SharedPreferences sp = ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
        String stored = sp.getString(KEY_THEME_ID, "");
        if (!sp.getBoolean(KEY_MIGRATED_SUNSET_V34, false)) {
            String trimmed = stored == null ? "" : stored.trim();
            String next = (trimmed.isEmpty()
                    || THEME_LUAR.equalsIgnoreCase(trimmed)
                    || THEME_CRIMSON.equalsIgnoreCase(trimmed))
                    ? THEME_SUNSET
                    : normalizeThemeId(trimmed);
            sp.edit()
                    .putString(KEY_THEME_ID, next)
                    .putBoolean(KEY_MIGRATED_CRIMSON_V27, true)
                    .putBoolean(KEY_MIGRATED_SUNSET_V34, true)
                    .apply();
            return next;
        }
        return normalizeThemeId(stored);
    }

    public static boolean isTelevision(Context ctx) {
        if (ctx == null) {
            return false;
        }
        try {
            UiModeManager uiModeManager = (UiModeManager) ctx.getSystemService(Context.UI_MODE_SERVICE);
            if (uiModeManager != null
                    && uiModeManager.getCurrentModeType() == Configuration.UI_MODE_TYPE_TELEVISION) {
                return true;
            }
            PackageManager pm = ctx.getPackageManager();
            return pm != null && pm.hasSystemFeature(PackageManager.FEATURE_LEANBACK);
        } catch (RuntimeException ignored) {
            return false;
        }
    }

    /** Creates a pill drawable with a high-contrast D-Pad focus ring for TV Box / Android TV. */
    public static Drawable createFocusablePill(int fillColor, int borderColor,
                                               int focusBorderColor, float radiusPx,
                                               int borderPx, int focusBorderPx) {
        GradientDrawable focused = new GradientDrawable();
        focused.setShape(GradientDrawable.RECTANGLE);
        focused.setCornerRadius(radiusPx);
        focused.setColor(fillColor == Color.TRANSPARENT ? 0x33FFFFFF : fillColor);
        focused.setStroke(Math.max(2, focusBorderPx), focusBorderColor);

        GradientDrawable pressed = new GradientDrawable();
        pressed.setShape(GradientDrawable.RECTANGLE);
        pressed.setCornerRadius(radiusPx);
        pressed.setColor(fillColor == Color.TRANSPARENT ? 0x26FFFFFF : fillColor);
        pressed.setStroke(Math.max(2, focusBorderPx), focusBorderColor);

        GradientDrawable normal = new GradientDrawable();
        normal.setShape(GradientDrawable.RECTANGLE);
        normal.setCornerRadius(radiusPx);
        normal.setColor(fillColor);
        normal.setStroke(Math.max(1, borderPx), borderColor);

        StateListDrawable states = new StateListDrawable();
        states.addState(new int[] { android.R.attr.state_focused }, focused);
        states.addState(new int[] { android.R.attr.state_pressed }, pressed);
        states.addState(new int[] {}, normal);
        return states;
    }

    public static GradientDrawable createHeroSunsetBackground(Palette p, float radiusPx, int borderPx) {
        int[] colors;
        if (THEME_SUNSET.equals(p.id)) {
            colors = new int[] { 0xFF3B1531, 0xFFA63A46, 0xFFEC8142 };
        } else if (THEME_CRIMSON.equals(p.id)) {
            colors = new int[] { 0xFF250D14, 0xFF7B1A26, 0xFF301218 };
        } else if (THEME_EMBER.equals(p.id)) {
            colors = new int[] { 0xFF2D1247, 0xFF7A2D66, 0xFF3B1C54 };
        } else if (THEME_OBSIDIAN.equals(p.id)) {
            colors = new int[] { 0xFF18181C, 0xFF26262E, 0xFF121215 };
        } else if (THEME_PAPER.equals(p.id)) {
            colors = new int[] { 0xFF3F2138, 0xFF9F4754, 0xFFE8934E };
        } else {
            colors = new int[] { 0xFF0C2133, 0xFF1B4E6B, 0xFF12202E };
        }
        GradientDrawable bg = new GradientDrawable(GradientDrawable.Orientation.TL_BR, colors);
        bg.setShape(GradientDrawable.RECTANGLE);
        bg.setCornerRadius(radiusPx);
        bg.setStroke(Math.max(1, borderPx), p.borderStrong);
        return bg;
    }

    public static void setThemeId(Context ctx, String themeId) {
        ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
                .edit()
                .putString(KEY_THEME_ID, normalizeThemeId(themeId))
                .apply();
    }

    public static Palette current(Context ctx) {
        return paletteFor(getThemeId(ctx));
    }

    public static void applyWindowChrome(Activity activity, Palette palette) {
        if (activity == null || palette == null) {
            return;
        }
        Window window = activity.getWindow();
        if (window == null) {
            return;
        }
        window.setBackgroundDrawable(new ColorDrawable(palette.bg));
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.LOLLIPOP) {
            window.setStatusBarColor(palette.bgElevated);
            window.setNavigationBarColor(palette.bgElevated);
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            WindowInsetsController controller = window.getInsetsController();
            if (controller != null) {
                int mask = WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS
                        | WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS;
                controller.setSystemBarsAppearance(palette.isLight ? mask : 0, mask);
            }
        } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
            View decor = window.getDecorView();
            if (decor != null) {
                int flags = decor.getSystemUiVisibility();
                if (palette.isLight) {
                    flags |= View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR;
                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                        flags |= View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR;
                    }
                } else {
                    flags &= ~View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR;
                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                        flags &= ~View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR;
                    }
                }
                decor.setSystemUiVisibility(flags);
            }
        }
    }

    /** Updates TextView colors across a container so Paper (Light) theme keeps strong readability. */
    public static void applyTextContrast(View root, Palette palette, int... skipIds) {
        if (root == null || palette == null) {
            return;
        }
        if (skipIds != null) {
            int id = root.getId();
            for (int skip : skipIds) {
                if (id == skip) {
                    return;
                }
            }
        }
        if (root instanceof TextView) {
            TextView tv = (TextView) root;
            if (tv.getTypeface() != null && tv.getTypeface().isBold()) {
                tv.setTextColor(palette.fg);
            } else {
                tv.setTextColor(palette.fgMuted);
            }
        } else if (root instanceof ViewGroup) {
            ViewGroup group = (ViewGroup) root;
            for (int i = 0; i < group.getChildCount(); i++) {
                applyTextContrast(group.getChildAt(i), palette, skipIds);
            }
        }
    }

    public static boolean hasUnseenWhatsNew(Context ctx, String versionName) {
        if (versionName == null || versionName.isEmpty()) {
            return false;
        }
        String seen = ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
                .getString(KEY_LAST_SEEN_VERSION, "");
        return !versionName.equals(seen);
    }

    public static void markWhatsNewSeen(Context ctx, String versionName) {
        if (versionName == null || versionName.isEmpty()) {
            return;
        }
        ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
                .edit()
                .putString(KEY_LAST_SEEN_VERSION, versionName)
                .apply();
    }

    public static void showWhatsNewDialog(final Activity activity, final String versionName, boolean force) {
        if (activity == null || activity.isFinishing()) {
            return;
        }
        if (!force && !hasUnseenWhatsNew(activity, versionName)) {
            return;
        }
        new AlertDialog.Builder(activity)
                .setTitle(activity.getString(R.string.ultimate_whats_new_title, versionName))
                .setMessage(R.string.ultimate_whats_new_body)
                .setPositiveButton(R.string.ultimate_whats_new_ok, new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface dialog, int which) {
                        markWhatsNewSeen(activity, versionName);
                    }
                })
                .setOnCancelListener(new DialogInterface.OnCancelListener() {
                    @Override
                    public void onCancel(DialogInterface dialog) {
                        markWhatsNewSeen(activity, versionName);
                    }
                })
                .show();
    }

    public static String buildDiagnosticsReport(Context ctx, String versionName) {
        String netType = "unknown";
        try {
            ConnectivityManager cm = (ConnectivityManager) ctx.getSystemService(Context.CONNECTIVITY_SERVICE);
            if (cm != null && Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
                Network active = cm.getActiveNetwork();
                NetworkCapabilities caps = active != null ? cm.getNetworkCapabilities(active) : null;
                if (caps == null) {
                    netType = "offline";
                } else if (caps.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET)) {
                    netType = "ethernet";
                } else if (caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)) {
                    netType = "wifi";
                } else if (caps.hasTransport(NetworkCapabilities.TRANSPORT_CELLULAR)) {
                    netType = "cellular";
                } else {
                    netType = "other";
                }
            }
        } catch (Exception ignored) {
        }

        int savedPcs = -1;
        ComputerDatabaseManager db = null;
        try {
            db = new ComputerDatabaseManager(ctx);
            savedPcs = db.getAllComputers().size();
        } catch (Exception ignored) {
        } finally {
            if (db != null) {
                try {
                    db.close();
                } catch (Exception ignored) {
                }
            }
        }

        return "Luar Play Android — Diagnóstico\n"
                + "Versão: " + versionName + "\n"
                + "Dispositivo: " + Build.MANUFACTURER + " " + Build.MODEL + "\n"
                + "Android: " + Build.VERSION.RELEASE + " (SDK " + Build.VERSION.SDK_INT + ")\n"
                + "Tema: " + getThemeId(ctx) + "\n"
                + "Rede: " + netType + "\n"
                + "PCs guardados: " + (savedPcs >= 0 ? String.valueOf(savedPcs) : "indisponível");
    }

    public static void copyDiagnostics(Context ctx, String versionName) {
        ClipboardManager cm = (ClipboardManager) ctx.getSystemService(Context.CLIPBOARD_SERVICE);
        if (cm != null) {
            cm.setPrimaryClip(ClipData.newPlainText(
                    "Luar Play Diagnostics",
                    buildDiagnosticsReport(ctx, versionName)));
            Toast.makeText(ctx, R.string.ultimate_diagnostics_copied, Toast.LENGTH_SHORT).show();
        }
    }
}
