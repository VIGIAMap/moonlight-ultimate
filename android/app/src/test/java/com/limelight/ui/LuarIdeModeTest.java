package com.limelight.ui;

import org.junit.Test;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

public class LuarIdeModeTest {
    private static final float EPS = 0.001f;

    @Test
    public void pinAndFocusValidation_enforceStrictRules() {
        assertTrue(LuarIdeMode.isValidSixDigitPin("012345"));
        assertFalse(LuarIdeMode.isValidSixDigitPin("12345"));
        assertFalse(LuarIdeMode.isValidSixDigitPin("1234567"));
        assertFalse(LuarIdeMode.isValidSixDigitPin("12ab56"));

        assertTrue(LuarIdeMode.isValidFocusId(LuarIdeMode.FOCUS_FULL));
        assertTrue(LuarIdeMode.isValidFocusId(LuarIdeMode.FOCUS_CHAT_RIGHT));
        assertTrue(LuarIdeMode.isValidFocusId(LuarIdeMode.FOCUS_CHAT_LEFT));
        assertTrue(LuarIdeMode.isValidFocusId(LuarIdeMode.FOCUS_CODE_CENTER));
        assertTrue(LuarIdeMode.isValidFocusId(LuarIdeMode.FOCUS_TERMINAL_BOTTOM));
        assertFalse(LuarIdeMode.isValidFocusId("unknown"));
    }

    @Test
    public void resolveFocusForOrientation_adaptsPortraitAndLandscape() {
        assertEquals(LuarIdeMode.FOCUS_FULL,
                LuarIdeMode.resolveFocusForOrientation(false, true, LuarIdeMode.FOCUS_CHAT_RIGHT));
        assertEquals(LuarIdeMode.FOCUS_FULL,
                LuarIdeMode.resolveFocusForOrientation(true, false, LuarIdeMode.FOCUS_CHAT_RIGHT));
        assertEquals(LuarIdeMode.FOCUS_CHAT_RIGHT,
                LuarIdeMode.resolveFocusForOrientation(true, true, LuarIdeMode.FOCUS_CHAT_RIGHT));
        assertEquals(LuarIdeMode.FOCUS_CHAT_LEFT,
                LuarIdeMode.resolveFocusForOrientation(true, true, LuarIdeMode.FOCUS_CHAT_LEFT));
        assertEquals(LuarIdeMode.FOCUS_CHAT_RIGHT,
                LuarIdeMode.resolveFocusForOrientation(true, true, "invalid"));
        assertEquals(LuarIdeMode.FOCUS_CHAT_RIGHT,
                LuarIdeMode.resolveFocusForOrientation(true, true, LuarIdeMode.FOCUS_FULL));
    }

    @Test
    public void applyFocusToZoomController_framesChatRightLeftAndFull() {
        LuarStreamZoomController zoom = new LuarStreamZoomController();

        LuarIdeMode.applyFocusToZoomController(zoom, LuarIdeMode.FOCUS_CHAT_RIGHT, true, 1000f, 500f);
        assertTrue(zoom.getScale() > 2.0f);
        assertTrue(zoom.getPanX() < 0.0f);

        LuarIdeMode.applyFocusToZoomController(zoom, LuarIdeMode.FOCUS_CHAT_LEFT, true, 1000f, 500f);
        assertTrue(zoom.getScale() > 2.0f);
        assertTrue(zoom.getPanX() > 0.0f);

        LuarIdeMode.applyFocusToZoomController(zoom, LuarIdeMode.FOCUS_TERMINAL_BOTTOM, true, 1000f, 500f);
        assertTrue(zoom.getPanY() < 0.0f);

        LuarIdeMode.applyFocusToZoomController(zoom, LuarIdeMode.FOCUS_FULL, false, 1000f, 500f);
        assertEquals(1.0f, zoom.getScale(), EPS);
        assertEquals(0.0f, zoom.getPanX(), EPS);
        assertEquals(0.0f, zoom.getPanY(), EPS);
    }
}
