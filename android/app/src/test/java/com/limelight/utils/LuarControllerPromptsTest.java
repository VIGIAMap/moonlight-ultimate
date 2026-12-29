package com.limelight.utils;

import org.junit.Test;

import static org.junit.Assert.assertEquals;

public class LuarControllerPromptsTest {

    @Test
    public void normalizesAndCyclesAllFiveManualStyles() {
        assertEquals(LuarControllerPrompts.STYLE_AUTO, LuarControllerPrompts.normalizeManualStyle(null));
        assertEquals(LuarControllerPrompts.STYLE_AUTO, LuarControllerPrompts.normalizeManualStyle(""));
        assertEquals(LuarControllerPrompts.STYLE_AUTO, LuarControllerPrompts.normalizeManualStyle("steam"));
        assertEquals(LuarControllerPrompts.STYLE_PLAYSTATION,
                LuarControllerPrompts.normalizeManualStyle(" PlayStation "));
        assertEquals(LuarControllerPrompts.STYLE_NINTENDO,
                LuarControllerPrompts.normalizeManualStyle("NINTENDO"));

        assertEquals(LuarControllerPrompts.STYLE_XBOX,
                LuarControllerPrompts.cycleManualStyle(LuarControllerPrompts.STYLE_AUTO));
        assertEquals(LuarControllerPrompts.STYLE_PLAYSTATION,
                LuarControllerPrompts.cycleManualStyle(LuarControllerPrompts.STYLE_XBOX));
        assertEquals(LuarControllerPrompts.STYLE_NINTENDO,
                LuarControllerPrompts.cycleManualStyle(LuarControllerPrompts.STYLE_PLAYSTATION));
        assertEquals(LuarControllerPrompts.STYLE_TOUCH,
                LuarControllerPrompts.cycleManualStyle(LuarControllerPrompts.STYLE_NINTENDO));
        assertEquals(LuarControllerPrompts.STYLE_AUTO,
                LuarControllerPrompts.cycleManualStyle(LuarControllerPrompts.STYLE_TOUCH));
    }

    @Test
    public void classifiesControllersByVendorIdAndNameFallback() {
        assertEquals(LuarControllerPrompts.STYLE_PLAYSTATION,
                LuarControllerPrompts.classifyController(LuarControllerPrompts.VENDOR_SONY, "Wireless Controller"));
        assertEquals(LuarControllerPrompts.STYLE_PLAYSTATION,
                LuarControllerPrompts.classifyController(0, "DualSense Wireless Controller"));
        assertEquals(LuarControllerPrompts.STYLE_PLAYSTATION,
                LuarControllerPrompts.classifyController(0, "DUALSHOCK 4"));

        assertEquals(LuarControllerPrompts.STYLE_NINTENDO,
                LuarControllerPrompts.classifyController(LuarControllerPrompts.VENDOR_NINTENDO, "Controller"));
        assertEquals(LuarControllerPrompts.STYLE_NINTENDO,
                LuarControllerPrompts.classifyController(0, "Nintendo Switch Pro Controller"));
        assertEquals(LuarControllerPrompts.STYLE_NINTENDO,
                LuarControllerPrompts.classifyController(0, "Joy-Con (L)"));

        assertEquals(LuarControllerPrompts.STYLE_XBOX,
                LuarControllerPrompts.classifyController(LuarControllerPrompts.VENDOR_MICROSOFT, "Gamepad"));
        assertEquals(LuarControllerPrompts.STYLE_XBOX,
                LuarControllerPrompts.classifyController(0, "Xbox Wireless Controller"));
        assertEquals(LuarControllerPrompts.STYLE_XBOX,
                LuarControllerPrompts.classifyController(0x1234, "Generic Bluetooth Pad"));
    }

    @Test
    public void resolvesEffectiveStyleForAutoAndOverrides() {
        assertEquals(LuarControllerPrompts.STYLE_TOUCH,
                LuarControllerPrompts.resolveEffectiveStyle(LuarControllerPrompts.STYLE_AUTO, LuarControllerPrompts.STYLE_TOUCH));
        assertEquals(LuarControllerPrompts.STYLE_TOUCH,
                LuarControllerPrompts.resolveEffectiveStyle(LuarControllerPrompts.STYLE_AUTO, null));
        assertEquals(LuarControllerPrompts.STYLE_PLAYSTATION,
                LuarControllerPrompts.resolveEffectiveStyle(LuarControllerPrompts.STYLE_AUTO, LuarControllerPrompts.STYLE_PLAYSTATION));
        assertEquals(LuarControllerPrompts.STYLE_NINTENDO,
                LuarControllerPrompts.resolveEffectiveStyle(LuarControllerPrompts.STYLE_AUTO, LuarControllerPrompts.STYLE_NINTENDO));
        assertEquals(LuarControllerPrompts.STYLE_XBOX,
                LuarControllerPrompts.resolveEffectiveStyle(LuarControllerPrompts.STYLE_AUTO, LuarControllerPrompts.STYLE_XBOX));

        assertEquals(LuarControllerPrompts.STYLE_PLAYSTATION,
                LuarControllerPrompts.resolveEffectiveStyle(LuarControllerPrompts.STYLE_PLAYSTATION, LuarControllerPrompts.STYLE_XBOX));
        assertEquals(LuarControllerPrompts.STYLE_TOUCH,
                LuarControllerPrompts.resolveEffectiveStyle(LuarControllerPrompts.STYLE_TOUCH, LuarControllerPrompts.STYLE_PLAYSTATION));
    }
}
