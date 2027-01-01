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
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.ColorFilter;
import android.graphics.Paint;
import android.graphics.PixelFormat;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.os.Build;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowInsetsController;
import android.widget.LinearLayout;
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
    public static final String THEME_AUTO = "auto";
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
        public final int topGradStart;
        public final int topGradEnd;
        public final int heroSkyTop;
        public final int heroSkyMid;
        public final int heroSkyLow;
        public final int heroSun;
        public final int ctaLight;
        public final int ctaLightFg;

        Palette(String id, boolean isLight,
                int bg, int bgElevated, int surface, int surfaceHover,
                int border, int borderStrong,
                int fg, int fgMuted, int fgSubtle,
                int accent, int accentFg,
                int ok, int warn, int danger,
                int topGradStart, int topGradEnd,
                int heroSkyTop, int heroSkyMid, int heroSkyLow, int heroSun,
                int ctaLight, int ctaLightFg) {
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
            this.topGradStart = topGradStart;
            this.topGradEnd = topGradEnd;
            this.heroSkyTop = heroSkyTop;
            this.heroSkyMid = heroSkyMid;
            this.heroSkyLow = heroSkyLow;
            this.heroSun = heroSun;
            this.ctaLight = ctaLight;
            this.ctaLightFg = ctaLightFg;
        }
    }

    private static final Palette PALETTE_SUNSET = new Palette(
            THEME_SUNSET, false,
            0xFF120B0F, 0xFF1A1116, 0xFF21161C, 0xFF2E1F27,
            0xFF34232C, 0xFF4E3643,
            0xFFFBF5EE, 0xFFBCA7B0, 0xFF86707A,
            0xFFF5A64B, 0xFF160D0B,
            0xFF4ADE80, 0xFFF5A64B, 0xFFFB7185,
            0xFF441731, 0xFF1C0E17,
            0xFF3B1531, 0xFFA63A46, 0xFFEC8142, 0xFFFCE9AE,
            0xFFF7F1E8, 0xFF160D0B);

    private static final Palette PALETTE_CRIMSON = new Palette(
            THEME_CRIMSON, false,
            0xFF0B0B0D, 0xFF111114, 0xFF16161B, 0xFF222229,
            0xFF24242B, 0xFF34343E,
            0xFFF2F2F5, 0xFF9898A6, 0xFF6A6A78,
            0xFFE52535, 0xFFFFFFFF,
            0xFF4ADE80, 0xFFF5A64B, 0xFFFB7185,
            0xFF2A1015, 0xFF120C0E,
            0xFF250D14, 0xFF7B1A26, 0xFFB5302E, 0xFFFFD3B8,
            0xFFF7F1E8, 0xFF160D0B);

    private static final Palette PALETTE_LUAR = new Palette(
            THEME_LUAR, false,
            0xFF0B1118, 0xFF0D1721, 0xFF12202E, 0xFF173746,
            0xFF1C3443, 0xFF315365,
            0xFFEAF2F8, 0xFF9FB2C2, 0xFF71899A,
            0xFF35D6E8, 0xFF08141B,
            0xFF4ADE80, 0xFFF5A64B, 0xFFFB7185,
            0xFF122938, 0xFF0D1822,
            0xFF0C2133, 0xFF1B4E6B, 0xFF35A4B8, 0xFFD4F7FC,
            0xFFF7F1E8, 0xFF160D0B);

    private static final Palette PALETTE_OBSIDIAN = new Palette(
            THEME_OBSIDIAN, false,
            0xFF0C0C0C, 0xFF121212, 0xFF1A1A1A, 0xFF242424,
            0xFF2B2B2B, 0xFF454545,
            0xFFEAF2F8, 0xFF9FB2C2, 0xFF71899A,
            0xFFE6EDF3, 0xFF0C0C0C,
            0xFF4ADE80, 0xFFF5A64B, 0xFFFB7185,
            0xFF1A1A1E, 0xFF111113,
            0xFF18181C, 0xFF303038, 0xFF4B4B55, 0xFFE6EDF3,
            0xFFF7F1E8, 0xFF160D0B);

    private static final Palette PALETTE_EMBER = new Palette(
            THEME_EMBER, false,
            0xFF1B0D2A, 0xFF241236, 0xFF311847, 0xFF3F205A,
            0xFF4E2A6E, 0xFF7E4AA6,
            0xFFFFF4E8, 0xFFD6B6DD, 0xFFA686BA,
            0xFFFFB64D, 0xFF1B0D2A,
            0xFF6EE7B0, 0xFFFFDF7A, 0xFFFB7185,
            0xFF36184E, 0xFF200F30,
            0xFF2D1247, 0xFF7A2D66, 0xFFD97F3A, 0xFFFFE79B,
            0xFFF7F1E8, 0xFF160D0B);

    private static final Palette PALETTE_PAPER = new Palette(
            THEME_PAPER, true,
            0xFFF4F1EC, 0xFFFFFFFF, 0xFFEAE5DE, 0xFFDFD9D0,
            0xFFCFC8BE, 0xFFA89F92,
            0xFF1B1418, 0xFF5C4E55, 0xFF7F6E76,
            0xFFC26D1F, 0xFFFFFFFF,
            0xFF15803D, 0xFFB45309, 0xFFBE123C,
            0xFFEFE7DC, 0xFFE5DDD2,
            0xFF3F2138, 0xFF9F4754, 0xFFE8934E, 0xFFFCE9AE,
            0xFF1B1418, 0xFFFFFFFF);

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

    public static String resolveThemeIdForSystemMode(String rawId, boolean isNightMode) {
        if (rawId != null && THEME_AUTO.equalsIgnoreCase(rawId.trim())) {
            return isNightMode ? THEME_SUNSET : THEME_PAPER;
        }
        return normalizeThemeId(rawId);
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

    public static GradientDrawable createTopBarBackground(Palette p) {
        return new GradientDrawable(
                GradientDrawable.Orientation.TOP_BOTTOM,
                new int[] { p.topGradStart, p.topGradEnd });
    }

    public static GradientDrawable createPillContainer(Palette p, float radiusPx, int borderPx) {
        GradientDrawable d = new GradientDrawable();
        d.setShape(GradientDrawable.RECTANGLE);
        d.setCornerRadius(radiusPx);
        d.setColor(p.isLight ? 0x1A1B1418 : 0x5A000000);
        d.setStroke(Math.max(1, borderPx), p.border);
        return d;
    }

    public static Drawable createFocusableCard(Palette p, float radiusPx, int borderPx, int focusBorderPx) {
        GradientDrawable focused = new GradientDrawable();
        focused.setShape(GradientDrawable.RECTANGLE);
        focused.setCornerRadius(radiusPx);
        focused.setColor(p.surface);
        focused.setStroke(Math.max(2, focusBorderPx), p.accent);

        GradientDrawable pressed = new GradientDrawable();
        pressed.setShape(GradientDrawable.RECTANGLE);
        pressed.setCornerRadius(radiusPx);
        pressed.setColor(p.surfaceHover);
        pressed.setStroke(Math.max(2, borderPx), p.accent);

        GradientDrawable normal = new GradientDrawable();
        normal.setShape(GradientDrawable.RECTANGLE);
        normal.setCornerRadius(radiusPx);
        normal.setColor(p.bgElevated);
        normal.setStroke(Math.max(1, borderPx), p.border);

        StateListDrawable states = new StateListDrawable();
        states.addState(new int[] { android.R.attr.state_focused }, focused);
        states.addState(new int[] { android.R.attr.state_selected }, focused);
        states.addState(new int[] { android.R.attr.state_pressed }, pressed);
        states.addState(new int[] {}, normal);
        return states;
    }

    public static Drawable createUnderlineTabBackground(final int accentColor, final boolean active,
                                                        final int focusRingColor, final int underlinePx,
                                                        final float focusRadiusPx) {
        Drawable normal = new Drawable() {
            private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);

            @Override
            public void draw(Canvas canvas) {
                if (!active) {
                    return;
                }
                Rect b = getBounds();
                if (b.isEmpty()) {
                    return;
                }
                paint.setStyle(Paint.Style.FILL);
                paint.setColor(accentColor);
                float h = Math.max(2f, underlinePx);
                canvas.drawRect(b.left, b.bottom - h, b.right, b.bottom, paint);
            }

            @Override
            public void setAlpha(int alpha) {
                paint.setAlpha(alpha);
            }

            @Override
            public void setColorFilter(ColorFilter colorFilter) {
                paint.setColorFilter(colorFilter);
            }

            @Override
            public int getOpacity() {
                return PixelFormat.TRANSLUCENT;
            }
        };

        GradientDrawable focused = new GradientDrawable();
        focused.setShape(GradientDrawable.RECTANGLE);
        focused.setCornerRadius(focusRadiusPx);
        focused.setColor(0x22FFFFFF);
        focused.setStroke(Math.max(2, underlinePx), focusRingColor);

        StateListDrawable states = new StateListDrawable();
        states.addState(new int[] { android.R.attr.state_focused }, focused);
        states.addState(new int[] { android.R.attr.state_pressed }, focused);
        states.addState(new int[] {}, normal);
        return states;
    }

    public static Drawable createSplitSwatchDrawable(final int leftColor, final int rightColor,
                                                       final boolean selected, final int ringColor,
                                                       final int strokePx) {
        return new Drawable() {
            private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
            private final RectF oval = new RectF();

            @Override
            public void draw(Canvas canvas) {
                Rect b = getBounds();
                if (b.isEmpty()) {
                    return;
                }
                float inset = Math.max(1f, strokePx * (selected ? 1.4f : 0.9f));
                oval.set(b.left + inset, b.top + inset, b.right - inset, b.bottom - inset);

                paint.setStyle(Paint.Style.FILL);
                paint.setColor(leftColor);
                canvas.drawArc(oval, 90f, 180f, true, paint);
                paint.setColor(rightColor);
                canvas.drawArc(oval, -90f, 180f, true, paint);

                paint.setStyle(Paint.Style.STROKE);
                paint.setStrokeWidth(Math.max(1.5f, strokePx * (selected ? 1.15f : 0.65f)));
                paint.setColor(ringColor);
                canvas.drawOval(oval, paint);
            }

            @Override
            public void setAlpha(int alpha) {
                paint.setAlpha(alpha);
            }

            @Override
            public void setColorFilter(ColorFilter colorFilter) {
                paint.setColorFilter(colorFilter);
            }

            @Override
            public int getOpacity() {
                return PixelFormat.TRANSLUCENT;
            }
        };
    }

    public static void showThemePickerDialog(final Activity activity, final Runnable onThemeChanged) {
        if (activity == null || activity.isFinishing()) {
            return;
        }
        final Palette current = current(activity);
        final String[] ids = themeIds();
        final float d = activity.getResources().getDisplayMetrics().density;
        int pad = Math.round(18 * d);

        LinearLayout container = new LinearLayout(activity);
        container.setOrientation(LinearLayout.VERTICAL);
        container.setBackgroundColor(current.bgElevated);
        container.setPadding(pad, Math.round(10 * d), pad, Math.round(10 * d));

        final AlertDialog[] dialogRef = new AlertDialog[1];
        for (final String id : ids) {
            final Palette pal = paletteFor(id);
            final boolean isSelected = id.equals(current.id);

            LinearLayout row = new LinearLayout(activity);
            row.setOrientation(LinearLayout.HORIZONTAL);
            row.setGravity(Gravity.CENTER_VERTICAL);
            row.setPadding(Math.round(12 * d), Math.round(10 * d), Math.round(12 * d), Math.round(10 * d));
            row.setClickable(true);
            row.setFocusable(true);
            row.setBackground(createFocusablePill(
                    isSelected ? current.surface : Color.TRANSPARENT,
                    isSelected ? current.accent : Color.TRANSPARENT,
                    current.accent,
                    14 * d,
                    Math.round((isSelected ? 1.5f : 1f) * d),
                    Math.round(2.5f * d)));

            LinearLayout.LayoutParams rowLp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            rowLp.bottomMargin = Math.round(6 * d);
            row.setLayoutParams(rowLp);

            View swatch = new View(activity);
            int swSize = Math.round(30 * d);
            LinearLayout.LayoutParams swLp = new LinearLayout.LayoutParams(swSize, swSize);
            swLp.rightMargin = Math.round(12 * d);
            swLp.setMarginEnd(Math.round(12 * d));
            swatch.setLayoutParams(swLp);
            swatch.setBackground(createSplitSwatchDrawable(
                    pal.bg, pal.accent, isSelected,
                    isSelected ? current.fg : current.borderStrong,
                    Math.round(2 * d)));
            row.addView(swatch);

            TextView label = new TextView(activity);
            label.setText(displayName(activity, id));
            label.setTextColor(isSelected ? current.accent : current.fg);
            label.setTextSize(14f);
            label.setTypeface(null, isSelected ? android.graphics.Typeface.BOLD : android.graphics.Typeface.NORMAL);
            LinearLayout.LayoutParams lblLp = new LinearLayout.LayoutParams(
                    0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
            label.setLayoutParams(lblLp);
            row.addView(label);

            if (isSelected) {
                TextView check = new TextView(activity);
                check.setText("✓");
                check.setTextColor(current.accent);
                check.setTextSize(15f);
                check.setTypeface(null, android.graphics.Typeface.BOLD);
                row.addView(check);
            }

            row.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    setThemeId(activity, id);
                    if (dialogRef[0] != null) {
                        dialogRef[0].dismiss();
                    }
                    if (onThemeChanged != null) {
                        onThemeChanged.run();
                    }
                }
            });
            container.addView(row);
        }

        AlertDialog dialog = new AlertDialog.Builder(activity)
                .setTitle(R.string.ultimate_theme_title)
                .setView(container)
                .setNegativeButton(android.R.string.cancel, null)
                .create();
        dialogRef[0] = dialog;
        dialog.show();
    }

    public static GradientDrawable createHeroSunsetBackground(Palette p, float radiusPx, int borderPx) {
        int[] colors = new int[] { p.heroSkyTop, p.heroSkyMid, p.heroSkyLow };
        GradientDrawable bg = new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, colors);
        bg.setShape(GradientDrawable.RECTANGLE);
        bg.setCornerRadius(radiusPx);
        if (borderPx > 0) {
            bg.setStroke(borderPx, p.borderStrong);
        }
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
            window.setStatusBarColor(palette.topGradStart);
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

        String keyStoreInfo = "unavailable";
        try {
            keyStoreInfo = new LuarIdeSecureStore(ctx).describeKeyProtectionLevel();
        } catch (Exception ignored) {
        }

        String deviceProfile = "unavailable";
        try {
            deviceProfile = LuarDeviceProfile.describeSummary(ctx);
        } catch (Exception ignored) {
        }

        return "Luar Play Android — Diagnóstico\n"
                + "Versão: " + versionName + "\n"
                + "Dispositivo: " + Build.MANUFACTURER + " " + Build.MODEL + "\n"
                + "Perfil: " + deviceProfile + "\n"
                + "Android: " + Build.VERSION.RELEASE + " (SDK " + Build.VERSION.SDK_INT + ")\n"
                + "Tema: " + getThemeId(ctx) + "\n"
                + "Rede: " + netType + "\n"
                + "IDE KeyStore: " + keyStoreInfo + "\n"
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
