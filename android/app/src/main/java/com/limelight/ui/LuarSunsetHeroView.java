package com.limelight.ui;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RadialGradient;
import android.graphics.RectF;
import android.graphics.Shader;
import android.util.AttributeSet;
import android.view.View;

import com.limelight.utils.LuarTheme;

/**
 * Full-bleed Vodka / Luar Sunset skyline hero rendered directly on Canvas.
 * Uses the exact color tokens from LuarTheme.Palette so theme switches update
 * the sky, sun disc, skyline, water ripples, palms, and seamless bottom fade.
 */
public class LuarSunsetHeroView extends View {
    private LuarTheme.Palette palette = LuarTheme.paletteFor(LuarTheme.THEME_SUNSET);
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path path = new Path();
    private final RectF rect = new RectF();

    private int cachedW = -1;
    private int cachedH = -1;
    private String cachedThemeId = null;
    private LinearGradient skyShader;
    private RadialGradient glowShader;
    private LinearGradient fadeShader;

    public LuarSunsetHeroView(Context context) {
        super(context);
    }

    public LuarSunsetHeroView(Context context, AttributeSet attrs) {
        super(context, attrs);
    }

    public LuarSunsetHeroView(Context context, AttributeSet attrs, int defStyleAttr) {
        super(context, attrs, defStyleAttr);
    }

    public void setPalette(LuarTheme.Palette nextPalette) {
        if (nextPalette == null) {
            return;
        }
        this.palette = nextPalette;
        this.cachedThemeId = null;
        invalidate();
    }

    private void ensureShaders(int w, int h) {
        if (w == cachedW && h == cachedH && palette.id.equals(cachedThemeId) && skyShader != null) {
            return;
        }
        cachedW = w;
        cachedH = h;
        cachedThemeId = palette.id;

        skyShader = new LinearGradient(
                0f, 0f, 0f, h,
                new int[] { palette.heroSkyTop, palette.heroSkyMid, palette.heroSkyLow },
                new float[] { 0f, 0.56f, 1f },
                Shader.TileMode.CLAMP);

        float cx = w * 0.5f;
        float cy = h * 0.61f;
        float glowR = Math.max(w * 0.30f, h * 0.68f);
        glowShader = new RadialGradient(
                cx, cy, glowR,
                new int[] { withAlpha(palette.heroSun, 180), withAlpha(palette.heroSun, 45), Color.TRANSPARENT },
                new float[] { 0f, 0.52f, 1f },
                Shader.TileMode.CLAMP);

        fadeShader = new LinearGradient(
                0f, h * 0.42f, 0f, h,
                new int[] { Color.TRANSPARENT, withAlpha(palette.bg, 118), withAlpha(palette.bg, 250) },
                new float[] { 0f, 0.58f, 1f },
                Shader.TileMode.CLAMP);
    }

