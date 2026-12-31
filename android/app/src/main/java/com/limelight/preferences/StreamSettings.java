package com.limelight.preferences;

import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.media.MediaCodecInfo;
import android.os.Build;
import android.os.Bundle;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.DialogInterface;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Handler;
import android.os.Vibrator;
import android.widget.ListView;
import android.widget.TextView;
import android.widget.Toast;
import android.preference.CheckBoxPreference;
import android.preference.ListPreference;
import android.preference.Preference;
import android.preference.PreferenceCategory;
import android.preference.PreferenceFragment;
import android.preference.PreferenceManager;
import android.preference.PreferenceScreen;
import android.util.DisplayMetrics;
import android.util.Range;
import android.view.Display;
import android.view.DisplayCutout;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;

import com.limelight.BuildConfig;
import com.limelight.LimeLog;
import com.limelight.PcView;
import com.limelight.R;
import com.limelight.binding.video.MediaCodecHelper;
import com.limelight.utils.Dialog;
import com.limelight.utils.HelpLauncher;
import com.limelight.utils.LuarTheme;
import com.limelight.utils.UiHelper;
import com.limelight.utils.UltimateUpdateChecker;
import com.limelight.utils.UltimateUpdateHelper;

import java.lang.reflect.Method;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

public class StreamSettings extends Activity {
    private static final String ARG_TAB_INDEX = "tab_index";
    private static final int[] TAB_IDS = new int[] {
            R.id.settingsTabStreaming,
            R.id.settingsTabAudio,
            R.id.settingsTabControls,
            R.id.settingsTabAdvanced,
            R.id.settingsTabAbout
    };

    private PreferenceConfiguration previousPrefs;
    private int previousDisplayPixelCount;
    private int currentTabIndex = 0;
    private SettingsFragment currentFragment;

    // HACK for Android 9
    static DisplayCutout displayCutoutP;

