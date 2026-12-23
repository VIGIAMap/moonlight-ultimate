package com.limelight.preferences;

/** Selects the best available resolution/FPS pair without combining unrelated maxima. */
public final class QualityPresetSelector {
    private QualityPresetSelector() {
    }

    public static final class Mode {
        public final int width;
        public final int height;
        public final int fps;

        public Mode(int width, int height, int fps) {
            this.width = Math.max(width, height);
            this.height = Math.min(width, height);
            this.fps = fps;
        }

        public String resolutionValue() {
            return width + "x" + height;
        }

        public String fpsValue() {
            return Integer.toString(fps);
        }
    }

    /**
     * Chooses the mode with the greatest pixel count; ties prefer higher FPS.
     * Returns null for an empty collection or modes with invalid dimensions/FPS.
     */
    /** True when the persisted preference explicitly forces H.264 only. */
    public static boolean isHdrIncompatibleVideoFormat(String format) {
        return "neverh265".equals(format);
    }

    public static Mode chooseMaximum(Iterable<Mode> modes) {
        if (modes == null) {
            return null;
        }

        Mode best = null;
        long bestPixels = -1;
        for (Mode mode : modes) {
            if (mode == null || mode.width <= 0 || mode.height <= 0 || mode.fps <= 0) {
                continue;
            }
            long pixels = (long) mode.width * mode.height;
            if (pixels > bestPixels || (pixels == bestPixels && (best == null || mode.fps > best.fps))) {
                best = mode;
                bestPixels = pixels;
            }
        }
        return best;
    }
}
