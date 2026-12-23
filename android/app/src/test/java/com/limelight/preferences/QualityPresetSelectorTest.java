package com.limelight.preferences;

import org.junit.Test;

import java.util.Arrays;
import java.util.Collections;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

public class QualityPresetSelectorTest {
    @Test
    public void choosesLargestPixelModeRegardlessOfInputOrder() {
        QualityPresetSelector.Mode chosen = QualityPresetSelector.chooseMaximum(Arrays.asList(
                new QualityPresetSelector.Mode(1920, 1080, 120),
                new QualityPresetSelector.Mode(3840, 2160, 60),
                new QualityPresetSelector.Mode(1280, 720, 90)));

        assertEquals("3840x2160", chosen.resolutionValue());
        assertEquals("60", chosen.fpsValue());
    }

    @Test
    public void tieBreaksSameResolutionByHigherFrameRate() {
        QualityPresetSelector.Mode chosen = QualityPresetSelector.chooseMaximum(Arrays.asList(
                new QualityPresetSelector.Mode(1920, 1080, 60),
                new QualityPresetSelector.Mode(1080, 1920, 120)));

        assertEquals("1920x1080", chosen.resolutionValue());
        assertEquals("120", chosen.fpsValue());
    }

    @Test
    public void ignoresInvalidAndNullModes() {
        QualityPresetSelector.Mode chosen = QualityPresetSelector.chooseMaximum(Arrays.asList(
                null,
                new QualityPresetSelector.Mode(0, 1080, 60),
                new QualityPresetSelector.Mode(1920, 1080, 0),
                new QualityPresetSelector.Mode(1280, 720, 60)));

        assertEquals("1280x720", chosen.resolutionValue());
    }

    @Test
    public void emptyOrNullModeListHasNoSelection() {
        assertNull(QualityPresetSelector.chooseMaximum(Collections.<QualityPresetSelector.Mode>emptyList()));
        assertNull(QualityPresetSelector.chooseMaximum(null));
    }

    @Test
    public void hdrIsOnlyDisabledForExplicitH264OnlyFormat() {
        assertTrue(QualityPresetSelector.isHdrIncompatibleVideoFormat("neverh265"));
        assertFalse(QualityPresetSelector.isHdrIncompatibleVideoFormat("auto"));
        assertFalse(QualityPresetSelector.isHdrIncompatibleVideoFormat("forceh265"));
        assertFalse(QualityPresetSelector.isHdrIncompatibleVideoFormat("forceav1"));
        assertFalse(QualityPresetSelector.isHdrIncompatibleVideoFormat(null));
    }
}