    private static int withAlpha(int color, int alpha) {
        return Color.argb(alpha, Color.red(color), Color.green(color), Color.blue(color));
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        int w = getWidth();
        int h = getHeight();
        if (w <= 0 || h <= 0) {
            return;
        }
        ensureShaders(w, h);

        // 1. Sky gradient
        paint.setStyle(Paint.Style.FILL);
        paint.setShader(skyShader);
        canvas.drawRect(0f, 0f, w, h, paint);

        // Subtle cloud ribbon
        paint.setShader(null);
        paint.setColor(withAlpha(palette.heroSun, 20));
        path.reset();
        path.moveTo(0f, h * 0.33f);
        path.quadTo(w * 0.16f, h * 0.22f, w * 0.30f, h * 0.30f);
        path.quadTo(w * 0.48f, h * 0.21f, w * 0.66f, h * 0.28f);
        path.quadTo(w * 0.84f, h * 0.22f, w, h * 0.31f);
        path.lineTo(w, h * 0.39f);
        path.lineTo(0f, h * 0.39f);
        path.close();
        canvas.drawPath(path, paint);

        // 2. Sun glow + crisp disc
        float cx = w * 0.5f;
        float cy = h * 0.61f;
        float sunR = Math.min(w * 0.18f, h * 0.33f);
        paint.setShader(glowShader);
        canvas.drawCircle(cx, cy, Math.max(w * 0.30f, h * 0.68f), paint);

        paint.setShader(null);
        paint.setColor(withAlpha(palette.heroSun, 240));
        canvas.drawCircle(cx, cy, sunR, paint);

        // 3. Horizon hills + water plane
        float horizonY = h * 0.72f;
        paint.setColor(withAlpha(palette.bg, 125));
        path.reset();
        path.moveTo(0f, horizonY - h * 0.02f);
        path.quadTo(w * 0.18f, horizonY - h * 0.10f, w * 0.35f, horizonY - h * 0.02f);
        path.quadTo(w * 0.58f, horizonY - h * 0.08f, w * 0.82f, horizonY - h * 0.03f);
        path.lineTo(w, horizonY - h * 0.05f);
        path.lineTo(w, h);
        path.lineTo(0f, h);
        path.close();
        canvas.drawPath(path, paint);

        paint.setColor(withAlpha(palette.bg, 178));
        canvas.drawRect(0f, horizonY, w, h, paint);

        // Reflection ripples
        paint.setColor(withAlpha(palette.heroSun, 82));
        float[] rippleWidths = { 0.24f, 0.18f, 0.28f, 0.13f, 0.19f };
        float[] rippleYs = { 0.755f, 0.79f, 0.825f, 0.86f, 0.895f };
        float rippleH = Math.max(2f, h * 0.014f);
        for (int i = 0; i < rippleWidths.length; i++) {
            float rw = Math.min(sunR * 2.1f, w * rippleWidths[i]);
            float ry = h * rippleYs[i];
            rect.set(cx - rw * 0.5f, ry, cx + rw * 0.5f, ry + rippleH);
            canvas.drawRoundRect(rect, rippleH, rippleH, paint);
        }

        // 4. City skyline silhouette
        float unitW = Math.min(w * 0.046f, h * 0.16f);
        float startX = cx - unitW * 4.2f;
        float[] bWidths = { 0.90f, 1.05f, 0.92f, 1.02f, 0.96f, 1.15f, 0.92f, 1.02f };
        float[] bHeights = { 0.17f, 0.31f, 0.24f, 0.38f, 0.28f, 0.34f, 0.21f, 0.14f };

        float bx = startX;
        int silhouetteColor = palette.isLight ? 0xFF1F141A : palette.bgElevated;
        int winColor = withAlpha(palette.heroSun, 185);
        for (int i = 0; i < bWidths.length; i++) {
            float bw = unitW * bWidths[i];
            float bh = h * bHeights[i];
            float top = horizonY - bh + h * 0.01f;
            paint.setColor(silhouetteColor);
            canvas.drawRect(bx, top, bx + bw, horizonY + h * 0.015f, paint);

            // Warm lit windows on taller towers
            if (bh > h * 0.19f) {
                paint.setColor(winColor);
                float ws = Math.max(3f, unitW * 0.13f);
                float gap = ws * 1.45f;
                for (float wy = top + gap; wy < horizonY - gap; wy += gap * 1.45f) {
                    if (((int) (wy + i * 7)) % 2 == 0) {
                        canvas.drawRect(bx + ws * 1.1f, wy, bx + ws * 2.1f, wy + ws, paint);
                    }
                    if (bw > ws * 4.5f && ((int) (wy + i * 3)) % 3 != 0) {
                        canvas.drawRect(bx + bw - ws * 2.1f, wy, bx + bw - ws * 1.1f, wy + ws, paint);
                    }
                }
            }
            bx += bw + unitW * 0.12f;
        }

        // 5. Framing palms (left and right)
        int palmColor = palette.isLight ? 0xFF170F13 : palette.bg;
        paint.setColor(palmColor);
        drawPalm(canvas, w * 0.10f, h, w * 0.125f, h * 0.34f, unitW * 0.22f, 1f);
        drawPalm(canvas, w * 0.90f, h, w * 0.875f, h * 0.31f, unitW * 0.22f, -1f);

        // 6. Seamless bottom fade into body bg
        paint.setShader(fadeShader);
        canvas.drawRect(0f, h * 0.42f, w, h, paint);
        paint.setShader(null);
    }

    private void drawPalm(Canvas canvas, float baseX, float baseY, float crownX, float crownY,
                          float trunkW, float dir) {
        path.reset();
        path.moveTo(baseX - trunkW * 0.6f, baseY);
        path.quadTo(baseX + dir * trunkW * 1.1f, (baseY + crownY) * 0.55f, crownX - trunkW * 0.2f, crownY);
        path.lineTo(crownX + trunkW * 0.3f, crownY);
        path.quadTo(baseX + dir * trunkW * 2.0f, (baseY + crownY) * 0.55f, baseX + trunkW * 0.6f, baseY);
        path.close();
        canvas.drawPath(path, paint);

        float span = Math.max(getWidth() * 0.11f, getHeight() * 0.34f);
        float[][] fronds = {
                { -0.95f, -0.05f, -0.50f, -0.18f },
                { -0.88f, -0.32f, -0.45f, -0.34f },
                { 0.18f, -0.42f, 0.72f, -0.34f },
                { 0.92f, -0.02f, 0.52f, -0.16f },
                { -0.62f, 0.38f, -0.35f, 0.08f },
                { 0.55f, 0.34f, 0.32f, 0.06f }
        };
        for (float[] f : fronds) {
            path.reset();
            path.moveTo(crownX, crownY);
            path.quadTo(crownX + f[2] * span, crownY + f[3] * span,
                    crownX + f[0] * span, crownY + f[1] * span);
            path.quadTo(crownX + f[2] * span * 0.78f, crownY + f[3] * span * 0.45f,
                    crownX, crownY + trunkW * 0.4f);
            path.close();
            canvas.drawPath(path, paint);
        }
    }
}
