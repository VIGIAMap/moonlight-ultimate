package com.limelight.utils;

import org.junit.Test;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotEquals;
import static org.junit.Assert.assertTrue;

public class LuarThemeTest {

    @Test
    public void normalizesKnownAndFallbackThemeIds() {
        assertEquals(LuarTheme.THEME_SUNSET, LuarTheme.normalizeThemeId(null));
        assertEquals(LuarTheme.THEME_SUNSET, LuarTheme.normalizeThemeId(""));
        assertEquals(LuarTheme.THEME_SUNSET, LuarTheme.normalizeThemeId("unknown"));
        assertEquals(LuarTheme.THEME_SUNSET, LuarTheme.normalizeThemeId("  SUNSET "));
        assertEquals(LuarTheme.THEME_CRIMSON, LuarTheme.normalizeThemeId("  CRIMSON "));
        assertEquals(LuarTheme.THEME_LUAR, LuarTheme.normalizeThemeId("luar"));
        assertEquals(LuarTheme.THEME_OBSIDIAN, LuarTheme.normalizeThemeId("  OBSIDIAN "));
        assertEquals(LuarTheme.THEME_EMBER, LuarTheme.normalizeThemeId("Ember"));
        assertEquals(LuarTheme.THEME_PAPER, LuarTheme.normalizeThemeId("paper"));
    }

    @Test
    public void returnsAllSixDistinctPalettesWithContrastingAccents() {
        String[] ids = LuarTheme.themeIds();
        assertEquals(6, ids.length);
        assertEquals(LuarTheme.THEME_SUNSET, ids[0]);
        for (String id : ids) {
            LuarTheme.Palette p = LuarTheme.paletteFor(id);
            assertEquals(id, p.id);
            assertNotEquals("accent and accentFg must differ for " + id, p.accent, p.accentFg);
            assertNotEquals("bg and fg must differ for " + id, p.bg, p.fg);
            assertNotEquals("ctaLight and ctaLightFg must differ for " + id, p.ctaLight, p.ctaLightFg);
            assertNotEquals("topGradStart and topGradEnd must differ for " + id, p.topGradStart, p.topGradEnd);
            assertNotEquals("heroSkyTop and heroSkyLow must differ for " + id, p.heroSkyTop, p.heroSkyLow);
        }
        // Desktop v6.2.0-ultimate.22 exact parity checks
        LuarTheme.Palette sunset = LuarTheme.paletteFor(LuarTheme.THEME_SUNSET);
        assertEquals(0xFF120B0F, sunset.bg);
        assertEquals(0xFFF5A64B, sunset.accent);
        assertEquals(0xFF441731, sunset.topGradStart);
        assertEquals(0xFFFCE9AE, sunset.heroSun);

        LuarTheme.Palette paper = LuarTheme.paletteFor(LuarTheme.THEME_PAPER);
        assertEquals(0xFFF4F1EC, paper.bg);
        assertEquals(0xFFC26D1F, paper.accent);
        assertEquals(0xFF1B1418, paper.ctaLight);

        assertFalse(sunset.isLight);
        assertFalse(LuarTheme.paletteFor(LuarTheme.THEME_CRIMSON).isLight);
        assertFalse(LuarTheme.paletteFor(LuarTheme.THEME_LUAR).isLight);
        assertFalse(LuarTheme.paletteFor(LuarTheme.THEME_OBSIDIAN).isLight);
        assertFalse(LuarTheme.paletteFor(LuarTheme.THEME_EMBER).isLight);
        assertTrue(paper.isLight);
    }

    @Test
    public void resolvesAutoThemeFromSystemNightMode() {
        assertEquals(LuarTheme.THEME_SUNSET,
                LuarTheme.resolveThemeIdForSystemMode(LuarTheme.THEME_AUTO, true));
        assertEquals(LuarTheme.THEME_PAPER,
                LuarTheme.resolveThemeIdForSystemMode(" AUTO ", false));
        assertEquals(LuarTheme.THEME_OBSIDIAN,
                LuarTheme.resolveThemeIdForSystemMode(LuarTheme.THEME_OBSIDIAN, false));
    }
}
