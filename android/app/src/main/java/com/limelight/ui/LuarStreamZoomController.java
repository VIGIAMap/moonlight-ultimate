package com.limelight.ui;

/**
 * Pure Java pan/zoom controller for the Android streaming viewport.
 * Keeps all math Android-free so it can be thoroughly verified with JVM unit tests.
 */
public final class LuarStreamZoomController {
    public static final float MIN_SCALE = 1.0f;
    public static final float MAX_SCALE = 3.0f;
    public static final float ZOOM_STEP = 0.25f;
    private static final float SNAP_RESET_THRESHOLD = 1.01f;

    /**
     * Tracks 2-finger pinch vs 3-finger tap transitions so lifting fingers after a
     * 3-finger tap never triggers pinch-zoom and always lets the keyboard gesture fire,
     * while lifting fingers after a 2-finger pinch swallows trailing ghost clicks.
     */
    public static final class TouchGestureGate {
        private boolean pinchActive = false;
        private boolean threeFingerActive = false;

        public void reset() {
            pinchActive = false;
            threeFingerActive = false;
        }

        public void onPrimaryDown() {
            pinchActive = false;
            threeFingerActive = false;
        }

        public void onThreeOrMoreFingersDown() {
            threeFingerActive = true;
            pinchActive = false;
        }

        public boolean isThreeFingerActive() {
            return threeFingerActive;
        }

        public boolean isPinchActive() {
            return pinchActive;
        }

        public boolean beginOrContinueTwoFingerPinch(int pointerCount, boolean isCancel, boolean zoomEnabled) {
            if (threeFingerActive || !zoomEnabled || isCancel || pointerCount != 2) {
                return false;
            }
            pinchActive = true;
            return true;
        }

        public boolean consumePostPinchEvent(boolean isAllFingersUpOrCancel) {
            if (!pinchActive) {
                return false;
            }
            if (isAllFingersUpOrCancel) {
                pinchActive = false;
            }
            return true;
        }

        public void onAllFingersUpOrCancel() {
            pinchActive = false;
            threeFingerActive = false;
        }
    }

    private float scale = MIN_SCALE;
    private float panX = 0.0f;
    private float panY = 0.0f;

    public float getScale() {
        return scale;
    }

    public float getPanX() {
        return panX;
    }

    public float getPanY() {
        return panY;
    }

    public boolean isZoomed() {
        return scale > SNAP_RESET_THRESHOLD;
    }

    public int getZoomPercent() {
        return Math.round(scale * 100.0f);
    }

    public static float clampScale(float rawScale) {
        if (Float.isNaN(rawScale) || Float.isInfinite(rawScale)) {
            return MIN_SCALE;
        }
        float clamped = Math.max(MIN_SCALE, Math.min(MAX_SCALE, rawScale));
        return clamped <= SNAP_RESET_THRESHOLD ? MIN_SCALE : clamped;
    }

    public static float clampPan(float pan, float viewSize, float currentScale) {
        if (Float.isNaN(pan) || Float.isInfinite(pan) || viewSize <= 0.0f || currentScale <= MIN_SCALE) {
            return 0.0f;
        }
        float maxPan = viewSize * (currentScale - MIN_SCALE) * 0.5f;
        return Math.max(-maxPan, Math.min(maxPan, pan));
    }

    public void clampToBounds(float viewWidth, float viewHeight) {
        if (!isZoomed()) {
            reset();
            return;
        }
        panX = clampPan(panX, viewWidth, scale);
        panY = clampPan(panY, viewHeight, scale);
    }

    public void reset() {
        scale = MIN_SCALE;
        panX = 0.0f;
        panY = 0.0f;
    }

    /**
     * Scales by scaleFactor while anchoring the stream pixel under (focalX, focalY)
     * in parent coordinates.
     */
    public void applyZoomAtFocalPoint(float scaleFactor,
                                      float focalX, float focalY,
                                      float viewLeft, float viewTop,
                                      float viewWidth, float viewHeight) {
        if (Float.isNaN(scaleFactor) || Float.isInfinite(scaleFactor) || scaleFactor <= 0.0f) {
            return;
        }
        float oldScale = this.scale;
        float newScale = clampScale(oldScale * scaleFactor);
        if (newScale <= MIN_SCALE) {
            reset();
            return;
        }

        if (viewWidth > 0.0f && viewHeight > 0.0f) {
            float centerX = viewLeft + viewWidth * 0.5f;
            float centerY = viewTop + viewHeight * 0.5f;
            float ratio = newScale / oldScale;
            float nextPanX = (focalX - centerX) * (1.0f - ratio) + panX * ratio;
            float nextPanY = (focalY - centerY) * (1.0f - ratio) + panY * ratio;
            panX = clampPan(nextPanX, viewWidth, newScale);
            panY = clampPan(nextPanY, viewHeight, newScale);
        }
        scale = newScale;
    }

    public void applyPanDelta(float dx, float dy, float viewWidth, float viewHeight) {
        if (!isZoomed()) {
            panX = 0.0f;
            panY = 0.0f;
            return;
        }
        panX = clampPan(panX + dx, viewWidth, scale);
        panY = clampPan(panY + dy, viewHeight, scale);
    }

    public void zoomInStep(float viewWidth, float viewHeight) {
        float target = clampScale(scale + ZOOM_STEP);
        if (scale > 0.0f) {
            applyZoomAtFocalPoint(target / scale,
                    viewWidth * 0.5f, viewHeight * 0.5f,
                    0.0f, 0.0f, viewWidth, viewHeight);
        }
    }

    public void zoomOutStep(float viewWidth, float viewHeight) {
        float target = clampScale(scale - ZOOM_STEP);
        if (target <= MIN_SCALE) {
            reset();
            return;
        }
        applyZoomAtFocalPoint(target / scale,
                viewWidth * 0.5f, viewHeight * 0.5f,
                0.0f, 0.0f, viewWidth, viewHeight);
    }

    public float mapParentToStreamX(float parentX, float viewLeft, float viewWidth) {
        if (viewWidth <= 0.0f) {
            return parentX - viewLeft;
        }
        float visualCenterX = viewLeft + viewWidth * 0.5f + panX;
        return (parentX - visualCenterX) / scale + viewWidth * 0.5f;
    }

    public float mapParentToStreamY(float parentY, float viewTop, float viewHeight) {
        if (viewHeight <= 0.0f) {
            return parentY - viewTop;
        }
        float visualCenterY = viewTop + viewHeight * 0.5f + panY;
        return (parentY - visualCenterY) / scale + viewHeight * 0.5f;
    }
}
