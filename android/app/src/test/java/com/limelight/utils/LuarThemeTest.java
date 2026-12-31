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
        }
        assertFalse(LuarTheme.paletteFor(LuarTheme.THEME_SUNSET).isLight);
        assertFalse(LuarTheme.paletteFor(LuarTheme.THEME_CRIMSON).isLight);
        assertFalse(LuarTheme.paletteFor(LuarTheme.THEME_LUAR).isLight);
        assertFalse(LuarTheme.paletteFor(LuarTheme.THEME_OBSIDIAN).isLight);
        assertFalse(LuarTheme.paletteFor(LuarTheme.THEME_EMBER).isLight);
        assertTrue(LuarTheme.paletteFor(LuarTheme.THEME_PAPER).isLight);
    }
}