    void reloadSettings() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
            Display.Mode mode = UiHelper.getDisplay(this).getMode();
            previousDisplayPixelCount = mode.getPhysicalWidth() * mode.getPhysicalHeight();
        }
        SettingsFragment fragment = new SettingsFragment();
        Bundle args = new Bundle();
        args.putInt(ARG_TAB_INDEX, currentTabIndex);
        fragment.setArguments(args);
        currentFragment = fragment;
        getFragmentManager().beginTransaction().replace(
                R.id.stream_settings, fragment
        ).commitAllowingStateLoss();
    }

    private GradientDrawable createTabDrawable(int fillColor, int strokeColor) {
        GradientDrawable d = new GradientDrawable();
        d.setShape(GradientDrawable.RECTANGLE);
        d.setCornerRadius(14f * getResources().getDisplayMetrics().density);
        d.setColor(fillColor);
        d.setStroke(Math.max(1, Math.round(getResources().getDisplayMetrics().density)), strokeColor);
        return d;
    }

    private void applyActiveTheme() {
        LuarTheme.Palette p = LuarTheme.current(this);
        LuarTheme.applyWindowChrome(this, p);
        View header = findViewById(R.id.settingsHeader);
        if (header != null) {
            header.setBackground(LuarTheme.createTopBarBackground(p));
        }
        View headerDivider = findViewById(R.id.settingsHeaderDivider);
        if (headerDivider != null) {
            headerDivider.setBackgroundColor(p.border);
        }
        View accentBar = findViewById(R.id.settingsHeaderAccentBar);
        if (accentBar != null) {
            accentBar.setBackgroundColor(p.accent);
        }
        View tabsContainer = findViewById(R.id.settingsTabsContainer);
        if (tabsContainer != null) {
            tabsContainer.setBackgroundColor(p.bg);
            if (tabsContainer.getParent() instanceof View) {
                ((View) tabsContainer.getParent()).setBackgroundColor(p.bg);
            }
        }
        View tabsDivider = findViewById(R.id.settingsTabsDivider);
        if (tabsDivider != null) {
            tabsDivider.setBackgroundColor(p.border);
        }
        updateThemeSwatches();
        updateTabStyles();
    }

    private void updateThemeSwatches() {
        View row = findViewById(R.id.settingsThemeSwatchRow);
        ViewGroup container = findViewById(R.id.settingsThemeSwatchesContainer);
        TextView label = findViewById(R.id.settingsThemeSwatchLabel);
        if (row == null || container == null) {
            return;
        }
        LuarTheme.Palette current = LuarTheme.current(this);
        row.setBackgroundColor(current.surface);
        if (label != null) {
            label.setTextColor(current.fg);
        }
        row.setVisibility(currentTabIndex == 4 ? View.VISIBLE : View.GONE);
        if (currentTabIndex != 4) {
            return;
        }
        container.removeAllViews();
        float d = getResources().getDisplayMetrics().density;
        int size = Math.round(28 * d);
        int gap = Math.round(8 * d);
        for (final String id : LuarTheme.themeIds()) {
            LuarTheme.Palette pal = LuarTheme.paletteFor(id);
            boolean selected = id.equals(current.id);
            View sw = new View(this);
            android.widget.LinearLayout.LayoutParams lp = new android.widget.LinearLayout.LayoutParams(size, size);
            lp.leftMargin = gap;
            sw.setLayoutParams(lp);
            sw.setClickable(true);
            sw.setFocusable(true);
            sw.setContentDescription(LuarTheme.displayName(this, id));
            sw.setBackground(LuarTheme.createSplitSwatchDrawable(
                    pal.bg, pal.accent, selected,
                    selected ? current.fg : current.borderStrong,
                    Math.round(2 * d)));
            sw.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    LuarTheme.setThemeId(StreamSettings.this, id);
                    applyActiveTheme();
                    reloadSettings();
                }
            });
            container.addView(sw);
        }
    }

    private void updateTabStyles() {
        LuarTheme.Palette p = LuarTheme.current(this);
        float d = getResources().getDisplayMetrics().density;
        int focusRing = p.isLight ? 0xFF160D0B : 0xFFFBF5EE;
        for (int i = 0; i < TAB_IDS.length; i++) {
            TextView tab = findViewById(TAB_IDS[i]);
            if (tab == null) {
                continue;
            }
            boolean active = (i == currentTabIndex);
            tab.setBackground(LuarTheme.createUnderlineTabBackground(
                    p.accent, active, focusRing, Math.round(2.5f * d), 10f * d));
            if (active) {
                tab.setTextColor(p.fg);
                tab.setTypeface(null, Typeface.BOLD);
            } else {
                tab.setTextColor(p.fgMuted);
                tab.setTypeface(null, Typeface.NORMAL);
            }
        }
    }

    private void applyBottomSystemInsets(View target) {
        if (target == null) {
            return;
        }
        target.setOnApplyWindowInsetsListener(new View.OnApplyWindowInsetsListener() {
            @Override
            public WindowInsets onApplyWindowInsets(View v, WindowInsets insets) {
                int bottom;
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                    bottom = insets.getInsets(WindowInsets.Type.systemBars()).bottom;
                } else {
                    bottom = insets.getSystemWindowInsetBottom();
                }
                v.setPadding(v.getPaddingLeft(), v.getPaddingTop(), v.getPaddingRight(), bottom);
                return insets;
            }
        });
        target.requestApplyInsets();
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        previousPrefs = PreferenceConfiguration.readPreferences(this);

        UiHelper.setLocale(this);

        setContentView(R.layout.activity_stream_settings);

        View header = findViewById(R.id.settingsHeader);
        if (header != null) {
            UiHelper.applyStatusBarPadding(header);
        }
        View backButton = findViewById(R.id.settingsBackButton);
        if (backButton != null) {
            backButton.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    onBackPressed();
                }
            });
        }

        for (int i = 0; i < TAB_IDS.length; i++) {
            final int tabIndex = i;
            View tab = findViewById(TAB_IDS[i]);
            if (tab != null) {
                tab.setOnClickListener(new View.OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        if (currentTabIndex == tabIndex) {
                            return;
                        }
                        currentTabIndex = tabIndex;
                        updateTabStyles();
                        updateThemeSwatches();
                        if (currentFragment != null) {
                            currentFragment.showTab(tabIndex);
                        }
                    }
                });
            }
        }
        applyActiveTheme();

        applyBottomSystemInsets(findViewById(R.id.stream_settings));

        UiHelper.notifyNewRootView(this);
    }

    @Override
    protected void onResume() {
        super.onResume();
        UltimateUpdateHelper.resumePendingInstallIfAllowed(this);
    }

    @Override
    public void onAttachedToWindow() {
        super.onAttachedToWindow();

        // We have to use this hack on Android 9 because we don't have Display.getCutout()
        // which was added in Android 10.
        if (Build.VERSION.SDK_INT == Build.VERSION_CODES.P) {
            // Insets can be null when the activity is recreated on screen rotation
            // https://stackoverflow.com/questions/61241255/windowinsets-getdisplaycutout-is-null-everywhere-except-within-onattachedtowindo
            WindowInsets insets = getWindow().getDecorView().getRootWindowInsets();
            if (insets != null) {
                displayCutoutP = insets.getDisplayCutout();
            }
        }

        reloadSettings();
    }

    @Override
    public void onConfigurationChanged(Configuration newConfig) {
        super.onConfigurationChanged(newConfig);

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
            Display.Mode mode = UiHelper.getDisplay(this).getMode();

            // If the display's physical pixel count has changed, we consider that it's a new display
            // and we should reload our settings (which include display-dependent values).
            //
            // NB: We aren't using displayId here because that stays the same (DEFAULT_DISPLAY) when
            // switching between screens on a foldable device.
            if (mode.getPhysicalWidth() * mode.getPhysicalHeight() != previousDisplayPixelCount) {
                reloadSettings();
            }
        }
    }

    @Override
    // NOTE: This will NOT be called on Android 13+ with android:enableOnBackInvokedCallback="true"
    public void onBackPressed() {
        finish();

        // Language changes are handled via configuration changes in Android 13+,
        // so manual activity relaunching is no longer required.
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) {
            PreferenceConfiguration newPrefs = PreferenceConfiguration.readPreferences(this);
            if (!newPrefs.language.equals(previousPrefs.language)) {
                // Restart the PC view to apply UI changes
                Intent intent = new Intent(this, PcView.class);
                intent.setFlags(Intent.FLAG_ACTIVITY_CLEAR_TASK | Intent.FLAG_ACTIVITY_NEW_TASK);
                startActivity(intent, null);
            }
        }
    }

    public static class SettingsFragment extends PreferenceFragment
            implements SharedPreferences.OnSharedPreferenceChangeListener {
        private int nativeResolutionStartIndex = Integer.MAX_VALUE;
        private boolean nativeFramerateShown = false;
        private final Map<String, CharSequence> originalSummaries = new HashMap<>();
        private final Map<String, PreferenceCategory> categoriesByKey = new HashMap<>();

        private static final String[][] TAB_CATEGORIES = new String[][] {
                { "category_basic_settings", "category_host_settings" },
                { "category_audio_settings" },
                { "category_onscreen_controls", "category_gamepad_settings", "category_input_settings" },
                { "category_ui_settings", "category_advanced_settings" },
                { "category_about_settings" }
        };

        // Moonlight Ultimate quality presets (ultimate.10)
        private static final String PRESET_PREF_STRING = "list_preset";
        private static final String PRESET_MAX = "max";
        private static final String PRESET_BALANCED = "balanced";
        private static final String PRESET_FAST = "fast";
        private static final String PRESET_CUSTOM = "custom";

        private void setValue(String preferenceKey, String value) {
            ListPreference pref = (ListPreference) findPreference(preferenceKey);

            pref.setValue(value);
        }

        private void appendPreferenceEntry(ListPreference pref, String newEntryName, String newEntryValue) {
            CharSequence[] newEntries = Arrays.copyOf(pref.getEntries(), pref.getEntries().length + 1);
            CharSequence[] newValues = Arrays.copyOf(pref.getEntryValues(), pref.getEntryValues().length + 1);

            // Add the new option
            newEntries[newEntries.length - 1] = newEntryName;
            newValues[newValues.length - 1] = newEntryValue;

            pref.setEntries(newEntries);
            pref.setEntryValues(newValues);
        }

        private void addNativeResolutionEntry(int nativeWidth, int nativeHeight, boolean insetsRemoved, boolean portrait) {
            ListPreference pref = (ListPreference) findPreference(PreferenceConfiguration.RESOLUTION_PREF_STRING);

            String newName;

            if (insetsRemoved) {
                newName = getResources().getString(R.string.resolution_prefix_native_fullscreen);
            }
            else {
                newName = getResources().getString(R.string.resolution_prefix_native);
            }

            if (PreferenceConfiguration.isSquarishScreen(nativeWidth, nativeHeight)) {
                if (portrait) {
                    newName += " " + getResources().getString(R.string.resolution_prefix_native_portrait);
                }
                else {
                    newName += " " + getResources().getString(R.string.resolution_prefix_native_landscape);
                }
            }

            newName += " ("+nativeWidth+"x"+nativeHeight+")";

            String newValue = nativeWidth+"x"+nativeHeight;

            // Check if the native resolution is already present
            for (CharSequence value : pref.getEntryValues()) {
                if (newValue.equals(value.toString())) {
                    // It is present in the default list, so don't add it again
                    return;
                }
            }

            if (pref.getEntryValues().length < nativeResolutionStartIndex) {
                nativeResolutionStartIndex = pref.getEntryValues().length;
            }
            appendPreferenceEntry(pref, newName, newValue);
        }

        private void addNativeResolutionEntries(int nativeWidth, int nativeHeight, boolean insetsRemoved) {
            if (PreferenceConfiguration.isSquarishScreen(nativeWidth, nativeHeight)) {
                addNativeResolutionEntry(nativeHeight, nativeWidth, insetsRemoved, true);
            }
            addNativeResolutionEntry(nativeWidth, nativeHeight, insetsRemoved, false);
        }

        private void addNativeFrameRateEntry(float framerate) {
            int frameRateRounded = Math.round(framerate);
            if (frameRateRounded == 0) {
                return;
            }

            ListPreference pref = (ListPreference) findPreference(PreferenceConfiguration.FPS_PREF_STRING);
            String fpsValue = Integer.toString(frameRateRounded);
            String fpsName = getResources().getString(R.string.resolution_prefix_native) +
                    " (" + fpsValue + " " + getResources().getString(R.string.fps_suffix_fps) + ")";

            // Check if the native frame rate is already present
            for (CharSequence value : pref.getEntryValues()) {
                if (fpsValue.equals(value.toString())) {
                    // It is present in the default list, so don't add it again
                    nativeFramerateShown = false;
                    return;
                }
            }

            appendPreferenceEntry(pref, fpsName, fpsValue);
            nativeFramerateShown = true;
        }

        private void removeValue(String preferenceKey, String value, Runnable onMatched) {
            int matchingCount = 0;

            ListPreference pref = (ListPreference) findPreference(preferenceKey);

            // Count the number of matching entries we'll be removing
            for (CharSequence seq : pref.getEntryValues()) {
                if (seq.toString().equalsIgnoreCase(value)) {
                    matchingCount++;
                }
            }

            // Create the new arrays
            CharSequence[] entries = new CharSequence[pref.getEntries().length-matchingCount];
            CharSequence[] entryValues = new CharSequence[pref.getEntryValues().length-matchingCount];
            int outIndex = 0;
            for (int i = 0; i < pref.getEntryValues().length; i++) {
                if (pref.getEntryValues()[i].toString().equalsIgnoreCase(value)) {
                    // Skip matching values
                    continue;
                }

                entries[outIndex] = pref.getEntries()[i];
                entryValues[outIndex] = pref.getEntryValues()[i];
                outIndex++;
            }

            if (pref.getValue().equalsIgnoreCase(value)) {
                onMatched.run();
            }

            // Update the preference with the new list
            pref.setEntries(entries);
            pref.setEntryValues(entryValues);
        }

        private void resetBitrateToDefault(SharedPreferences prefs, String res, String fps) {
            if (res == null) {
                res = prefs.getString(PreferenceConfiguration.RESOLUTION_PREF_STRING, PreferenceConfiguration.DEFAULT_RESOLUTION);
            }
            if (fps == null) {
                fps = prefs.getString(PreferenceConfiguration.FPS_PREF_STRING, PreferenceConfiguration.DEFAULT_FPS);
            }

            prefs.edit()
                    .putInt(PreferenceConfiguration.BITRATE_PREF_STRING,
                            PreferenceConfiguration.getDefaultBitrate(res, fps))
                    .apply();
        }

        private boolean listContainsValue(String preferenceKey, String value) {
            ListPreference pref = (ListPreference) findPreference(preferenceKey);
            if (pref == null || pref.getEntryValues() == null) {
                return false;
            }
            for (CharSequence entryValue : pref.getEntryValues()) {
                if (entryValue != null && value.equals(entryValue.toString())) {
                    return true;
                }
            }
            return false;
        }

        // Select a real resolution/refresh-rate pair reported by Android. Never
        // combine the largest resolution from one display mode with the highest
        // FPS from another mode. The 720p60 fallback preserves the known-safe
        // baseline on older devices or if Android reports no usable modes.
        private QualityPresetSelector.Mode getMaxQualityMode() {
            List<QualityPresetSelector.Mode> candidates = new ArrayList<>();
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
                Display display = UiHelper.getDisplay(getActivity());
                for (Display.Mode displayMode : display.getSupportedModes()) {
                    int width = Math.max(displayMode.getPhysicalWidth(), displayMode.getPhysicalHeight());
                    int height = Math.min(displayMode.getPhysicalWidth(), displayMode.getPhysicalHeight());
                    int fps = Math.round(displayMode.getRefreshRate());
                    String resolutionValue = width + "x" + height;
                    String fpsValue = Integer.toString(fps);
                    if (listContainsValue(PreferenceConfiguration.RESOLUTION_PREF_STRING, resolutionValue)
                            && listContainsValue(PreferenceConfiguration.FPS_PREF_STRING, fpsValue)) {
                        candidates.add(new QualityPresetSelector.Mode(width, height, fps));
                    }
                }
            }

            QualityPresetSelector.Mode best = QualityPresetSelector.chooseMaximum(candidates);
            if (best != null) {
                return best;
            }

            // Conservative fallback for API < 23 and displays with incomplete
            // mode metadata. This pair is present in Moonlight's base settings.
            return new QualityPresetSelector.Mode(1280, 720, 60);
        }

        private String getCurrentPreset(SharedPreferences prefs) {
            String res = prefs.getString(PreferenceConfiguration.RESOLUTION_PREF_STRING, PreferenceConfiguration.DEFAULT_RESOLUTION);
            String fps = prefs.getString(PreferenceConfiguration.FPS_PREF_STRING, PreferenceConfiguration.DEFAULT_FPS);
            int bitrate = prefs.getInt(PreferenceConfiguration.BITRATE_PREF_STRING, 0);
            if (bitrate == 0) {
                bitrate = PreferenceConfiguration.getDefaultBitrate(res, fps);
            }
            if (res.equals("1280x720") && fps.equals("60")
                    && bitrate == PreferenceConfiguration.getDefaultBitrate("1280x720", "60")) {
                return PRESET_BALANCED;
            }
            if (res.equals("1280x720") && fps.equals("30")
                    && bitrate == PreferenceConfiguration.getDefaultBitrate("1280x720", "30")) {
                return PRESET_FAST;
            }
            QualityPresetSelector.Mode maxMode = getMaxQualityMode();
            if (res.equals(maxMode.resolutionValue()) && fps.equals(maxMode.fpsValue())
                    && bitrate == PreferenceConfiguration.getDefaultBitrate(res, fps)) {
                return PRESET_MAX;
            }
            return PRESET_CUSTOM;
        }

        private void markPresetCustom() {
            ListPreference presetPref = (ListPreference) findPreference(PRESET_PREF_STRING);
            if (presetPref != null && !PRESET_CUSTOM.equals(presetPref.getValue())) {
                presetPref.setValue(PRESET_CUSTOM);
            }
        }

        private void applyPreset(String preset) {
            String res;
            String fps;
            if (preset.equals(PRESET_MAX)) {
                QualityPresetSelector.Mode maxMode = getMaxQualityMode();
                res = maxMode.resolutionValue();
                fps = maxMode.fpsValue();
            }
            else if (preset.equals(PRESET_BALANCED)) {
                res = "1280x720";
                fps = "60";
            }
            else if (preset.equals(PRESET_FAST)) {
                res = "1280x720";
                fps = "30";
            }
            else {
                return;
            }

            // Guard against values that were removed for unsupported hardware
            if (!listContainsValue(PreferenceConfiguration.RESOLUTION_PREF_STRING, res)) {
                res = "1280x720";
            }
            if (!listContainsValue(PreferenceConfiguration.FPS_PREF_STRING, fps)) {
                fps = "60";
            }

            SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(getActivity());
            setValue(PreferenceConfiguration.RESOLUTION_PREF_STRING, res);
            setValue(PreferenceConfiguration.FPS_PREF_STRING, fps);
            resetBitrateToDefault(prefs, res, fps);
            updateAllDynamicSummaries();
        }

        private void captureOriginalSummaries(PreferenceScreen screen) {
            for (int i = 0; i < screen.getPreferenceCount(); i++) {
                Preference p = screen.getPreference(i);
                if (p instanceof PreferenceCategory) {
                    PreferenceCategory cat = (PreferenceCategory) p;
                    for (int j = 0; j < cat.getPreferenceCount(); j++) {
                        Preference child = cat.getPreference(j);
                        if (child.getKey() != null && !originalSummaries.containsKey(child.getKey())) {
                            originalSummaries.put(child.getKey(), child.getSummary());
                        }
                    }
                } else if (p.getKey() != null && !originalSummaries.containsKey(p.getKey())) {
                    originalSummaries.put(p.getKey(), p.getSummary());
                }
            }
        }

        private void updateAllDynamicSummaries() {
            if (getActivity() == null) {
                return;
            }
            SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(getActivity());
            updateListSummary(PRESET_PREF_STRING);
            updateListSummary(PreferenceConfiguration.RESOLUTION_PREF_STRING);
            updateListSummary(PreferenceConfiguration.FPS_PREF_STRING);
            updateListSummary("frame_pacing");
            updateListSummary("list_audio_config");
            updateListSummary("analog_scrolling");
            updateListSummary("list_languages");
            updateListSummary("video_format");

            updateSeekBarSummary(PreferenceConfiguration.BITRATE_PREF_STRING, prefs, true);
            updateSeekBarSummary("seekbar_deadzone", prefs, false);
            updateSeekBarSummary("seekbar_vibrate_fallback_strength", prefs, false);
            updateSeekBarSummary("seekbar_osc_opacity", prefs, false);
        }

        private void updateListSummary(String key) {
            Preference pref = findPreference(key);
            if (!(pref instanceof ListPreference)) {
                return;
            }
            ListPreference listPref = (ListPreference) pref;
            CharSequence entry = listPref.getEntry();
            CharSequence base = originalSummaries.get(key);
            if (entry != null && base != null) {
                listPref.setSummary(entry + "\n" + base);
            } else if (entry != null) {
                listPref.setSummary(entry);
            }
        }

        private void updateSeekBarSummary(String key, SharedPreferences prefs, boolean isBitrate) {
            Preference pref = findPreference(key);
            if (pref == null) {
                return;
            }
            String valueText;
            if (isBitrate) {
                int kbps = prefs.getInt(key, PreferenceConfiguration.getDefaultBitrate(getActivity()));
                float mbps = kbps / 1000.0f;
                valueText = (kbps % 1000 == 0)
                        ? String.format(Locale.getDefault(), "%d Mbps", kbps / 1000)
                        : String.format(Locale.getDefault(), "%.1f Mbps", mbps);
            } else {
                int defaultVal = "seekbar_deadzone".equals(key) ? 7
                        : ("seekbar_osc_opacity".equals(key) ? 90 : 100);
                valueText = prefs.getInt(key, defaultVal) + "%";
            }
            CharSequence base = originalSummaries.get(key);
            if (base != null) {
                pref.setSummary(valueText + "\n" + base);
            } else {
                pref.setSummary(valueText);
            }
        }

        private void updateHdrPreferenceState(String videoFormat) {
            Preference hdrToggle = findPreference("checkbox_enable_hdr");
            if (hdrToggle == null) {
                return;
            }
            CheckBoxPreference hdrCheckBox = (CheckBoxPreference) hdrToggle;
            if (QualityPresetSelector.isHdrIncompatibleVideoFormat(videoFormat)) {
                hdrToggle.setEnabled(false);
                if (hdrCheckBox.isChecked()) {
                    hdrCheckBox.setChecked(false);
                }
                hdrToggle.setSummary(R.string.summary_hdr_disabled_h264);
            } else if (!PreferenceConfiguration.isShieldAtvFirmwareWithBrokenHdr()) {
                hdrToggle.setEnabled(true);
                CharSequence base = originalSummaries.get("checkbox_enable_hdr");
                if (base != null) {
                    hdrToggle.setSummary(base);
                } else {
                    hdrToggle.setSummary(R.string.summary_enable_hdr);
                }
            }
        }

        @Override
        public void onResume() {
            super.onResume();
            SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(getActivity());
            prefs.registerOnSharedPreferenceChangeListener(this);
            updateAllDynamicSummaries();
        }

        @Override
        public void onPause() {
            SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(getActivity());
            prefs.unregisterOnSharedPreferenceChangeListener(this);
            super.onPause();
        }

        @Override
        public void onSharedPreferenceChanged(SharedPreferences sharedPreferences, String key) {
            updateAllDynamicSummaries();
        }

        @Override
        public View onCreateView(LayoutInflater inflater, ViewGroup container, Bundle savedInstanceState) {
            return super.onCreateView(inflater, container, savedInstanceState);
        }

        @Override
        public void onActivityCreated(Bundle savedInstanceState) {
            super.onActivityCreated(savedInstanceState);
            View root = getView();
            if (root != null) {
                LuarTheme.Palette p = LuarTheme.current(getActivity());
                root.setBackgroundColor(p.bg);
                ListView listView = root.findViewById(android.R.id.list);
                if (listView != null) {
                    float density = getResources().getDisplayMetrics().density;
                    listView.setBackgroundColor(p.bg);
                    listView.setDivider(new ColorDrawable(p.border));
                    listView.setDividerHeight((int) Math.max(1, density));
                    listView.setClipToPadding(false);
                    listView.setPadding(
                            listView.getPaddingLeft(),
                            listView.getPaddingTop(),
                            listView.getPaddingRight(),
                            (int) (16 * density));
                }
            }
        }

        @Override
        public void onCreate(Bundle savedInstanceState) {
            super.onCreate(savedInstanceState);

            addPreferencesFromResource(R.xml.preferences);
            PreferenceScreen screen = getPreferenceScreen();

            Preference toolsPreference = findPreference("ultimate_preflight_tools");
            if (toolsPreference != null) {
                toolsPreference.setOnPreferenceClickListener(new Preference.OnPreferenceClickListener() {
                    @Override
                    public boolean onPreferenceClick(Preference preference) {
                        startActivity(new Intent(getActivity(), com.limelight.UltimateToolsActivity.class));
                        return true;
                    }
                });
            }

            final Preference themePreference = findPreference("ultimate_theme_picker");
            if (themePreference != null) {
                themePreference.setSummary(LuarTheme.displayName(getActivity(), LuarTheme.getThemeId(getActivity())));
                themePreference.setOnPreferenceClickListener(new Preference.OnPreferenceClickListener() {
                    @Override
                    public boolean onPreferenceClick(Preference preference) {
                        final Activity activity = getActivity();
                        if (activity == null) {
                            return true;
                        }
                        LuarTheme.showThemePickerDialog(activity, new Runnable() {
                            @Override
                            public void run() {
                                String chosen = LuarTheme.getThemeId(activity);
                                themePreference.setSummary(LuarTheme.displayName(activity, chosen));
                                if (activity instanceof StreamSettings) {
                                    ((StreamSettings) activity).applyActiveTheme();
                                    ((StreamSettings) activity).reloadSettings();
                                }
                            }
                        });
                        return true;
                    }
                });
            }

            Preference whatsNewPreference = findPreference("ultimate_whats_new");
            if (whatsNewPreference != null) {
                whatsNewPreference.setOnPreferenceClickListener(new Preference.OnPreferenceClickListener() {
                    @Override
                    public boolean onPreferenceClick(Preference preference) {
                        Activity activity = getActivity();
                        if (activity != null) {
                            LuarTheme.showWhatsNewDialog(activity, BuildConfig.VERSION_NAME, true);
                        }
                        return true;
                    }
                });
            }

            Preference diagnosticsPreference = findPreference("ultimate_copy_diagnostics");
            if (diagnosticsPreference != null) {
                diagnosticsPreference.setOnPreferenceClickListener(new Preference.OnPreferenceClickListener() {
                    @Override
                    public boolean onPreferenceClick(Preference preference) {
                        Activity activity = getActivity();
                        if (activity != null) {
                            LuarTheme.copyDiagnostics(activity, BuildConfig.VERSION_NAME);
                        }
                        return true;
                    }
                });
            }

            Preference updatePreference = findPreference("ultimate_check_updates");
            if (updatePreference != null) {
                updatePreference.setSummary(getString(R.string.ultimate_check_updates_summary, BuildConfig.VERSION_NAME));
                updatePreference.setOnPreferenceClickListener(new Preference.OnPreferenceClickListener() {
                    @Override
                    public boolean onPreferenceClick(Preference preference) {
                        final Activity activity = getActivity();
                        if (activity == null) {
                            return true;
                        }
                        Toast.makeText(activity, R.string.ultimate_update_checking, Toast.LENGTH_SHORT).show();
                        UltimateUpdateChecker.checkLatestAndroidRelease(BuildConfig.VERSION_NAME,
                                new UltimateUpdateChecker.Callback() {
                                    @Override
                                    public void onResult(final UltimateUpdateChecker.UpdateInfo info) {
                                        activity.runOnUiThread(new Runnable() {
                                            @Override
                                            public void run() {
                                                if (activity.isFinishing()) {
                                                    return;
                                                }
                                                if (info.updateAvailable) {
                                                    UltimateUpdateHelper.showUpdateDialog(activity, info);
                                                } else {
                                                    Toast.makeText(activity, R.string.ultimate_update_up_to_date, Toast.LENGTH_SHORT).show();
                                                }
                                            }
                                        });
                                    }

                                    @Override
                                    public void onError(final String message) {
                                        activity.runOnUiThread(new Runnable() {
                                            @Override
                                            public void run() {
                                                if (!activity.isFinishing()) {
                                                    Toast.makeText(activity,
                                                            getString(R.string.ultimate_update_error, message),
                                                            Toast.LENGTH_SHORT).show();
                                                }
                                            }
                                        });
                                    }
                                });
                        return true;
                    }
                });
            }

            Preference helpPreference = findPreference("ultimate_open_help");
            if (helpPreference != null) {
                if (getActivity().getPackageManager().hasSystemFeature("amazon.hardware.fire_tv")) {
                    PreferenceCategory aboutCat = (PreferenceCategory) findPreference("category_about_settings");
                    if (aboutCat != null) {
                        aboutCat.removePreference(helpPreference);
                    }
                } else {
                    helpPreference.setOnPreferenceClickListener(new Preference.OnPreferenceClickListener() {
                        @Override
                        public boolean onPreferenceClick(Preference preference) {
                            HelpLauncher.launchSetupGuide(getActivity());
                            return true;
                        }
                    });
                }
            }

            // hide on-screen controls category on non touch screen devices
            if (!getActivity().getPackageManager().hasSystemFeature(PackageManager.FEATURE_TOUCHSCREEN)) {
                PreferenceCategory category =
                        (PreferenceCategory) findPreference("category_onscreen_controls");
                screen.removePreference(category);
            }

            // Hide remote desktop mouse mode on pre-Oreo (which doesn't have pointer capture)
            // and NVIDIA SHIELD devices (which support raw mouse input in pointer capture mode)
            if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O ||
                    getActivity().getPackageManager().hasSystemFeature("com.nvidia.feature.shield")) {
                PreferenceCategory category =
                        (PreferenceCategory) findPreference("category_input_settings");
                category.removePreference(findPreference("checkbox_absolute_mouse_mode"));
            }

            // Hide gamepad motion sensor option when running on OSes before Android 12.
            // Support for motion, LED, battery, and other extensions were introduced in S.
            if (Build.VERSION.SDK_INT < Build.VERSION_CODES.S) {
                PreferenceCategory category =
                        (PreferenceCategory) findPreference("category_gamepad_settings");
                category.removePreference(findPreference("checkbox_gamepad_motion_sensors"));
            }

            // Hide gamepad motion sensor fallback option if the device has no gyro or accelerometer
            if (!getActivity().getPackageManager().hasSystemFeature(PackageManager.FEATURE_SENSOR_ACCELEROMETER) &&
                    !getActivity().getPackageManager().hasSystemFeature(PackageManager.FEATURE_SENSOR_GYROSCOPE)) {
                PreferenceCategory category =
                        (PreferenceCategory) findPreference("category_gamepad_settings");
                category.removePreference(findPreference("checkbox_gamepad_motion_fallback"));
            }

            // Hide USB driver options on devices without USB host support
            if (!getActivity().getPackageManager().hasSystemFeature(PackageManager.FEATURE_USB_HOST)) {
                PreferenceCategory category =
                        (PreferenceCategory) findPreference("category_gamepad_settings");
                category.removePreference(findPreference("checkbox_usb_bind_all"));
                category.removePreference(findPreference("checkbox_usb_driver"));
            }

            // Remove PiP mode on devices pre-Oreo, where the feature is not available (some low RAM devices),
            // and on Fire OS where it violates the Amazon App Store guidelines for some reason.
            if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O ||
                    !getActivity().getPackageManager().hasSystemFeature("android.software.picture_in_picture") ||
                    getActivity().getPackageManager().hasSystemFeature("com.amazon.software.fireos")) {
                PreferenceCategory category =
                        (PreferenceCategory) findPreference("category_ui_settings");
                category.removePreference(findPreference("checkbox_enable_pip"));
            }

            // Fire TV apps are not allowed to use WebViews or browsers, so hide the Help category
            /*if (getActivity().getPackageManager().hasSystemFeature("amazon.hardware.fire_tv")) {
                PreferenceCategory category =
                        (PreferenceCategory) findPreference("category_help");
                screen.removePreference(category);
            }*/
            PreferenceCategory category_gamepad_settings =
                    (PreferenceCategory) findPreference("category_gamepad_settings");
            // Remove the vibration options if the device can't vibrate
            if (!((Vibrator)getActivity().getSystemService(Context.VIBRATOR_SERVICE)).hasVibrator()) {
                category_gamepad_settings.removePreference(findPreference("checkbox_vibrate_fallback"));
                category_gamepad_settings.removePreference(findPreference("seekbar_vibrate_fallback_strength"));
                // The entire OSC category may have already been removed by the touchscreen check above
                PreferenceCategory category = (PreferenceCategory) findPreference("category_onscreen_controls");
                if (category != null) {
                    category.removePreference(findPreference("checkbox_vibrate_osc"));
                }
            }
            else if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O ||
                    !((Vibrator)getActivity().getSystemService(Context.VIBRATOR_SERVICE)).hasAmplitudeControl() ) {
                // Remove the vibration strength selector of the device doesn't have amplitude control
                category_gamepad_settings.removePreference(findPreference("seekbar_vibrate_fallback_strength"));
            }

            Display display = UiHelper.getDisplay(getActivity());
            float maxSupportedFps = display.getRefreshRate();

            // Hide non-supported resolution/FPS combinations
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
                int maxSupportedResW = 0;

                // Add a native resolution with any insets included for users that don't want content
                // behind the notch of their display
                boolean hasInsets = false;
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
                    DisplayCutout cutout;

                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                        // Use the much nicer Display.getCutout() API on Android 10+
                        cutout = display.getCutout();
                    }
                    else {
                        // Android 9 only
                        cutout = displayCutoutP;
                    }

                    if (cutout != null) {
                        int widthInsets = cutout.getSafeInsetLeft() + cutout.getSafeInsetRight();
                        int heightInsets = cutout.getSafeInsetBottom() + cutout.getSafeInsetTop();

                        if (widthInsets != 0 || heightInsets != 0) {
                            DisplayMetrics metrics = new DisplayMetrics();
                            display.getRealMetrics(metrics);

                            int width = Math.max(metrics.widthPixels - widthInsets, metrics.heightPixels - heightInsets);
                            int height = Math.min(metrics.widthPixels - widthInsets, metrics.heightPixels - heightInsets);

                            addNativeResolutionEntries(width, height, false);
                            hasInsets = true;
                        }
                    }
                }

                // Always allow resolutions that are smaller or equal to the active
                // display resolution because decoders can report total non-sense to us.
                // For example, a p201 device reports:
                // AVC Decoder: OMX.amlogic.avc.decoder.awesome
                // HEVC Decoder: OMX.amlogic.hevc.decoder.awesome
                // AVC supported width range: 64 - 384
                // HEVC supported width range: 64 - 544
                for (Display.Mode candidate : display.getSupportedModes()) {
                    // Some devices report their dimensions in the portrait orientation
                    // where height > width. Normalize these to the conventional width > height
                    // arrangement before we process them.

                    int width = Math.max(candidate.getPhysicalWidth(), candidate.getPhysicalHeight());
                    int height = Math.min(candidate.getPhysicalWidth(), candidate.getPhysicalHeight());

                    // Some TVs report strange values here, so let's avoid native resolutions on a TV
                    // unless they report greater than 4K resolutions.
                    if (!getActivity().getPackageManager().hasSystemFeature(PackageManager.FEATURE_TELEVISION) ||
                            (width > 3840 || height > 2160)) {
                        addNativeResolutionEntries(width, height, hasInsets);
                    }

                    if ((width >= 3840 || height >= 2160) && maxSupportedResW < 3840) {
                        maxSupportedResW = 3840;
                    }
                    else if ((width >= 2560 || height >= 1440) && maxSupportedResW < 2560) {
                        maxSupportedResW = 2560;
                    }
                    else if ((width >= 1920 || height >= 1080) && maxSupportedResW < 1920) {
                        maxSupportedResW = 1920;
                    }

                    if (candidate.getRefreshRate() > maxSupportedFps) {
                        maxSupportedFps = candidate.getRefreshRate();
                    }
                }

                // This must be called to do runtime initialization before calling functions that evaluate
                // decoder lists.
                MediaCodecHelper.initialize(getContext(), GlPreferences.readPreferences(getContext()).glRenderer);

                MediaCodecInfo avcDecoder = MediaCodecHelper.findProbableSafeDecoder("video/avc", -1);
                MediaCodecInfo hevcDecoder = MediaCodecHelper.findProbableSafeDecoder("video/hevc", -1);

                if (avcDecoder != null) {
                    Range<Integer> avcWidthRange = avcDecoder.getCapabilitiesForType("video/avc").getVideoCapabilities().getSupportedWidths();

                    LimeLog.info("AVC supported width range: "+avcWidthRange.getLower()+" - "+avcWidthRange.getUpper());

                    // If 720p is not reported as supported, ignore all results from this API
                    if (avcWidthRange.contains(1280)) {
                        if (avcWidthRange.contains(3840) && maxSupportedResW < 3840) {
                            maxSupportedResW = 3840;
                        }
                        else if (avcWidthRange.contains(1920) && maxSupportedResW < 1920) {
                            maxSupportedResW = 1920;
                        }
                        else if (maxSupportedResW < 1280) {
                            maxSupportedResW = 1280;
                        }
                    }
                }

                if (hevcDecoder != null) {
                    Range<Integer> hevcWidthRange = hevcDecoder.getCapabilitiesForType("video/hevc").getVideoCapabilities().getSupportedWidths();

                    LimeLog.info("HEVC supported width range: "+hevcWidthRange.getLower()+" - "+hevcWidthRange.getUpper());

                    // If 720p is not reported as supported, ignore all results from this API
                    if (hevcWidthRange.contains(1280)) {
                        if (hevcWidthRange.contains(3840) && maxSupportedResW < 3840) {
                            maxSupportedResW = 3840;
                        }
                        else if (hevcWidthRange.contains(1920) && maxSupportedResW < 1920) {
                            maxSupportedResW = 1920;
                        }
                        else if (maxSupportedResW < 1280) {
                            maxSupportedResW = 1280;
                        }
                    }
                }

                LimeLog.info("Maximum resolution slot: "+maxSupportedResW);

                if (maxSupportedResW != 0) {
                    if (maxSupportedResW < 3840) {
                        // 4K is unsupported
                        removeValue(PreferenceConfiguration.RESOLUTION_PREF_STRING, PreferenceConfiguration.RES_4K, new Runnable() {
                            @Override
                            public void run() {
                                SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(SettingsFragment.this.getActivity());
                                setValue(PreferenceConfiguration.RESOLUTION_PREF_STRING, PreferenceConfiguration.RES_1440P);
                                resetBitrateToDefault(prefs, null, null);
                            }
                        });
                    }
                    if (maxSupportedResW < 2560) {
                        // 1440p is unsupported
                        removeValue(PreferenceConfiguration.RESOLUTION_PREF_STRING, PreferenceConfiguration.RES_1440P, new Runnable() {
                            @Override
                            public void run() {
                                SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(SettingsFragment.this.getActivity());
                                setValue(PreferenceConfiguration.RESOLUTION_PREF_STRING, PreferenceConfiguration.RES_1080P);
                                resetBitrateToDefault(prefs, null, null);
                            }
                        });
                    }
                    if (maxSupportedResW < 1920) {
                        // 1080p is unsupported
                        removeValue(PreferenceConfiguration.RESOLUTION_PREF_STRING, PreferenceConfiguration.RES_1080P, new Runnable() {
                            @Override
                            public void run() {
                                SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(SettingsFragment.this.getActivity());
                                setValue(PreferenceConfiguration.RESOLUTION_PREF_STRING, PreferenceConfiguration.RES_720P);
                                resetBitrateToDefault(prefs, null, null);
                            }
                        });
                    }
                    // Never remove 720p
                }
            }
            else {
                // We can get the true metrics via the getRealMetrics() function (unlike the lies
                // that getWidth() and getHeight() tell to us).
                DisplayMetrics metrics = new DisplayMetrics();
                display.getRealMetrics(metrics);
                int width = Math.max(metrics.widthPixels, metrics.heightPixels);
                int height = Math.min(metrics.widthPixels, metrics.heightPixels);
                addNativeResolutionEntries(width, height, false);
            }

            if (!PreferenceConfiguration.readPreferences(this.getActivity()).unlockFps) {
                // We give some extra room in case the FPS is rounded down
                if (maxSupportedFps < 118) {
                    removeValue(PreferenceConfiguration.FPS_PREF_STRING, "120", new Runnable() {
                        @Override
                        public void run() {
                            SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(SettingsFragment.this.getActivity());
                            setValue(PreferenceConfiguration.FPS_PREF_STRING, "90");
                            resetBitrateToDefault(prefs, null, null);
                        }
                    });
                }
                if (maxSupportedFps < 88) {
                    // 1080p is unsupported
                    removeValue(PreferenceConfiguration.FPS_PREF_STRING, "90", new Runnable() {
                        @Override
                        public void run() {
                            SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(SettingsFragment.this.getActivity());
                            setValue(PreferenceConfiguration.FPS_PREF_STRING, "60");
                            resetBitrateToDefault(prefs, null, null);
                        }
                    });
                }
                // Never remove 30 FPS or 60 FPS
            }
            addNativeFrameRateEntry(maxSupportedFps);

            // Android L introduces the drop duplicate behavior of releaseOutputBuffer()
            // that the unlock FPS option relies on to not massively increase latency.
            findPreference(PreferenceConfiguration.UNLOCK_FPS_STRING).setOnPreferenceChangeListener(new Preference.OnPreferenceChangeListener() {
                @Override
                public boolean onPreferenceChange(Preference preference, Object newValue) {
                    // HACK: We need to let the preference change succeed before reinitializing to ensure
                    // it's reflected in the new layout.
                    final Handler h = new Handler();
                    h.postDelayed(new Runnable() {
                        @Override
                        public void run() {
                            // Ensure the activity is still open when this timeout expires
                            StreamSettings settingsActivity = (StreamSettings) SettingsFragment.this.getActivity();
                            if (settingsActivity != null) {
                                settingsActivity.reloadSettings();
                            }
                        }
                    }, 500);

                    // Allow the original preference change to take place
                    return true;
                }
            });

            // Remove HDR preference for devices below Nougat
            if (Build.VERSION.SDK_INT < Build.VERSION_CODES.N) {
                LimeLog.info("Excluding HDR toggle based on OS");
                PreferenceCategory category =
                        (PreferenceCategory) findPreference("category_advanced_settings");
                category.removePreference(findPreference("checkbox_enable_hdr"));
            }
            else {
                Display.HdrCapabilities hdrCaps = display.getHdrCapabilities();

                // We must now ensure our display is compatible with HDR10
                boolean foundHdr10 = false;
                if (hdrCaps != null) {
                    // getHdrCapabilities() returns null on Lenovo Lenovo Mirage Solo (vega), Android 8.0
                    for (int hdrType : hdrCaps.getSupportedHdrTypes()) {
                        if (hdrType == Display.HdrCapabilities.HDR_TYPE_HDR10) {
                            foundHdr10 = true;
                            break;
                        }
                    }
                }

                if (!foundHdr10) {
                    LimeLog.info("Excluding HDR toggle based on display capabilities");
                    PreferenceCategory category =
                            (PreferenceCategory) findPreference("category_advanced_settings");
                    category.removePreference(findPreference("checkbox_enable_hdr"));
                }
                else if (PreferenceConfiguration.isShieldAtvFirmwareWithBrokenHdr()) {
                    LimeLog.info("Disabling HDR toggle on old broken SHIELD TV firmware");
                    PreferenceCategory category =
                            (PreferenceCategory) findPreference("category_advanced_settings");
                    CheckBoxPreference hdrPref = (CheckBoxPreference) category.findPreference("checkbox_enable_hdr");
                    hdrPref.setEnabled(false);
                    hdrPref.setChecked(false);
                    hdrPref.setSummary("Update the firmware on your NVIDIA SHIELD Android TV to enable HDR");
                }
            }

            // HDR requires HEVC or AV1: disable the toggle when the video
            // format is forced to H.264 (the pref may already be removed above
            // on devices without HDR10 support).
            Preference hdrToggle = findPreference("checkbox_enable_hdr");
            if (hdrToggle != null) {
                SharedPreferences formatPrefs = PreferenceManager.getDefaultSharedPreferences(getActivity());
                if (QualityPresetSelector.isHdrIncompatibleVideoFormat(
                        formatPrefs.getString("video_format", "auto"))) {
                    hdrToggle.setEnabled(false);
                    CheckBoxPreference hdrCheckBox = (CheckBoxPreference) hdrToggle;
                    if (hdrCheckBox.isChecked()) {
                        // H.264 cannot carry the HDR stream requested by this
                        // setting. Clear the stale value instead of leaving a
                        // checked-but-disabled preference that affects startup.
                        hdrCheckBox.setChecked(false);
                    }
                    hdrToggle.setSummary(R.string.summary_hdr_disabled_h264);
                }
            }

            // Re-evaluate the HDR toggle when the video format changes without a full reload
            findPreference("video_format").setOnPreferenceChangeListener(new Preference.OnPreferenceChangeListener() {
                @Override
                public boolean onPreferenceChange(Preference preference, Object newValue) {
                    updateHdrPreferenceState((String) newValue);
                    return true;
                }
            });

            // Add a listener to the FPS and resolution preference
            // so the bitrate can be auto-adjusted
            findPreference(PreferenceConfiguration.RESOLUTION_PREF_STRING).setOnPreferenceChangeListener(new Preference.OnPreferenceChangeListener() {
                @Override
                public boolean onPreferenceChange(Preference preference, Object newValue) {
                    SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(SettingsFragment.this.getActivity());
                    String valueStr = (String) newValue;

                    // Detect if this value is the native resolution option
                    CharSequence[] values = ((ListPreference)preference).getEntryValues();
                    boolean isNativeRes = true;
                    for (int i = 0; i < values.length; i++) {
                        // Look for a match prior to the start of the native resolution entries
                        if (valueStr.equals(values[i].toString()) && i < nativeResolutionStartIndex) {
                            isNativeRes = false;
                            break;
                        }
                    }

                    // If this is native resolution, show the warning dialog
                    if (isNativeRes) {
                        Dialog.displayDialog(getActivity(),
                                getResources().getString(R.string.title_native_res_dialog),
                                getResources().getString(R.string.text_native_res_dialog),
                                false);
                    }

                    // Write the new bitrate value
                    resetBitrateToDefault(prefs, valueStr, null);

                    // Manual change: the preset no longer matches
                    markPresetCustom();

                    // Allow the original preference change to take place
                    return true;
                }
            });
            findPreference(PreferenceConfiguration.FPS_PREF_STRING).setOnPreferenceChangeListener(new Preference.OnPreferenceChangeListener() {
                @Override
                public boolean onPreferenceChange(Preference preference, Object newValue) {
                    SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(SettingsFragment.this.getActivity());
                    String valueStr = (String) newValue;

                    // If this is native frame rate, show the warning dialog
                    CharSequence[] values = ((ListPreference)preference).getEntryValues();
                    if (nativeFramerateShown && values[values.length - 1].toString().equals(newValue.toString())) {
                        Dialog.displayDialog(getActivity(),
                                getResources().getString(R.string.title_native_fps_dialog),
                                getResources().getString(R.string.text_native_res_dialog),
                                false);
                    }

                    // Write the new bitrate value
                    resetBitrateToDefault(prefs, null, valueStr);

                    // Manual change: the preset no longer matches
                    markPresetCustom();

                    // Allow the original preference change to take place
                    return true;
                }
            });

            // Moonlight Ultimate quality presets: reflect the current
            // settings and apply resolution/FPS/bitrate together.
            ListPreference presetPref = (ListPreference) findPreference(PRESET_PREF_STRING);
            if (presetPref != null) {
                SharedPreferences presetPrefs = PreferenceManager.getDefaultSharedPreferences(getActivity());
                presetPref.setValue(getCurrentPreset(presetPrefs));
                presetPref.setOnPreferenceChangeListener(new Preference.OnPreferenceChangeListener() {
                    @Override
                    public boolean onPreferenceChange(Preference preference, Object newValue) {
                        applyPreset((String) newValue);
                        return true;
                    }
                });
            }

            // Changing the bitrate manually also makes the preset custom
            Preference bitratePref = findPreference(PreferenceConfiguration.BITRATE_PREF_STRING);
            if (bitratePref != null) {
                bitratePref.setOnPreferenceChangeListener(new Preference.OnPreferenceChangeListener() {
                    @Override
                    public boolean onPreferenceChange(Preference preference, Object newValue) {
                        markPresetCustom();
                        return true;
                    }
                });
            }

            captureOriginalSummaries(screen);
            updateAllDynamicSummaries();

            categoriesByKey.clear();
            for (int i = 0; i < screen.getPreferenceCount(); i++) {
                Preference p = screen.getPreference(i);
                if (p instanceof PreferenceCategory && p.getKey() != null) {
                    categoriesByKey.put(p.getKey(), (PreferenceCategory) p);
                }
            }

            Bundle args = getArguments();
            int initialTab = args != null ? args.getInt(ARG_TAB_INDEX, 0) : 0;
            showTab(initialTab);
        }

        void showTab(int tabIndex) {
            PreferenceScreen screen = getPreferenceScreen();
            if (screen == null || categoriesByKey.isEmpty()) {
                return;
            }
            if (tabIndex < 0 || tabIndex >= TAB_CATEGORIES.length) {
                tabIndex = 0;
            }
            screen.removeAll();
            for (String key : TAB_CATEGORIES[tabIndex]) {
                PreferenceCategory cat = categoriesByKey.get(key);
                if (cat != null) {
                    screen.addPreference(cat);
                }
            }
            updateAllDynamicSummaries();

            View root = getView();
            if (root != null) {
                ListView listView = root.findViewById(android.R.id.list);
                if (listView != null) {
                    listView.setSelection(0);
                }
            }
        }
    }
}
