package com.limelight.ui;

import org.junit.Test;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

public class LuarStreamZoomControllerTest {
    private static final float EPS = 0.001f;

    @Test
    public void defaultState_isUnzoomed() {
        LuarStreamZoomController z = new LuarStreamZoomController();
        assertEquals(1.0f, z.getScale(), EPS);
        assertEquals(0.0f, z.getPanX(), EPS);
        assertEquals(0.0f, z.getPanY(), EPS);
        assertFalse(z.isZoomed());
        assertEquals(100, z.getZoomPercent());
    }

    @Test
    public void clampScale_enforcesBoundsAndSnapsNearOne() {
        assertEquals(1.0f, LuarStreamZoomController.clampScale(0.2f), EPS);
        assertEquals(1.0f, LuarStreamZoomController.clampScale(1.009f), EPS);
        assertEquals(1.0f, LuarStreamZoomController.clampScale(Float.NaN), EPS);
        assertEquals(1.0f, LuarStreamZoomController.clampScale(Float.POSITIVE_INFINITY), EPS);
        assertEquals(2.2f, LuarStreamZoomController.clampScale(2.2f), EPS);
        assertEquals(3.5f, LuarStreamZoomController.clampScale(8.0f), EPS);
    }

    @Test
    public void zoomAtFocalPoint_anchorsPointAndIgnoresInvalidFactors() {
        LuarStreamZoomController z = new LuarStreamZoomController();
        z.applyZoomAtFocalPoint(Float.NaN, 100f, 100f, 0f, 0f, 1000f, 500f);
        z.applyZoomAtFocalPoint(-2.0f, 100f, 100f, 0f, 0f, 1000f, 500f);
        z.applyZoomAtFocalPoint(0.0f, 100f, 100f, 0f, 0f, 1000f, 500f);
        assertEquals(1.0f, z.getScale(), EPS);

        // Zoom 2x anchored at (750, 250) on a 1000x500 view (center is 500, 250).
        z.applyZoomAtFocalPoint(2.0f, 750f, 250f, 0f, 0f, 1000f, 500f);
        assertEquals(2.0f, z.getScale(), EPS);
        assertTrue(z.isZoomed());
        assertEquals(200, z.getZoomPercent());
        // Pixel under focal point (750, 250) must stay anchored at (750, 250).
        assertEquals(750f, z.mapParentToStreamX(750f, 0f, 1000f), EPS);
        assertEquals(250f, z.mapParentToStreamY(250f, 0f, 500f), EPS);
    }

    @Test
    public void applyPanDelta_ignoresAtOneAndClampsWhenZoomed() {
        LuarStreamZoomController z = new LuarStreamZoomController();
        z.applyPanDelta(120f, -80f, 1000f, 500f);
        assertEquals(0.0f, z.getPanX(), EPS);
        assertEquals(0.0f, z.getPanY(), EPS);

        z.applyZoomAtFocalPoint(2.0f, 500f, 250f, 0f, 0f, 1000f, 500f);
        // At 2x, maxPanX = 1000 * 1.0 * 0.5 = 500; maxPanY = 500 * 1.0 * 0.5 = 250.
        z.applyPanDelta(999f, -999f, 1000f, 500f);
        assertEquals(500f, z.getPanX(), EPS);
        assertEquals(-250f, z.getPanY(), EPS);

        z.applyZoomAtFocalPoint(5.0f, 500f, 250f, 0f, 0f, 1000f, 500f);
        assertEquals(3.5f, z.getScale(), EPS);
        z.applyPanDelta(5000f, -5000f, 1000f, 500f);
        assertEquals(1250f, z.getPanX(), EPS);
        assertEquals(-625f, z.getPanY(), EPS);
    }

    @Test
    public void zoomInOutStepsAndReset_workAsExpected() {
        LuarStreamZoomController z = new LuarStreamZoomController();
        z.zoomInStep(1000f, 500f);
        assertEquals(1.5f, z.getScale(), EPS);
        z.zoomInStep(1000f, 500f);
        assertEquals(2.0f, z.getScale(), EPS);
        z.zoomOutStep(1000f, 500f);
        assertEquals(1.5f, z.getScale(), EPS);
        z.zoomOutStep(1000f, 500f);
        assertEquals(1.0f, z.getScale(), EPS);
        assertFalse(z.isZoomed());
        assertEquals(0.0f, z.getPanX(), EPS);
        assertEquals(0.0f, z.getPanY(), EPS);

        z.zoomInStep(1000f, 500f);
        z.applyPanDelta(100f, 50f, 1000f, 500f);
        z.reset();
        assertEquals(1.0f, z.getScale(), EPS);
        assertEquals(0.0f, z.getPanX(), EPS);
        assertEquals(0.0f, z.getPanY(), EPS);
    }

    @Test
    public void mapParentToStream_matchesIdentityAndZoomedCoordinates() {
        LuarStreamZoomController z = new LuarStreamZoomController();
        assertEquals(300f, z.mapParentToStreamX(400f, 100f, 1000f), EPS);
        assertEquals(200f, z.mapParentToStreamY(250f, 50f, 500f), EPS);

        // Zoom 2x centered on view (left=100, top=50, size=1000x500 -> center=600,300).
        z.applyZoomAtFocalPoint(2.0f, 600f, 300f, 100f, 50f, 1000f, 500f);
        assertEquals(500f, z.mapParentToStreamX(600f, 100f, 1000f), EPS);
        assertEquals(250f, z.mapParentToStreamY(300f, 50f, 500f), EPS);
        // Moving +200px in parent space equals +100px in stream space at 2x zoom.
        assertEquals(600f, z.mapParentToStreamX(800f, 100f, 1000f), EPS);
        assertEquals(300f, z.mapParentToStreamY(400f, 50f, 500f), EPS);

        // Pan right by +100px shifts visual center to 700, so parentX=700 maps to streamX=500.
        z.applyPanDelta(100f, 0f, 1000f, 500f);
        assertEquals(500f, z.mapParentToStreamX(700f, 100f, 1000f), EPS);
    }
}
