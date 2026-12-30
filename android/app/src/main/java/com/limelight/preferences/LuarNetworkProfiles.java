package com.limelight.preferences;

import android.app.Activity;
import android.content.Context;
import android.content.SharedPreferences;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.NetworkInfo;
import android.os.Build;

import com.limelight.nvstream.http.ComputerDetails;

import java.io.IOException;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.util.Arrays;

/**
 * Automatic Home (Wi-Fi/Ethernet) vs Away (Cellular) preset switching and
 * live TCP ping/jitter auto-preset selection for Luar Play Android.
 * Pure helper methods are kept Android-free for fast JVM unit testing.
 */
public final class LuarNetworkProfiles {
    public static final String ZONE_HOME = "home";
    public static final String ZONE_AWAY = "away";

    private static final String PREFS_NAME = "luar_play_ui";
    private static final String KEY_LAST_ZONE = "net_last_zone";
    private static final String KEY_HOME_PRESET = "net_home_preset";
    private static final String KEY_AWAY_PRESET = "net_away_preset";

    private static final int PROBE_COUNT = 4;
    private static final int PROBE_TIMEOUT_MS = 1500;
    private static final long PROBE_INTERVAL_MS = 60L;
    private static final int DEFAULT_HTTP_PORT = 47989;

    public static final class ZoneSwitchResult {
        public final String zone;
        public final LuarQuickPresets.ApplyResult applyResult;

        public ZoneSwitchResult(String zone, LuarQuickPresets.ApplyResult applyResult) {
            this.zone = zone;
            this.applyResult = applyResult;
        }
    }

    public static final class AutoPingResult {
        public final boolean reachable;
        public final long medianMs;
        public final long jitterMs;
        public final boolean isCellular;
        public final String hostName;
        public final LuarQuickPresets.ApplyResult applyResult;

        public AutoPingResult(boolean reachable, long medianMs, long jitterMs,
                              boolean isCellular, String hostName,
                              LuarQuickPresets.ApplyResult applyResult) {
            this.reachable = reachable;
            this.medianMs = medianMs;
            this.jitterMs = jitterMs;
            this.isCellular = isCellular;
            this.hostName = hostName;
            this.applyResult = applyResult;
        }
    }

    public interface AutoPingCallback {
        void onComplete(AutoPingResult result);
    }

    private LuarNetworkProfiles() {
    }

    /**
     * Computes the median of non-negative latency samples (in ms).
     * Returns -1 if null, empty, or containing no valid samples.
     */
    public static long computeMedian(long[] samples) {
        if (samples == null || samples.length == 0) {
            return -1L;
        }
        long[] valid = filterValidSamples(samples);
        if (valid.length == 0) {
            return -1L;
        }
        Arrays.sort(valid);
        int mid = valid.length / 2;
        if (valid.length % 2 == 1) {
            return valid[mid];
        }
        return (valid[mid - 1] + valid[mid]) / 2L;
    }

    /**
     * Computes jitter as the mean absolute difference between consecutive
     * valid latency samples (in ms). Returns 0 if fewer than 2 valid samples.
     */
    public static long computeJitter(long[] samples) {
        if (samples == null || samples.length < 2) {
            return 0L;
        }
        long[] valid = filterValidSamples(samples);
        if (valid.length < 2) {
            return 0L;
        }
        long totalDiff = 0L;
        for (int i = 1; i < valid.length; i++) {
            totalDiff += Math.abs(valid[i] - valid[i - 1]);
        }
        return totalDiff / (valid.length - 1);
    }

    private static long[] filterValidSamples(long[] samples) {
        int count = 0;
        for (long s : samples) {
            if (s >= 0L) {
                count++;
            }
        }
        long[] out = new long[count];
        int idx = 0;
        for (long s : samples) {
            if (s >= 0L) {
                out[idx++] = s;
            }
        }
        return out;
    }

    /**
     * Picks the best streaming preset based on measured TCP latency, jitter,
     * and whether the device is on cellular data only.
     */
    public static String recommendPresetForLatency(long medianPingMs, long jitterMs,
                                                   boolean isCellular) {
        if (isCellular) {
            return LuarQuickPresets.ID_MOBILE;
        }
        if (medianPingMs < 0L) {
            return LuarQuickPresets.ID_PORTABLE;
        }
        if (medianPingMs <= 4L && jitterMs <= 2L) {
            return LuarQuickPresets.ID_COMPETITIVE;
        }
        if (medianPingMs <= 15L && jitterMs <= 6L) {
            return LuarQuickPresets.ID_PORTABLE;
        }
        return LuarQuickPresets.ID_MOBILE;
    }

    /**
     * Determines whether transitioning between network zones should auto-apply
     * a saved preset. Returns null on first run or when the zone did not change.
     */
    public static String resolveZoneSwitchPreset(String previousZone, String currentZone,
                                                 String savedHomePreset, String savedAwayPreset) {
        if (previousZone == null || previousZone.isEmpty() || previousZone.equals(currentZone)) {
            return null;
        }
        if (ZONE_AWAY.equals(currentZone)) {
            return (savedAwayPreset != null && LuarQuickPresets.findById(savedAwayPreset) != null)
                    ? savedAwayPreset
                    : LuarQuickPresets.ID_MOBILE;
        }
        return (savedHomePreset != null && LuarQuickPresets.findById(savedHomePreset) != null)
                ? savedHomePreset
                : LuarQuickPresets.ID_PORTABLE;
    }

    @SuppressWarnings("deprecation")
    public static boolean isOnCellularOnly(Context ctx) {
        if (ctx == null) {
            return false;
        }
        try {
            ConnectivityManager cm = (ConnectivityManager)
                    ctx.getSystemService(Context.CONNECTIVITY_SERVICE);
            if (cm == null) {
                return false;
            }
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
                Network active = cm.getActiveNetwork();
                if (active == null) {
                    return false;
                }
                NetworkCapabilities caps = cm.getNetworkCapabilities(active);
                if (caps == null) {
                    return false;
                }
                return caps.hasTransport(NetworkCapabilities.TRANSPORT_CELLULAR)
                        && !caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)
                        && !caps.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET);
            } else {
                NetworkInfo info = cm.getActiveNetworkInfo();
                return info != null && info.isConnected()
                        && info.getType() == ConnectivityManager.TYPE_MOBILE;
            }
        } catch (SecurityException | RuntimeException e) {
            return false;
        }
    }

    public static String getCurrentZone(Context ctx) {
        return isOnCellularOnly(ctx) ? ZONE_AWAY : ZONE_HOME;
    }

    public static void recordManualPresetForCurrentZone(Context ctx, String presetId) {
        if (ctx == null || presetId == null || LuarQuickPresets.findById(presetId) == null) {
            return;
        }
        String zone = getCurrentZone(ctx);
        SharedPreferences prefs = ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
        SharedPreferences.Editor editor = prefs.edit();
        editor.putString(KEY_LAST_ZONE, zone);
        if (ZONE_AWAY.equals(zone)) {
            editor.putString(KEY_AWAY_PRESET, presetId);
        } else {
            editor.putString(KEY_HOME_PRESET, presetId);
        }
        editor.apply();
    }

    public static ZoneSwitchResult syncPresetForCurrentNetwork(Activity activity) {
        if (activity == null) {
            return null;
        }
        SharedPreferences prefs = activity.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
        String lastZone = prefs.getString(KEY_LAST_ZONE, null);
        String savedHome = prefs.getString(KEY_HOME_PRESET, null);
        String savedAway = prefs.getString(KEY_AWAY_PRESET, null);
        String currentZone = getCurrentZone(activity);

        prefs.edit().putString(KEY_LAST_ZONE, currentZone).apply();

        String targetPresetId = resolveZoneSwitchPreset(lastZone, currentZone, savedHome, savedAway);
        if (targetPresetId == null) {
            return null;
        }
        LuarQuickPresets.ApplyResult applied = LuarQuickPresets.applyPreset(activity, targetPresetId);
        if (applied == null) {
            return null;
        }
        return new ZoneSwitchResult(currentZone, applied);
    }

    private static ComputerDetails.AddressTuple pickTargetAddress(ComputerDetails computer) {
        if (computer == null) {
            return null;
        }
        if (computer.activeAddress != null) {
            return computer.activeAddress;
        }
        if (computer.localAddress != null) {
            return computer.localAddress;
        }
        if (computer.remoteAddress != null) {
            return computer.remoteAddress;
        }
        return computer.manualAddress;
    }

    public static void measureAndApplyAutoPreset(final Activity activity,
                                                 final ComputerDetails computer,
                                                 final AutoPingCallback callback) {
        if (activity == null || callback == null) {
            return;
        }
        final ComputerDetails.AddressTuple tuple = pickTargetAddress(computer);
        final String hostName = (computer != null && computer.name != null) ? computer.name : "Host";
        final boolean cellular = isOnCellularOnly(activity);
        if (tuple == null || tuple.address == null || tuple.address.trim().isEmpty()) {
            activity.runOnUiThread(new Runnable() {
                @Override
                public void run() {
                    if (!isActivityGone(activity)) {
                        callback.onComplete(new AutoPingResult(false, -1L, 0L, cellular, hostName, null));
                    }
                }
            });
            return;
        }

        final String targetHost = tuple.address.trim();
        final int targetPort = tuple.port > 0 ? tuple.port : DEFAULT_HTTP_PORT;

        new Thread(new Runnable() {
            @Override
            public void run() {
                long[] samples = new long[PROBE_COUNT];
                Arrays.fill(samples, -1L);
                for (int i = 0; i < PROBE_COUNT; i++) {
                    Socket socket = null;
                    long startNs = System.nanoTime();
                    try {
                        socket = new Socket();
                        socket.connect(new InetSocketAddress(targetHost, targetPort), PROBE_TIMEOUT_MS);
                        long elapsedMs = Math.max(0L, (System.nanoTime() - startNs) / 1_000_000L);
                        samples[i] = elapsedMs;
                    } catch (IOException | RuntimeException ignored) {
                        samples[i] = -1L;
                    } finally {
                        if (socket != null) {
                            try {
                                socket.close();
                            } catch (IOException ignored) {
                            }
                        }
                    }
                    if (i < PROBE_COUNT - 1) {
                        try {
                            Thread.sleep(PROBE_INTERVAL_MS);
                        } catch (InterruptedException e) {
                            Thread.currentThread().interrupt();
                            break;
                        }
                    }
                }

                final long median = computeMedian(samples);
                final long jitter = computeJitter(samples);

                activity.runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        if (isActivityGone(activity)) {
                            return;
                        }
                        if (median < 0L) {
                            callback.onComplete(new AutoPingResult(false, -1L, 0L, cellular, hostName, null));
                            return;
                        }
                        String presetId = recommendPresetForLatency(median, jitter, cellular);
                        LuarQuickPresets.ApplyResult applied = LuarQuickPresets.applyPreset(activity, presetId);
                        recordManualPresetForCurrentZone(activity, presetId);
                        callback.onComplete(new AutoPingResult(true, median, jitter, cellular, hostName, applied));
                    }
                });
            }
        }, "LuarAutoPingProbe").start();
    }

    private static boolean isActivityGone(Activity activity) {
        if (activity.isFinishing()) {
            return true;
        }
        return Build.VERSION.SDK_INT >= Build.VERSION_CODES.JELLY_BEAN_MR1 && activity.isDestroyed();
    }
}
