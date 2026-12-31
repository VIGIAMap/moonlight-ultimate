package com.limelight;

import java.io.FileNotFoundException;
import java.io.IOException;
import java.net.UnknownHostException;
import java.io.StringReader;
import java.util.ArrayList;
import java.util.List;

import com.limelight.binding.PlatformBinding;
import com.limelight.binding.crypto.AndroidCryptoProvider;
import com.limelight.computers.ComputerManagerListener;
import com.limelight.computers.ComputerManagerService;
import com.limelight.grid.AppGridAdapter;
import com.limelight.grid.PcGridAdapter;
import com.limelight.grid.assets.DiskAssetLoader;
import com.limelight.nvstream.http.ComputerDetails;
import com.limelight.nvstream.http.NvApp;
import com.limelight.nvstream.http.NvHTTP;
import com.limelight.nvstream.http.PairingManager;
import com.limelight.nvstream.http.PairingManager.PairState;
import com.limelight.nvstream.wol.WakeOnLanSender;
import com.limelight.preferences.AddComputerManually;
import com.limelight.preferences.GlPreferences;
import com.limelight.preferences.LuarNetworkProfiles;
import com.limelight.preferences.LuarQuickPresets;
import com.limelight.preferences.PreferenceConfiguration;
import com.limelight.preferences.StreamSettings;
import com.limelight.ui.AdapterFragment;
import com.limelight.ui.AdapterFragmentCallbacks;
import com.limelight.ui.LuarSunsetHeroView;
import com.limelight.utils.CacheHelper;
import com.limelight.utils.Dialog;
import com.limelight.utils.HelpLauncher;
import com.limelight.utils.LuarControllerPrompts;
import com.limelight.utils.LuarInviteHelper;
import com.limelight.utils.LuarInviteParser;
import com.limelight.utils.LuarTheme;
import com.limelight.utils.ServerHelper;
import com.limelight.utils.ShortcutHelper;
import com.limelight.utils.UiHelper;
import com.limelight.utils.UltimateUpdateChecker;
import com.limelight.utils.UltimateUpdateHelper;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.AlertDialog;
import android.app.Service;
import android.content.DialogInterface;
import android.content.ComponentName;
import android.content.Intent;
import android.content.ServiceConnection;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.hardware.input.InputManager;
import android.opengl.GLSurfaceView;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.preference.PreferenceManager;
import android.view.ContextMenu;
import android.view.Menu;
import android.view.MenuItem;
import android.view.View;
import android.view.WindowInsets;
import android.view.ContextMenu.ContextMenuInfo;
import android.view.View.OnClickListener;
import android.widget.AbsListView;
import android.widget.AdapterView;
import android.widget.AdapterView.OnItemClickListener;
import android.widget.ImageButton;
import android.widget.ImageView;
import android.widget.RelativeLayout;
import android.widget.Toast;
import android.database.DataSetObserver;
import android.view.ViewGroup;
import android.widget.GridView;
import android.widget.TextView;
import android.widget.AdapterView.AdapterContextMenuInfo;

import org.xmlpull.v1.XmlPullParserException;

import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

public class PcView extends Activity implements AdapterFragmentCallbacks {
    public static final String EXTRA_LUAR_INVITE_URI = "luar_invite_uri";

    private RelativeLayout noPcFoundLayout;
    private PcGridAdapter pcGridAdapter;
    private AppGridAdapter homeGamesAdapter;
    private ComputerDetails homeGamesComputer;
    private String homeGamesLoadedUuid;
    private String homeGamesLiveSyncedUuid;
    private String selectedHomePcUuid;
    private String pendingInviteUri;
    private ShortcutHelper shortcutHelper;
    private ComputerManagerService.ComputerManagerBinder managerBinder;
    private InputManager inputManager;
    private boolean inputListenerRegistered;
    private final InputManager.InputDeviceListener inputDeviceListener =
            new InputManager.InputDeviceListener() {
                @Override
                public void onInputDeviceAdded(int deviceId) {
                    updateControllerPromptPill();
                }

                @Override
                public void onInputDeviceRemoved(int deviceId) {
                    updateControllerPromptPill();
                }

                @Override
                public void onInputDeviceChanged(int deviceId) {
                    updateControllerPromptPill();
                }
            };
    private boolean freezeUpdates, runningPolling, inForeground, completeOnCreateCalled;
    private boolean autoPingBusy = false;
    private final ServiceConnection serviceConnection = new ServiceConnection() {
        public void onServiceConnected(ComponentName className, IBinder binder) {
            final ComputerManagerService.ComputerManagerBinder localBinder =
                    ((ComputerManagerService.ComputerManagerBinder)binder);

            // Wait in a separate thread to avoid stalling the UI
            new Thread() {
                @Override
                public void run() {
                    // Wait for the binder to be ready
                    localBinder.waitForReady();

                    // Now make the binder visible
                    managerBinder = localBinder;

                    // Start updates
                    startComputerUpdates();

                    // Force a keypair to be generated early to avoid discovery delays
                    new AndroidCryptoProvider(PcView.this).getClientCertificate();

                    runOnUiThread(new Runnable() {
                        @Override
                        public void run() {
                            maybeProcessPendingInvite();
                        }
                    });
                }
            }.start();
        }

        public void onServiceDisconnected(ComponentName className) {
            managerBinder = null;
        }
    };

    @Override
    public void onConfigurationChanged(Configuration newConfig) {
        super.onConfigurationChanged(newConfig);

        // Only reinitialize views if completeOnCreate() was called
        // before this callback. If it was not, completeOnCreate() will
        // handle initializing views with the config change accounted for.
        // This is not prone to races because both callbacks are invoked
        // in the main thread.
        if (completeOnCreateCalled) {
            // Reinitialize views just in case orientation changed
            initializeViews();
        }
    }

    private final static int PAIR_ID = 2;
    private final static int UNPAIR_ID = 3;
    private final static int WOL_ID = 4;
    private final static int DELETE_ID = 5;
    private final static int RESUME_ID = 6;
    private final static int QUIT_ID = 7;
    private final static int VIEW_DETAILS_ID = 8;
    private final static int FULL_APP_LIST_ID = 9;
    private final static int TEST_NETWORK_ID = 10;
    private final static int GAMESTREAM_EOL_ID = 11;
    private final static int REFRESH_GAMES_ID = 12;
    private final static int REQUEST_SCAN_QR = 4101;

    private void initializeViews() {
        setContentView(R.layout.activity_pc_view);

        UiHelper.notifyNewRootView(this);

        // Allow floating expanded PiP overlays while browsing PCs
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            setShouldDockBigOverlays(false);
        }

        // Set default preferences if we've never been run
        PreferenceManager.setDefaultValues(this, R.xml.preferences, false);

        // Set the correct layout for the PC grid
        pcGridAdapter.updateLayoutWithPreferences(this, PreferenceConfiguration.readPreferences(this));
        pcGridAdapter.setWakeOnLanListener(new PcGridAdapter.WakeOnLanListener() {
            @Override
            public void onWakeOnLan(ComputerDetails computer) {
                doWakeOnLan(computer);
            }
        });

        // Setup the list view
        ImageButton settingsButton = findViewById(R.id.settingsButton);
        ImageButton addComputerButton = findViewById(R.id.manuallyAddPc);
        ImageButton helpButton = findViewById(R.id.helpButton);

        settingsButton.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                startActivity(new Intent(PcView.this, StreamSettings.class));
            }
        });
        addComputerButton.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                Intent i = new Intent(PcView.this, AddComputerManually.class);
                startActivity(i);
            }
        });
        helpButton.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                HelpLauncher.launchSetupGuide(PcView.this);
            }
        });

        View joinInviteButton = findViewById(R.id.ultimateJoinInviteButton);
        if (joinInviteButton != null) {
            joinInviteButton.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    openJoinInviteDialogWithQr();
                }
            });
        }

        View topBar = findViewById(R.id.ultimateTopBar);
        if (topBar != null) {
            UiHelper.applyStatusBarPadding(topBar);
        }

        View themeButton = findViewById(R.id.ultimateThemeButton);
        if (themeButton != null) {
            themeButton.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    LuarTheme.showThemePickerDialog(PcView.this, new Runnable() {
                        @Override
                        public void run() {
                            applyActiveTheme();
                        }
                    });
                }
            });
        }

        View heroPlayButton = findViewById(R.id.ultimateHeroPlayButton);
        if (heroPlayButton != null) {
            heroPlayButton.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    triggerPrimaryPlayAction();
                }
            });
        }

        View footerPlayButton = findViewById(R.id.ultimateFooterPlayButton);
        if (footerPlayButton != null) {
            footerPlayButton.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    triggerPrimaryPlayAction();
                }
            });
        }

        TextView footerVersionPill = findViewById(R.id.ultimateFooterVersionPill);
        if (footerVersionPill != null) {
            footerVersionPill.setText("v" + BuildConfig.VERSION_NAME);
            footerVersionPill.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    Toast.makeText(PcView.this, R.string.ultimate_update_checking, Toast.LENGTH_SHORT).show();
                    UltimateUpdateChecker.checkLatestAndroidRelease(BuildConfig.VERSION_NAME,
                            new UltimateUpdateChecker.Callback() {
                                @Override
                                public void onResult(final UltimateUpdateChecker.UpdateInfo info) {
                                    runOnUiThread(new Runnable() {
                                        @Override
                                        public void run() {
                                            if (isFinishing()) {
                                                return;
                                            }
                                            if (info.updateAvailable) {
                                                UltimateUpdateHelper.showUpdateDialog(PcView.this, info);
                                            } else {
                                                Toast.makeText(PcView.this, R.string.ultimate_update_up_to_date, Toast.LENGTH_SHORT).show();
                                            }
                                        }
                                    });
                                }

                                @Override
                                public void onError(final String message) {
                                    runOnUiThread(new Runnable() {
                                        @Override
                                        public void run() {
                                            if (!isFinishing()) {
                                                Toast.makeText(PcView.this,
                                                        getString(R.string.ultimate_update_error, message),
                                                        Toast.LENGTH_SHORT).show();
                                            }
                                        }
                                    });
                                }
                            });
                }
            });
        }

        View heroInviteButton = findViewById(R.id.ultimateHeroInviteButton);
        if (heroInviteButton != null) {
            heroInviteButton.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    openJoinInviteDialogWithQr();
                }
            });
        }

        View heroScanQrButton = findViewById(R.id.ultimateHeroScanQrButton);
        if (heroScanQrButton != null) {
            boolean hasCamera = getPackageManager() != null
                    && getPackageManager().hasSystemFeature(PackageManager.FEATURE_CAMERA_ANY);
            if (hasCamera) {
                heroScanQrButton.setVisibility(View.VISIBLE);
                heroScanQrButton.setOnClickListener(new OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        startActivityForResult(
                                new Intent(PcView.this, QrScannerActivity.class),
                                REQUEST_SCAN_QR);
                    }
                });
            } else {
                heroScanQrButton.setVisibility(View.GONE);
            }
        }

        View promptPill = findViewById(R.id.ultimatePromptPill);
        if (promptPill != null) {
            promptPill.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    String manualStyle = LuarControllerPrompts.cycleAndSaveManualStyle(PcView.this);
                    String effectiveStyle = LuarControllerPrompts.getEffectiveStyle(PcView.this);
                    updateControllerPromptPill();
                    Toast.makeText(
                            PcView.this,
                            LuarControllerPrompts.formatSwitchToast(PcView.this, manualStyle, effectiveStyle),
                            Toast.LENGTH_SHORT
                    ).show();
                }
            });
        }

        View autoPingChip = findViewById(R.id.ultimatePresetAutoPing);
        if (autoPingChip != null) {
            autoPingChip.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    runAutoPingPreset();
                }
            });
        }
        bindQuickPresetChip(R.id.ultimatePresetMobile, LuarQuickPresets.ID_MOBILE);
        bindQuickPresetChip(R.id.ultimatePresetPortable, LuarQuickPresets.ID_PORTABLE);
        bindQuickPresetChip(R.id.ultimatePresetTv4k, LuarQuickPresets.ID_TV4K);
        bindQuickPresetChip(R.id.ultimatePresetCompetitive, LuarQuickPresets.ID_COMPETITIVE);

        // Lift the bottom nav above the system navigation bar (edge-to-edge).
        applyBottomNavInsets();
        applyActiveTheme();

        // Moonlight Ultimate bottom navigation: Games opens the app list of
        // the first online paired PC (the mockup's games section); Settings
        // and Add PC duplicate the top-bar actions for thumb reach.
        View navHomeButton = findViewById(R.id.ultimateNavHome);
        if (navHomeButton != null) {
            navHomeButton.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    View scroll = findViewById(R.id.ultimateHomeScroll);
                    if (scroll instanceof android.widget.ScrollView) {
                        ((android.widget.ScrollView) scroll).smoothScrollTo(0, 0);
                    }
                    refreshHomeGamesSection(true);
                }
            });
        }
        View navGamesButton = findViewById(R.id.ultimateNavGames);
        if (navGamesButton != null) {
            navGamesButton.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    openFirstPairedPcAppList();
                }
            });
        }
        View navSettingsButton = findViewById(R.id.ultimateNavSettings);
        if (navSettingsButton != null) {
            navSettingsButton.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    startActivity(new Intent(PcView.this, StreamSettings.class));
                }
            });
        }
        View navAddButton = findViewById(R.id.ultimateNavAdd);
        if (navAddButton != null) {
            navAddButton.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    startActivity(new Intent(PcView.this, AddComputerManually.class));
                }
            });
        }

        // Moonlight Ultimate combined home (portrait & landscape): GAMES section under the
        // PCs, fed from the first paired PC's cached or live app list. Tap launches the
        // game directly when online; long-press or ALL GAMES opens the full AppView.
        final GridView homeGamesGrid = findViewById(R.id.ultimateGamesGrid);
        if (homeGamesGrid != null) {
            homeGamesGrid.setOnItemClickListener(new OnItemClickListener() {
                @Override
                public void onItemClick(AdapterView<?> parent, View view, int pos, long id) {
                    if (homeGamesComputer == null) {
                        return;
                    }
                    if (homeGamesAdapter != null
                            && homeGamesComputer.state == ComputerDetails.State.ONLINE
                            && managerBinder != null) {
                        AppView.AppObject app = (AppView.AppObject) homeGamesAdapter.getItem(pos);
                        if (app != null && app.app != null) {
                            ServerHelper.doStart(PcView.this, app.app, homeGamesComputer, managerBinder);
                            return;
                        }
                    }
                    doAppList(homeGamesComputer, false, false);
                }
            });
            homeGamesGrid.setOnItemLongClickListener(new AdapterView.OnItemLongClickListener() {
                @Override
                public boolean onItemLongClick(AdapterView<?> parent, View view, int pos, long id) {
                    if (homeGamesComputer != null) {
                        doAppList(homeGamesComputer, false, false);
                        return true;
                    }
                    return false;
                }
            });
            View allGamesButton = findViewById(R.id.ultimateAllGamesButton);
            if (allGamesButton != null) {
                allGamesButton.setOnClickListener(new OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        openFirstPairedPcAppList();
                    }
                });
            }
            View refreshGamesButton = findViewById(R.id.ultimateRefreshGamesButton);
            if (refreshGamesButton != null) {
                refreshGamesButton.setOnClickListener(new OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        ComputerDetails target = homeGamesComputer != null
                                ? homeGamesComputer
                                : findFirstOnlinePairedPc();
                        forceSyncHomePc(target);
                    }
                });
            }
            pcGridAdapter.registerDataSetObserver(new DataSetObserver() {
                @Override
                public void onChanged() {
                    refreshHomeGamesSection(false);
                }
            });
            View homeContainer = findViewById(R.id.pcFragmentContainer);
            if (homeContainer != null) {
                homeContainer.post(new Runnable() {
                    @Override
                    public void run() {
                        refreshHomeGamesSection(false);
                    }
                });
            }
        }

        // Amazon review didn't like the help button because the wiki was not entirely
        // navigable via the Fire TV remote (though the relevant parts were). Let's hide
        // it on Fire TV.
        if (getPackageManager().hasSystemFeature("amazon.hardware.fire_tv")) {
            helpButton.setVisibility(View.GONE);
        }

        getFragmentManager().beginTransaction()
            .replace(R.id.pcFragmentContainer, new AdapterFragment())
            .commitAllowingStateLoss();

        noPcFoundLayout = findViewById(R.id.no_pc_found_layout);
        if (pcGridAdapter.getCount() == 0) {
            noPcFoundLayout.setVisibility(View.VISIBLE);
        }
        else {
            noPcFoundLayout.setVisibility(View.INVISIBLE);
        }
        pcGridAdapter.notifyDataSetChanged();
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        // Assume we're in the foreground when created to avoid a race
        // between binding to CMS and onResume()
        inForeground = true;

        // Create a GLSurfaceView to fetch GLRenderer unless we have
        // a cached result already.
        final GlPreferences glPrefs = GlPreferences.readPreferences(this);
        if (!glPrefs.savedFingerprint.equals(Build.FINGERPRINT) || glPrefs.glRenderer.isEmpty()) {
            GLSurfaceView surfaceView = new GLSurfaceView(this);
            surfaceView.setRenderer(new GLSurfaceView.Renderer() {
                @Override
                public void onSurfaceCreated(GL10 gl10, EGLConfig eglConfig) {
                    // Save the GLRenderer string so we don't need to do this next time
                    glPrefs.glRenderer = gl10.glGetString(GL10.GL_RENDERER);
                    glPrefs.savedFingerprint = Build.FINGERPRINT;
                    glPrefs.writePreferences();

                    LimeLog.info("Fetched GL Renderer: " + glPrefs.glRenderer);

                    runOnUiThread(new Runnable() {
                        @Override
                        public void run() {
                            completeOnCreate();
                        }
                    });
                }

                @Override
                public void onSurfaceChanged(GL10 gl10, int i, int i1) {
                }

                @Override
                public void onDrawFrame(GL10 gl10) {
                }
            });
            setContentView(surfaceView);
        }
        else {
            LimeLog.info("Cached GL Renderer: " + glPrefs.glRenderer);
            completeOnCreate();
        }
    }

    private void completeOnCreate() {
        completeOnCreateCalled = true;

        shortcutHelper = new ShortcutHelper(this);

        UiHelper.setLocale(this);

        // Bind to the computer manager service
        bindService(new Intent(PcView.this, ComputerManagerService.class), serviceConnection,
                Service.BIND_AUTO_CREATE);

        pcGridAdapter = new PcGridAdapter(this, PreferenceConfiguration.readPreferences(this));

        initializeViews();

        extractInviteFromIntent(getIntent());
        if (pendingInviteUri == null) {
            LuarTheme.showWhatsNewDialog(this, BuildConfig.VERSION_NAME, false);
        }
        UltimateUpdateHelper.checkForUpdatesOnStartup(this);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQUEST_SCAN_QR && resultCode == RESULT_OK && data != null) {
            String code = data.getStringExtra(QrScannerActivity.EXTRA_QR_RESULT);
            if (code != null && !code.trim().isEmpty()) {
                startInviteJoin(code.trim());
            }
        }
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        extractInviteFromIntent(intent);
        maybeProcessPendingInvite();
    }

    private void extractInviteFromIntent(Intent intent) {
        if (intent == null) {
            return;
        }
        String extra = intent.getStringExtra(EXTRA_LUAR_INVITE_URI);
        if (extra != null && LuarInviteParser.isInviteUri(extra)) {
            pendingInviteUri = extra.trim();
            intent.removeExtra(EXTRA_LUAR_INVITE_URI);
            return;
        }
        String data = intent.getDataString();
        if (data != null && LuarInviteParser.isInviteUri(data)) {
            pendingInviteUri = data.trim();
            intent.setData(null);
        }
    }

    private void maybeProcessPendingInvite() {
        if (pendingInviteUri == null || managerBinder == null || isFinishing()) {
            return;
        }
        String invite = pendingInviteUri;
        pendingInviteUri = null;
        startInviteJoin(invite);
    }

    private void startInviteJoin(String rawInvite) {
        if (managerBinder == null) {
            pendingInviteUri = rawInvite;
            Toast.makeText(PcView.this, getResources().getString(R.string.error_manager_not_running), Toast.LENGTH_LONG).show();
            return;
        }
        LuarInviteHelper.joinInvite(PcView.this, managerBinder, rawInvite, new LuarInviteHelper.Listener() {
            @Override
            public void onBeforeNetworkWork() {
                stopComputerUpdates(true);
            }

            @Override
            public void onPairedSuccess(ComputerDetails computer, boolean newlyPaired) {
                doAppList(computer, newlyPaired, false);
            }

            @Override
            public void onFinishedOrFailed() {
                startComputerUpdates();
            }
        });
    }

    private void startComputerUpdates() {
        // Only allow polling to start if we're bound to CMS, polling is not already running,
        // and our activity is in the foreground.
        if (managerBinder != null && !runningPolling && inForeground) {
            freezeUpdates = false;
            managerBinder.startPolling(new ComputerManagerListener() {
                @Override
                public void notifyComputerUpdated(final ComputerDetails details) {
                    if (!freezeUpdates) {
                        PcView.this.runOnUiThread(new Runnable() {
                            @Override
                            public void run() {
                                updateComputer(details);
                            }
                        });

                        // Add a launcher shortcut for this PC (off the main thread to prevent ANRs)
                        if (details.pairState == PairState.PAIRED) {
                            shortcutHelper.createAppViewShortcutForOnlineHost(details);
                        }
                    }
                }
            });
            runningPolling = true;
        }
    }

    private void stopComputerUpdates(boolean wait) {
        if (managerBinder != null) {
            if (!runningPolling) {
                return;
            }

            freezeUpdates = true;

            managerBinder.stopPolling();

            if (wait) {
                managerBinder.waitForPollingStopped();
            }

            runningPolling = false;
        }
    }

    @Override
    public void onDestroy() {
        super.onDestroy();

        if (managerBinder != null) {
            unbindService(serviceConnection);
        }
    }


    private ComputerDetails findFirstOnlinePairedPc() {
        for (int i = 0; i < pcGridAdapter.getCount(); i++) {
            ComputerDetails details = ((ComputerObject) pcGridAdapter.getItem(i)).details;
            if (details.state == ComputerDetails.State.ONLINE &&
                    details.pairState == PairState.PAIRED) {
                return details;
            }
        }
        return null;
    }

    private void forceSyncHomePc(ComputerDetails computer) {
        if (computer == null) {
            Toast.makeText(PcView.this, R.string.ultimate_no_paired_pc, Toast.LENGTH_SHORT).show();
            return;
        }
        if (computer.state != ComputerDetails.State.ONLINE || managerBinder == null) {
            Toast.makeText(PcView.this, R.string.error_pc_offline, Toast.LENGTH_SHORT).show();
            return;
        }
        new DiskAssetLoader(PcView.this).deleteAssetsForComputer(computer.uuid);
        homeGamesLiveSyncedUuid = null;
        homeGamesLoadedUuid = null;
        Toast.makeText(PcView.this, R.string.ultimate_syncing_pc_data, Toast.LENGTH_SHORT).show();
        refreshHomeGamesSection(true);
    }

    private void openFirstPairedPcAppList() {
        ComputerDetails pc = findFirstOnlinePairedPc();
        if (pc != null) {
            doAppList(pc, false, false);
            return;
        }
        Toast.makeText(PcView.this, R.string.ultimate_no_paired_pc, Toast.LENGTH_SHORT).show();
    }

    private void refreshHomeGamesSection(final boolean force) {
        GridView gamesGrid = findViewById(R.id.ultimateGamesGrid);
        if (gamesGrid == null) {
            return;
        }
        final List<ComputerDetails> pairedPcs = new ArrayList<>();
        ComputerDetails firstOnlinePaired = null;
        ComputerDetails selectedMatch = null;
        for (int i = 0; i < pcGridAdapter.getCount(); i++) {
            ComputerDetails details = ((ComputerObject) pcGridAdapter.getItem(i)).details;
            if (details.pairState == PairState.PAIRED) {
                pairedPcs.add(details);
                if (selectedHomePcUuid != null && selectedHomePcUuid.equals(details.uuid)) {
                    selectedMatch = details;
                }
                if (firstOnlinePaired == null && details.state == ComputerDetails.State.ONLINE) {
                    firstOnlinePaired = details;
                }
            }
        }
        ComputerDetails target = selectedMatch != null
                ? selectedMatch
                : (firstOnlinePaired != null ? firstOnlinePaired : (pairedPcs.isEmpty() ? null : pairedPcs.get(0)));

        updateHomePcSelector(pairedPcs, target);

        if (target == null) {
            homeGamesLoadedUuid = null;
            showHomeGamesEmpty(getString(R.string.ultimate_games_empty_no_pc));
            return;
        }
        if (!force && target.uuid.equals(homeGamesLoadedUuid) && target.uuid.equals(homeGamesLiveSyncedUuid)) {
            updateHomeSectionHeights();
            return;
        }
        final ComputerDetails computer = target;
        new Thread(new Runnable() {
            @Override
            public void run() {
                String cachedRaw = null;
                boolean showedCache = false;
                try {
                    cachedRaw = CacheHelper.readInputStreamToString(
                            CacheHelper.openCacheFileForInput(getCacheDir(), "applist", computer.uuid));
                    if (cachedRaw != null && !cachedRaw.isEmpty()) {
                        final List<NvApp> cachedApplist = NvHTTP.getAppListByReader(new StringReader(cachedRaw));
                        if (cachedApplist != null && !cachedApplist.isEmpty()) {
                            showedCache = true;
                            runOnUiThread(new Runnable() {
                                @Override
                                public void run() {
                                    if (!isFinishing()) {
                                        showHomeGames(computer, cachedApplist);
                                    }
                                }
                            });
                        }
                    }
                } catch (Exception ignored) {
                }

                // Always perform a live sync once per session (or when forced) so newly added,
                // removed, or cover-updated Host apps appear on Home without needing to clear cache.
                if (computer.state == ComputerDetails.State.ONLINE && managerBinder != null &&
                        (force || !computer.uuid.equals(homeGamesLiveSyncedUuid))) {
                    try {
                        NvHTTP http = new NvHTTP(
                                ServerHelper.getCurrentAddressFromComputer(computer),
                                computer.httpsPort,
                                managerBinder.getUniqueId(),
                                computer.serverCert,
                                PlatformBinding.getCryptoProvider(PcView.this));
                        String raw = http.getAppListRaw();
                        if (raw != null && !raw.isEmpty()) {
                            try (java.io.OutputStream out = CacheHelper.openCacheFileForOutput(getCacheDir(), "applist", computer.uuid)) {
                                CacheHelper.writeStringToOutputStream(out, raw);
                            }
                            final List<NvApp> freshApplist = NvHTTP.getAppListByReader(new StringReader(raw));
                            homeGamesLiveSyncedUuid = computer.uuid;
                            if (force || !showedCache || cachedRaw == null || !raw.equals(cachedRaw)) {
                                runOnUiThread(new Runnable() {
                                    @Override
                                    public void run() {
                                        if (!isFinishing()) {
                                            showHomeGames(computer, freshApplist);
                                        }
                                    }
                                });
                            }
                            return;
                        }
                    } catch (Exception ignored) {
                    }
                }

                if (!showedCache) {
                    runOnUiThread(new Runnable() {
                        @Override
                        public void run() {
                            if (!isFinishing()) {
                                homeGamesLoadedUuid = computer.uuid;
                                showHomeGamesEmpty(getString(
                                        R.string.ultimate_games_empty_not_loaded, computer.name));
                            }
                        }
                    });
                }
            }
        }).start();
    }

    private void updateHomePcSelector(final List<ComputerDetails> pairedPcs, final ComputerDetails selected) {
        TextView selector = findViewById(R.id.ultimateHomePcSelector);
        if (selector == null) {
            return;
        }
        if (selected == null || pairedPcs.isEmpty()) {
            selector.setVisibility(View.GONE);
            selector.setOnClickListener(null);
            return;
        }
        selector.setVisibility(View.VISIBLE);
        if (pairedPcs.size() > 1) {
            selector.setText(selected.name + " \u25BE");
            selector.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    CharSequence[] names = new CharSequence[pairedPcs.size()];
                    for (int i = 0; i < pairedPcs.size(); i++) {
                        names[i] = pairedPcs.get(i).name;
                    }
                    new AlertDialog.Builder(PcView.this)
                            .setTitle(R.string.ultimate_select_home_pc)
                            .setItems(names, new DialogInterface.OnClickListener() {
                                @Override
                                public void onClick(DialogInterface dialog, int which) {
                                    selectedHomePcUuid = pairedPcs.get(which).uuid;
                                    refreshHomeGamesSection(true);
                                }
                            })
                            .show();
                }
            });
        }
        else {
            selector.setText(selected.name);
            selector.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    doAppList(selected, false, false);
                }
            });
        }
    }

    private void showHomeGamesEmpty(String message) {
        GridView gamesGrid = findViewById(R.id.ultimateGamesGrid);
        if (gamesGrid == null) {
            return;
        }
        if (homeGamesAdapter != null) {
            homeGamesAdapter.cancelQueuedOperations();
            homeGamesAdapter = null;
        }
        homeGamesComputer = null;
        gamesGrid.setAdapter(null);
        TextView empty = findViewById(R.id.ultimateGamesEmpty);
        if (empty != null) {
            empty.setText(message);
            empty.setVisibility(View.VISIBLE);
        }
        updateHomeSectionHeights();
    }

    private void showHomeGames(ComputerDetails computer, List<NvApp> applist) {
        GridView gamesGrid = findViewById(R.id.ultimateGamesGrid);
        if (gamesGrid == null) {
            return;
        }
        homeGamesLoadedUuid = computer.uuid;
        if (applist == null || applist.isEmpty()) {
            showHomeGamesEmpty(getString(R.string.ultimate_games_empty_not_loaded, computer.name));
            return;
        }
        if (homeGamesAdapter != null) {
            homeGamesAdapter.cancelQueuedOperations();
        }
        homeGamesComputer = computer;
        homeGamesAdapter = new AppGridAdapter(this,
                PreferenceConfiguration.readPreferences(this), computer,
                managerBinder != null ? managerBinder.getUniqueId() : "", false);
        for (NvApp app : applist) {
            homeGamesAdapter.addApp(new AppView.AppObject(app));
        }
        gamesGrid.setAdapter(homeGamesAdapter);
        TextView empty = findViewById(R.id.ultimateGamesEmpty);
        if (empty != null) {
            empty.setVisibility(View.GONE);
        }
        updateHomeSectionHeights();
    }

    private int dpToPx(int dp) {
        return (int) (dp * getResources().getDisplayMetrics().density);
    }

    private void updateHomeSectionHeights() {
        View container = findViewById(R.id.pcFragmentContainer);
        GridView gamesGrid = findViewById(R.id.ultimateGamesGrid);
        if (container == null || gamesGrid == null) {
            return;
        }
        int width = container.getWidth();
        if (width <= 0) {
            width = getResources().getDisplayMetrics().widthPixels;
        }
        int cols = Math.max(1, width / Math.max(1, dpToPx(172)));
        int rows = (pcGridAdapter.getCount() + cols - 1) / cols;
        if (rows < 1) {
            rows = 1;
        }
        ViewGroup.LayoutParams lp = container.getLayoutParams();
        if (lp != null) {
            lp.height = rows * dpToPx(106);
            container.setLayoutParams(lp);
        }
        int gcount = homeGamesAdapter != null ? homeGamesAdapter.getCount() : 0;
        int gcols = Math.max(1, gamesGrid.getNumColumns());
        int grows = (gcount + gcols - 1) / gcols;
        ViewGroup.LayoutParams glp = gamesGrid.getLayoutParams();
        if (glp != null) {
            glp.height = gcount == 0 ? 0 : grows * dpToPx(158) + (grows - 1) * dpToPx(8);
            gamesGrid.setLayoutParams(glp);
        }
    }

    private void bindQuickPresetChip(int viewId, final String presetId) {
        View chip = findViewById(viewId);
        if (chip != null) {
            chip.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    applyQuickPreset(presetId);
                }
            });
        }
    }

    private void openJoinInviteDialogWithQr() {
        LuarInviteHelper.showJoinInviteDialog(PcView.this, "",
                new LuarInviteHelper.InviteSubmitCallback() {
                    @Override
                    public void onSubmit(String inviteCode) {
                        startInviteJoin(inviteCode);
                    }
                },
                new Runnable() {
                    @Override
                    public void run() {
                        startActivityForResult(
                                new Intent(PcView.this, QrScannerActivity.class),
                                REQUEST_SCAN_QR);
                    }
                });
    }

    private void triggerPrimaryPlayAction() {
        ComputerDetails target = (homeGamesComputer != null
                && homeGamesComputer.state == ComputerDetails.State.ONLINE
                && homeGamesComputer.pairState == PairState.PAIRED)
                ? homeGamesComputer
                : findFirstOnlinePairedPc();
        if (target != null) {
            doAppList(target, false, false);
            return;
        }
        Toast.makeText(this, R.string.ultimate_no_paired_pc, Toast.LENGTH_SHORT).show();
        openJoinInviteDialogWithQr();
    }

    private void updateHeroCard() {
        LuarTheme.Palette p = LuarTheme.current(this);
        View artwork = findViewById(R.id.ultimateHeroArtwork);
        if (artwork instanceof LuarSunsetHeroView) {
            ((LuarSunsetHeroView) artwork).setPalette(p);
        } else {
            View card = findViewById(R.id.ultimateHeroCard);
            if (card != null) {
                card.setBackground(LuarTheme.createHeroSunsetBackground(p, 0f, 0));
            }
        }
        View accentBar = findViewById(R.id.ultimateHeroAccentBar);
        if (accentBar != null) {
            accentBar.setBackgroundColor(p.accent);
            accentBar.setVisibility(View.GONE);
        }
        int[] tickIds = new int[] {
                R.id.ultimateComputersTick,
                R.id.ultimatePresetsTick,
                R.id.ultimateGamesTick
        };
        for (int tickId : tickIds) {
            View tick = findViewById(tickId);
            if (tick != null) {
                tick.setBackgroundColor(p.accent);
            }
        }
        TextView heroBadge = findViewById(R.id.ultimateHeroBadge);
        if (heroBadge != null) {
            heroBadge.setBackground(LuarTheme.createFocusablePill(
                    0x77120B0F, 0x33FFFFFF, p.accent, dpToPx(16), dpToPx(1), dpToPx(2)));
            heroBadge.setTextColor(0xFFFBF5EE);
        }
        TextView heroTitle = findViewById(R.id.ultimateHeroTitle);
        if (heroTitle != null) {
            heroTitle.setTextColor(0xFFFBF5EE);
        }
        PreferenceConfiguration cfg = PreferenceConfiguration.readPreferences(this);
        String resShort = cfg.height >= 2160 ? "4K"
                : (cfg.height >= 1440 ? "1440p"
                : (cfg.height >= 1080 ? "1080p" : cfg.width + "×" + cfg.height));
        int mbps = Math.max(1, Math.round(cfg.bitrate / 1000.0f));
        String promptLabel = LuarControllerPrompts.formatPillLabel(
                this, LuarControllerPrompts.getEffectiveStyle(this));
        String codecLabel;
        if (cfg.videoFormat == PreferenceConfiguration.FormatOption.FORCE_AV1) {
            codecLabel = "AV1";
        } else if (cfg.videoFormat == PreferenceConfiguration.FormatOption.FORCE_HEVC) {
            codecLabel = "HEVC";
        } else if (cfg.videoFormat == PreferenceConfiguration.FormatOption.FORCE_H264) {
            codecLabel = "H.264";
        } else {
            codecLabel = "Auto";
        }
        String hdrLabel = cfg.enableHdr ? "HDR" : "SDR";

        TextView heroSpec = findViewById(R.id.ultimateHeroSpecText);
        if (heroSpec != null) {
            heroSpec.setText(getString(R.string.ultimate_hero_spec_format,
                    resShort, cfg.fps, mbps, promptLabel));
            heroSpec.setTextColor(0xFFEADCE2);
        }

        // Update 4-column telemetry strip (exact mirror of Desktop hero footer)
        TextView statGraphics = findViewById(R.id.ultimateStatGraphics);
        if (statGraphics != null) {
            statGraphics.setText(codecLabel + " · " + hdrLabel);
            statGraphics.setTextColor(p.fg);
        }
        TextView statRes = findViewById(R.id.ultimateStatRes);
        if (statRes != null) {
            statRes.setText(resShort + " · " + cfg.fps + " Hz");
            statRes.setTextColor(p.fg);
        }
        TextView statBitrate = findViewById(R.id.ultimateStatBitrate);
        if (statBitrate != null) {
            statBitrate.setText(mbps + " Mbps");
            statBitrate.setTextColor(p.fg);
        }
        TextView statInput = findViewById(R.id.ultimateStatInput);
        if (statInput != null) {
            statInput.setText(promptLabel);
            statInput.setTextColor(p.accent);
        }

        TextView footerSummary = findViewById(R.id.ultimateFooterSummary);
        if (footerSummary != null) {
            footerSummary.setText(getString(R.string.ultimate_hero_title) + " · "
                    + resShort + " · " + cfg.fps + " FPS · " + mbps + " Mbps");
            footerSummary.setTextColor(p.fgMuted);
        }

        int focusRing = LuarTheme.THEME_PAPER.equals(p.id) ? 0xFF160D0B : 0xFFFBF5EE;
        TextView playBtn = findViewById(R.id.ultimateHeroPlayButton);
        if (playBtn != null) {
            playBtn.setBackground(LuarTheme.createFocusablePill(
                    p.ctaLight, p.ctaLight, p.accent, dpToPx(24), dpToPx(1), dpToPx(3)));
            playBtn.setTextColor(p.ctaLightFg);
        }
        TextView scanBtn = findViewById(R.id.ultimateHeroScanQrButton);
        if (scanBtn != null) {
            scanBtn.setBackground(LuarTheme.createFocusablePill(
                    0x66120B0F, 0x99FBF5EE, focusRing, dpToPx(22), dpToPx(1), dpToPx(3)));
            scanBtn.setTextColor(0xFFFBF5EE);
        }
        TextView invBtn = findViewById(R.id.ultimateHeroInviteButton);
        if (invBtn != null) {
            invBtn.setBackground(LuarTheme.createFocusablePill(
                    0x66120B0F, 0x99FBF5EE, focusRing, dpToPx(22), dpToPx(1), dpToPx(3)));
            invBtn.setTextColor(0xFFFBF5EE);
        }
    }

    private void runAutoPingPreset() {
        if (autoPingBusy) {
            return;
        }
        final ComputerDetails target = (homeGamesComputer != null
                && homeGamesComputer.state == ComputerDetails.State.ONLINE)
                ? homeGamesComputer
                : findFirstOnlinePairedPc();
        if (target == null) {
            Toast.makeText(this, R.string.ultimate_auto_ping_no_pc, Toast.LENGTH_SHORT).show();
            return;
        }
        autoPingBusy = true;
        final TextView autoChip = findViewById(R.id.ultimatePresetAutoPing);
        if (autoChip != null) {
            autoChip.setText(R.string.ultimate_auto_ping_testing);
            autoChip.setEnabled(false);
        }
        LuarNetworkProfiles.measureAndApplyAutoPreset(this, target,
                new LuarNetworkProfiles.AutoPingCallback() {
                    @Override
                    public void onComplete(LuarNetworkProfiles.AutoPingResult result) {
                        autoPingBusy = false;
                        TextView chip = findViewById(R.id.ultimatePresetAutoPing);
                        if (chip != null) {
                            chip.setText(R.string.ultimate_preset_auto_ping_chip);
                            chip.setEnabled(true);
                        }
                        updateQuickPresetChips();
                        updateHeroCard();
                        if (!result.reachable || result.applyResult == null) {
                            Toast.makeText(PcView.this,
                                    getString(R.string.ultimate_auto_ping_unreachable, result.hostName),
                                    Toast.LENGTH_SHORT).show();
                            return;
                        }
                        LuarQuickPresets.Preset preset = result.applyResult.preset;
                        String label = getPresetDisplayName(preset.id);
                        int mbps = preset.bitrateKbps / 1000;
                        String resShort = preset.resolution.equals(PreferenceConfiguration.RES_4K)
                                ? "4K"
                                : (preset.resolution.equals(PreferenceConfiguration.RES_1080P) ? "1080p" : "720p");
                        Toast.makeText(PcView.this,
                                getString(R.string.ultimate_auto_ping_result,
                                        result.medianMs, result.jitterMs, label, resShort, preset.fps, mbps),
                                Toast.LENGTH_LONG).show();
                    }
                });
    }

    private void applyQuickPreset(String presetId) {
        LuarQuickPresets.ApplyResult result = LuarQuickPresets.applyPreset(this, presetId);
        if (result == null) {
            return;
        }
        LuarNetworkProfiles.recordManualPresetForCurrentZone(this, presetId);
        updateQuickPresetChips();
        updateHeroCard();
        String label = getPresetDisplayName(result.preset.id);
        int mbps = result.preset.bitrateKbps / 1000;
        String resShort = result.preset.resolution.equals(PreferenceConfiguration.RES_4K)
                ? "4K"
                : (result.preset.resolution.equals(PreferenceConfiguration.RES_1080P) ? "1080p" : "720p");
        String msg = result.hdrDowngradedToSdr
                ? getString(R.string.ultimate_preset_applied_sdr_fallback, label, resShort, result.preset.fps, mbps)
                : getString(R.string.ultimate_preset_applied, label, resShort, result.preset.fps, mbps);
        Toast.makeText(this, msg, Toast.LENGTH_SHORT).show();
    }

    private String getPresetDisplayName(String presetId) {
        if (LuarQuickPresets.ID_MOBILE.equals(presetId)) {
            return getString(R.string.ultimate_preset_mobile_name);
        }
        if (LuarQuickPresets.ID_PORTABLE.equals(presetId)) {
            return getString(R.string.ultimate_preset_portable_name);
        }
        if (LuarQuickPresets.ID_TV4K.equals(presetId)) {
            return getString(R.string.ultimate_preset_tv4k_name);
        }
        if (LuarQuickPresets.ID_COMPETITIVE.equals(presetId)) {
            return getString(R.string.ultimate_preset_competitive_name);
        }
        return presetId;
    }

    private android.graphics.drawable.Drawable createThemePill(int fillColor, int strokeColor) {
        LuarTheme.Palette p = LuarTheme.current(this);
        int focusColor = p.isLight ? 0xFF160D0B : 0xFFFBF5EE;
        return LuarTheme.createFocusablePill(fillColor, strokeColor, focusColor,
                dpToPx(20), Math.max(1, dpToPx(1)), Math.max(2, dpToPx(3)));
    }

    private void updateQuickPresetChips() {
        LuarTheme.Palette p = LuarTheme.current(this);
        TextView autoChip = findViewById(R.id.ultimatePresetAutoPing);
        if (autoChip != null) {
            autoChip.setBackground(createThemePill(Color.TRANSPARENT, p.accent));
            autoChip.setTextColor(p.accent);
        }
        String activeId = LuarQuickPresets.getActivePresetId(this);
        int[] ids = new int[] {
                R.id.ultimatePresetMobile,
                R.id.ultimatePresetPortable,
                R.id.ultimatePresetTv4k,
                R.id.ultimatePresetCompetitive
        };
        String[] presetIds = new String[] {
                LuarQuickPresets.ID_MOBILE,
                LuarQuickPresets.ID_PORTABLE,
                LuarQuickPresets.ID_TV4K,
                LuarQuickPresets.ID_COMPETITIVE
        };
        for (int i = 0; i < ids.length; i++) {
            TextView chip = findViewById(ids[i]);
            if (chip == null) {
                continue;
            }
            boolean active = presetIds[i].equals(activeId);
            if (active) {
                chip.setBackground(createThemePill(p.accent, p.accent));
                chip.setTextColor(p.accentFg);
            } else {
                chip.setBackground(createThemePill(Color.TRANSPARENT, p.borderStrong));
                chip.setTextColor(p.fgMuted);
            }
        }
    }

    private void updateControllerPromptPill() {
        TextView pill = findViewById(R.id.ultimatePromptPill);
        if (pill == null) {
            return;
        }
        LuarTheme.Palette p = LuarTheme.current(this);
        String effectiveStyle = LuarControllerPrompts.getEffectiveStyle(this);
        pill.setText(LuarControllerPrompts.formatPillLabel(this, effectiveStyle));
        boolean isGamepad = !LuarControllerPrompts.STYLE_TOUCH.equals(effectiveStyle);
        if (isGamepad) {
            pill.setBackground(createThemePill(Color.TRANSPARENT, p.accent));
            pill.setTextColor(p.accent);
        } else {
            pill.setBackground(createThemePill(Color.TRANSPARENT, p.borderStrong));
            pill.setTextColor(p.fgMuted);
        }
    }

    private void applyActiveTheme() {
        LuarTheme.Palette p = LuarTheme.current(this);
        LuarTheme.applyWindowChrome(this, p);

        View topBar = findViewById(R.id.ultimateTopBar);
        if (topBar != null) {
            topBar.setBackground(LuarTheme.createTopBarBackground(p));
        }
        TextView brandTitle = findViewById(R.id.ultimateTopBrandTitle);
        if (brandTitle != null) {
            brandTitle.setTextColor(p.fg);
        }
        View topBarDivider = findViewById(R.id.ultimateTopBarDivider);
        if (topBarDivider != null) {
            topBarDivider.setBackgroundColor(p.border);
        }
        View themeButton = findViewById(R.id.ultimateThemeButton);
        if (themeButton != null) {
            themeButton.setBackground(LuarTheme.createSplitSwatchDrawable(
                    p.bg, p.accent, true, p.fg, dpToPx(2)));
        }
        ImageButton helpButton = findViewById(R.id.helpButton);
        if (helpButton != null) {
            helpButton.setColorFilter(p.fgMuted);
        }

        // Landscape & TV Box centered Vodka Pill Nav
        View topPillNav = findViewById(R.id.ultimateTopPillNav);
        if (topPillNav != null) {
            topPillNav.setBackground(LuarTheme.createPillContainer(p, dpToPx(22), dpToPx(1)));
            int focusRing = p.isLight ? 0xFF160D0B : 0xFFFBF5EE;
            View navHome = findViewById(R.id.ultimateNavHome);
            if (navHome instanceof TextView) {
                navHome.setBackground(LuarTheme.createFocusablePill(
                        p.ctaLight, p.ctaLight, p.accent, dpToPx(18), dpToPx(1), dpToPx(3)));
                ((TextView) navHome).setTextColor(p.ctaLightFg);
            }
            int[] idleNavIds = new int[] {
                    R.id.ultimateNavGames,
                    R.id.ultimateNavSettings,
                    R.id.ultimateNavAdd
            };
            for (int navId : idleNavIds) {
                View navItem = findViewById(navId);
                if (navItem instanceof TextView) {
                    navItem.setBackground(LuarTheme.createFocusablePill(
                            Color.TRANSPARENT, Color.TRANSPARENT, focusRing, dpToPx(18), dpToPx(1), dpToPx(3)));
                    ((TextView) navItem).setTextColor(p.fgMuted);
                }
            }
        }

        View scroll = findViewById(R.id.ultimateHomeScroll);
        if (scroll != null) {
            scroll.setBackgroundColor(p.bg);
            LuarTheme.applyTextContrast(scroll, p,
                    R.id.ultimateJoinInviteButton,
                    R.id.ultimateRefreshGamesButton,
                    R.id.ultimatePromptPill,
                    R.id.ultimatePresetAutoPing,
                    R.id.ultimatePresetMobile,
                    R.id.ultimatePresetPortable,
                    R.id.ultimatePresetTv4k,
                    R.id.ultimatePresetCompetitive,
                    R.id.ultimateHeroBadge,
                    R.id.ultimateHeroTitle,
                    R.id.ultimateHeroSpecText,
                    R.id.ultimateHeroPlayButton,
                    R.id.ultimateHeroScanQrButton,
                    R.id.ultimateHeroInviteButton,
                    R.id.ultimateStatGraphics,
                    R.id.ultimateStatRes,
                    R.id.ultimateStatBitrate,
                    R.id.ultimateStatInput);
        }

        View telemetryDivider = findViewById(R.id.ultimateTelemetryDivider);
        if (telemetryDivider != null) {
            telemetryDivider.setBackgroundColor(p.border);
        }
        View bottomNavDivider = findViewById(R.id.ultimateBottomNavDivider);
        if (bottomNavDivider != null) {
            bottomNavDivider.setBackgroundColor(p.border);
        }
        View bottomNav = findViewById(R.id.ultimateBottomNav);
        if (bottomNav != null) {
            bottomNav.setBackgroundColor(p.bgElevated);
            if (topPillNav == null) {
                LuarTheme.applyTextContrast(bottomNav, p,
                        R.id.ultimateNavHomeLabel);
                View homePill = findViewById(R.id.ultimateNavHomePill);
                if (homePill != null) {
                    int focusRing = p.isLight ? 0xFF160D0B : 0xFFFBF5EE;
                    homePill.setBackground(LuarTheme.createFocusablePill(
                            p.accent, p.accent, focusRing, dpToPx(14), dpToPx(1), dpToPx(3)));
                }
                ImageView homeIcon = findViewById(R.id.ultimateNavHomeIcon);
                if (homeIcon != null) {
                    homeIcon.setColorFilter(p.accentFg);
                }
                TextView homeLabel = findViewById(R.id.ultimateNavHomeLabel);
                if (homeLabel != null) {
                    homeLabel.setTextColor(p.accent);
                }
            }
        }

        TextView footerVersionPill = findViewById(R.id.ultimateFooterVersionPill);
        if (footerVersionPill != null) {
            footerVersionPill.setBackground(LuarTheme.createFocusablePill(
                    p.accent, p.accent, p.fg, dpToPx(16), dpToPx(1), dpToPx(2)));
            footerVersionPill.setTextColor(p.accentFg);
        }
        TextView footerPlayBtn = findViewById(R.id.ultimateFooterPlayButton);
        if (footerPlayBtn != null) {
            footerPlayBtn.setBackground(LuarTheme.createFocusablePill(
                    p.accent, p.accent, p.fg, dpToPx(18), dpToPx(1), dpToPx(2)));
            footerPlayBtn.setTextColor(p.accentFg);
        }

        View inviteBtn = findViewById(R.id.ultimateJoinInviteButton);
        if (inviteBtn instanceof TextView) {
            ((TextView) inviteBtn).setTextColor(p.accent);
        }
        View refreshBtn = findViewById(R.id.ultimateRefreshGamesButton);
        if (refreshBtn instanceof TextView) {
            ((TextView) refreshBtn).setTextColor(p.accent);
        }
        updateQuickPresetChips();
        updateControllerPromptPill();
        updateHeroCard();
        if (pcGridAdapter != null) {
            pcGridAdapter.notifyDataSetChanged();
        }
        if (LuarTheme.isTelevision(this) && getCurrentFocus() == null) {
            View firstFocus = findViewById(R.id.ultimateHeroPlayButton);
            if (firstFocus != null && firstFocus.getVisibility() == View.VISIBLE) {
                firstFocus.requestFocus();
            }
        }
    }

    @Override
    protected void onResume() {
        super.onResume();

        if (inputManager == null) {
            inputManager = (InputManager) getSystemService(INPUT_SERVICE);
        }
        if (inputManager != null && !inputListenerRegistered) {
            inputManager.registerInputDeviceListener(inputDeviceListener, new Handler(Looper.getMainLooper()));
            inputListenerRegistered = true;
        }

        LuarNetworkProfiles.ZoneSwitchResult switched =
                LuarNetworkProfiles.syncPresetForCurrentNetwork(this);
        applyActiveTheme();
        if (switched != null && switched.applyResult != null) {
            String presetName = getPresetDisplayName(switched.applyResult.preset.id);
            int msgRes = LuarNetworkProfiles.ZONE_AWAY.equals(switched.zone)
                    ? R.string.ultimate_net_profile_switched_away
                    : R.string.ultimate_net_profile_switched_home;
            Toast.makeText(this, getString(msgRes, presetName), Toast.LENGTH_SHORT).show();
        }
        // Display a decoder crash notification if we've returned after a crash
        UiHelper.showDecoderCrashDialog(this);
        UltimateUpdateHelper.resumePendingInstallIfAllowed(this);

        inForeground = true;
        startComputerUpdates();
        // Coming back from AppView may have refreshed the cache: force reload
        refreshHomeGamesSection(true);
    }

    @Override
    protected void onPause() {
        super.onPause();

        if (inputManager != null && inputListenerRegistered) {
            inputManager.unregisterInputDeviceListener(inputDeviceListener);
            inputListenerRegistered = false;
        }

        inForeground = false;
        stopComputerUpdates(false);
    }

    @Override
    protected void onStop() {
        super.onStop();

        Dialog.closeDialogs();
    }

    @Override
    public void onCreateContextMenu(ContextMenu menu, View v, ContextMenuInfo menuInfo) {
        stopComputerUpdates(false);

        // Call superclass
        super.onCreateContextMenu(menu, v, menuInfo);
                
        AdapterContextMenuInfo info = (AdapterContextMenuInfo) menuInfo;
        ComputerObject computer = (ComputerObject) pcGridAdapter.getItem(info.position);

        // Add a header with PC status details
        menu.clearHeader();
        String headerTitle = computer.details.name + " - ";
        switch (computer.details.state)
        {
            case ONLINE:
                headerTitle += getResources().getString(R.string.pcview_menu_header_online);
                break;
            case OFFLINE:
                menu.setHeaderIcon(R.drawable.ic_pc_offline);
                headerTitle += getResources().getString(R.string.pcview_menu_header_offline);
                break;
            case UNKNOWN:
                headerTitle += getResources().getString(R.string.pcview_menu_header_unknown);
                break;
        }

        menu.setHeaderTitle(headerTitle);

        // Inflate the context menu
        if (computer.details.state == ComputerDetails.State.OFFLINE ||
            computer.details.state == ComputerDetails.State.UNKNOWN) {
            menu.add(Menu.NONE, WOL_ID, 1, getResources().getString(R.string.pcview_menu_send_wol));
            menu.add(Menu.NONE, GAMESTREAM_EOL_ID, 2, getResources().getString(R.string.pcview_menu_eol));
        }
        else if (computer.details.pairState != PairState.PAIRED) {
            menu.add(Menu.NONE, PAIR_ID, 1, getResources().getString(R.string.pcview_menu_pair_pc));
            if (computer.details.nvidiaServer) {
                menu.add(Menu.NONE, GAMESTREAM_EOL_ID, 2, getResources().getString(R.string.pcview_menu_eol));
            }
        }
        else {
            if (computer.details.runningGameId != 0) {
                menu.add(Menu.NONE, RESUME_ID, 1, getResources().getString(R.string.applist_menu_resume));
                menu.add(Menu.NONE, QUIT_ID, 2, getResources().getString(R.string.applist_menu_quit));
            }

            if (computer.details.nvidiaServer) {
                menu.add(Menu.NONE, GAMESTREAM_EOL_ID, 3, getResources().getString(R.string.pcview_menu_eol));
            }

            menu.add(Menu.NONE, FULL_APP_LIST_ID, 4, getResources().getString(R.string.pcview_menu_app_list));
            menu.add(Menu.NONE, REFRESH_GAMES_ID, 5, getResources().getString(R.string.ultimate_sync_pc_data));
        }

        menu.add(Menu.NONE, TEST_NETWORK_ID, 6, getResources().getString(R.string.pcview_menu_test_network));
        menu.add(Menu.NONE, DELETE_ID, 7, getResources().getString(R.string.pcview_menu_delete_pc));
        menu.add(Menu.NONE, VIEW_DETAILS_ID, 8,  getResources().getString(R.string.pcview_menu_details));
    }

    @Override
    public void onContextMenuClosed(Menu menu) {
        // For some reason, this gets called again _after_ onPause() is called on this activity.
        // startComputerUpdates() manages this and won't actual start polling until the activity
        // returns to the foreground.
        startComputerUpdates();
    }

    private void doPair(final ComputerDetails computer) {
        if (computer.state == ComputerDetails.State.OFFLINE || computer.activeAddress == null) {
            Toast.makeText(PcView.this, getResources().getString(R.string.pair_pc_offline), Toast.LENGTH_SHORT).show();
            return;
        }
        if (managerBinder == null) {
            Toast.makeText(PcView.this, getResources().getString(R.string.error_manager_not_running), Toast.LENGTH_LONG).show();
            return;
        }

        Toast.makeText(PcView.this, getResources().getString(R.string.pairing), Toast.LENGTH_SHORT).show();
        new Thread(new Runnable() {
            @Override
            public void run() {
                NvHTTP httpConn;
                String message;
                boolean success = false;
                try {
                    // Stop updates and wait while pairing
                    stopComputerUpdates(true);

                    httpConn = new NvHTTP(ServerHelper.getCurrentAddressFromComputer(computer),
                            computer.httpsPort, managerBinder.getUniqueId(), computer.serverCert,
                            PlatformBinding.getCryptoProvider(PcView.this));
                    if (httpConn.getPairState() == PairState.PAIRED) {
                        // Don't display any toast, but open the app list
                        message = null;
                        success = true;
                    }
                    else {
                        final String pinStr = PairingManager.generatePinString();

                        // Spin the dialog off in a thread because it blocks
                        Dialog.displayDialog(PcView.this, getResources().getString(R.string.pair_pairing_title),
                                getResources().getString(R.string.pair_pairing_msg)+" "+pinStr+"\n\n"+
                                getResources().getString(R.string.pair_pairing_help), false);

                        PairingManager pm = httpConn.getPairingManager();

                        PairState pairState = pm.pair(httpConn.getServerInfo(true), pinStr);
                        if (pairState == PairState.PIN_WRONG) {
                            message = getResources().getString(R.string.pair_incorrect_pin);
                        }
                        else if (pairState == PairState.FAILED) {
                            if (computer.runningGameId != 0) {
                                message = getResources().getString(R.string.pair_pc_ingame);
                            }
                            else {
                                message = getResources().getString(R.string.pair_fail);
                            }
                        }
                        else if (pairState == PairState.ALREADY_IN_PROGRESS) {
                            message = getResources().getString(R.string.pair_already_in_progress);
                        }
                        else if (pairState == PairState.PAIRED) {
                            // Just navigate to the app view without displaying a toast
                            message = null;
                            success = true;

                            // Pin this certificate for later HTTPS use
                            managerBinder.getComputer(computer.uuid).serverCert = pm.getPairedCert();

                            // Invalidate reachability information after pairing to force
                            // a refresh before reading pair state again
                            managerBinder.invalidateStateForComputer(computer.uuid);
                        }
                        else {
                            // Should be no other values
                            message = null;
                        }
                    }
                } catch (UnknownHostException e) {
                    message = getResources().getString(R.string.error_unknown_host);
                } catch (FileNotFoundException e) {
                    message = getResources().getString(R.string.error_404);
                } catch (XmlPullParserException | IOException e) {
                    e.printStackTrace();
                    message = e.getMessage();
                }

                Dialog.closeDialogs();

                final String toastMessage = message;
                final boolean toastSuccess = success;
                runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        if (toastMessage != null) {
                            Toast.makeText(PcView.this, toastMessage, Toast.LENGTH_LONG).show();
                        }

                        if (toastSuccess) {
                            // Open the app list after a successful pairing attempt
                            doAppList(computer, true, false);
                        }
                        else {
                            // Start polling again if we're still in the foreground
                            startComputerUpdates();
                        }
                    }
                });
            }
        }).start();
    }

    private void doWakeOnLan(final ComputerDetails computer) {
        if (computer.state == ComputerDetails.State.ONLINE) {
            Toast.makeText(PcView.this, getResources().getString(R.string.wol_pc_online), Toast.LENGTH_SHORT).show();
            return;
        }

        if (computer.macAddress == null) {
            Toast.makeText(PcView.this, getResources().getString(R.string.wol_no_mac), Toast.LENGTH_SHORT).show();
            return;
        }

        new Thread(new Runnable() {
            @Override
            public void run() {
                String message;
                try {
                    WakeOnLanSender.sendWolPacket(computer);
                    message = getResources().getString(R.string.wol_waking_msg);
                } catch (IOException e) {
                    message = getResources().getString(R.string.wol_fail);
                }

                final String toastMessage = message;
                runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        Toast.makeText(PcView.this, toastMessage, Toast.LENGTH_LONG).show();
                    }
                });
            }
        }).start();
    }

    private void doUnpair(final ComputerDetails computer) {
        if (computer.state == ComputerDetails.State.OFFLINE || computer.activeAddress == null) {
            Toast.makeText(PcView.this, getResources().getString(R.string.error_pc_offline), Toast.LENGTH_SHORT).show();
            return;
        }
        if (managerBinder == null) {
            Toast.makeText(PcView.this, getResources().getString(R.string.error_manager_not_running), Toast.LENGTH_LONG).show();
            return;
        }

        Toast.makeText(PcView.this, getResources().getString(R.string.unpairing), Toast.LENGTH_SHORT).show();
        new Thread(new Runnable() {
            @Override
            public void run() {
                NvHTTP httpConn;
                String message;
                try {
                    httpConn = new NvHTTP(ServerHelper.getCurrentAddressFromComputer(computer),
                            computer.httpsPort, managerBinder.getUniqueId(), computer.serverCert,
                            PlatformBinding.getCryptoProvider(PcView.this));
                    if (httpConn.getPairState() == PairingManager.PairState.PAIRED) {
                        httpConn.unpair();
                        if (httpConn.getPairState() == PairingManager.PairState.NOT_PAIRED) {
                            message = getResources().getString(R.string.unpair_success);
                        }
                        else {
                            message = getResources().getString(R.string.unpair_fail);
                        }
                    }
                    else {
                        message = getResources().getString(R.string.unpair_error);
                    }
                } catch (UnknownHostException e) {
                    message = getResources().getString(R.string.error_unknown_host);
                } catch (FileNotFoundException e) {
                    message = getResources().getString(R.string.error_404);
                } catch (XmlPullParserException | IOException e) {
                    message = e.getMessage();
                    e.printStackTrace();
                }

                final String toastMessage = message;
                runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        Toast.makeText(PcView.this, toastMessage, Toast.LENGTH_LONG).show();
                    }
                });
            }
        }).start();
    }

    // Edge-to-edge (targetSdk 36): pad the bottom nav by the system
    // navigation-bar inset so it sits above the gesture pill / 3-button bar
    // instead of underneath it (ultimate.9).
    private void applyBottomNavInsets() {
        final View bottomNav = findViewById(R.id.ultimateBottomNav);
        if (bottomNav == null) {
            return;
        }
        bottomNav.setOnApplyWindowInsetsListener(new View.OnApplyWindowInsetsListener() {
            @Override
            public WindowInsets onApplyWindowInsets(View v, WindowInsets insets) {
                int bottomInset = (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R)
                        ? insets.getInsets(WindowInsets.Type.systemBars()).bottom
                        : insets.getSystemWindowInsetBottom();
                v.setPadding(v.getPaddingLeft(), v.getPaddingTop(), v.getPaddingRight(), bottomInset);
                return insets;
            }
        });
        bottomNav.requestApplyInsets();
    }

    private void doAppList(ComputerDetails computer, boolean newlyPaired, boolean showHiddenGames) {
        if (computer.state == ComputerDetails.State.OFFLINE) {
            Toast.makeText(PcView.this, getResources().getString(R.string.error_pc_offline), Toast.LENGTH_SHORT).show();
            return;
        }
        if (managerBinder == null) {
            Toast.makeText(PcView.this, getResources().getString(R.string.error_manager_not_running), Toast.LENGTH_LONG).show();
            return;
        }

        Intent i = new Intent(this, AppView.class);
        i.putExtra(AppView.NAME_EXTRA, computer.name);
        i.putExtra(AppView.UUID_EXTRA, computer.uuid);
        i.putExtra(AppView.NEW_PAIR_EXTRA, newlyPaired);
        i.putExtra(AppView.SHOW_HIDDEN_APPS_EXTRA, showHiddenGames);
        startActivity(i);
    }

    @Override
    public boolean onContextItemSelected(MenuItem item) {
        AdapterContextMenuInfo info = (AdapterContextMenuInfo) item.getMenuInfo();
        final ComputerObject computer = (ComputerObject) pcGridAdapter.getItem(info.position);
        switch (item.getItemId()) {
            case PAIR_ID:
                doPair(computer.details);
                return true;

            case UNPAIR_ID:
                doUnpair(computer.details);
                return true;

            case WOL_ID:
                doWakeOnLan(computer.details);
                return true;

            case DELETE_ID:
                if (ActivityManager.isUserAMonkey()) {
                    LimeLog.info("Ignoring delete PC request from monkey");
                    return true;
                }
                UiHelper.displayDeletePcConfirmationDialog(this, computer.details, new Runnable() {
                    @Override
                    public void run() {
                        if (managerBinder == null) {
                            Toast.makeText(PcView.this, getResources().getString(R.string.error_manager_not_running), Toast.LENGTH_LONG).show();
                            return;
                        }
                        removeComputer(computer.details);
                    }
                }, null);
                return true;

            case FULL_APP_LIST_ID:
                doAppList(computer.details, false, true);
                return true;

            case REFRESH_GAMES_ID:
                selectedHomePcUuid = computer.details.uuid;
                forceSyncHomePc(computer.details);
                return true;

            case RESUME_ID:
                if (managerBinder == null) {
                    Toast.makeText(PcView.this, getResources().getString(R.string.error_manager_not_running), Toast.LENGTH_LONG).show();
                    return true;
                }

                ServerHelper.doStart(this, new NvApp("app", computer.details.runningGameId, false), computer.details, managerBinder);
                return true;

            case QUIT_ID:
                if (managerBinder == null) {
                    Toast.makeText(PcView.this, getResources().getString(R.string.error_manager_not_running), Toast.LENGTH_LONG).show();
                    return true;
                }

                // Display a confirmation dialog first
                UiHelper.displayQuitConfirmationDialog(this, new Runnable() {
                    @Override
                    public void run() {
                        ServerHelper.doQuit(PcView.this, computer.details,
                                new NvApp("app", 0, false), managerBinder, null);
                    }
                }, null);
                return true;

            case VIEW_DETAILS_ID:
                Dialog.displayDialog(PcView.this, getResources().getString(R.string.title_details), computer.details.toString(), false);
                return true;

            case TEST_NETWORK_ID:
                ServerHelper.doNetworkTest(PcView.this);
                return true;

            case GAMESTREAM_EOL_ID:
                HelpLauncher.launchGameStreamEolFaq(PcView.this);
                return true;

            default:
                return super.onContextItemSelected(item);
        }
    }
    
    private void removeComputer(ComputerDetails details) {
        managerBinder.removeComputer(details);

        new DiskAssetLoader(this).deleteAssetsForComputer(details.uuid);

        // Delete hidden games preference value
        getSharedPreferences(AppView.HIDDEN_APPS_PREF_FILENAME, MODE_PRIVATE)
                .edit()
                .remove(details.uuid)
                .apply();

        for (int i = 0; i < pcGridAdapter.getCount(); i++) {
            ComputerObject computer = (ComputerObject) pcGridAdapter.getItem(i);

            if (details.equals(computer.details)) {
                // Disable or delete shortcuts referencing this PC
                shortcutHelper.disableComputerShortcut(details,
                        getResources().getString(R.string.scut_deleted_pc));

                pcGridAdapter.removeComputer(computer);
                pcGridAdapter.notifyDataSetChanged();

                if (pcGridAdapter.getCount() == 0) {
                    // Show the "Discovery in progress" view
                    noPcFoundLayout.setVisibility(View.VISIBLE);
                }

                break;
            }
        }
    }
    
    private void updateComputer(ComputerDetails details) {
        ComputerObject existingEntry = null;

        for (int i = 0; i < pcGridAdapter.getCount(); i++) {
            ComputerObject computer = (ComputerObject) pcGridAdapter.getItem(i);

            // Check if this is the same computer
            if (details.uuid.equals(computer.details.uuid)) {
                existingEntry = computer;
                break;
            }
        }

        if (existingEntry != null) {
            // Replace the information in the existing entry
            existingEntry.details = details;
        }
        else {
            // Add a new entry
            pcGridAdapter.addComputer(new ComputerObject(details));

            // Remove the "Discovery in progress" view
            noPcFoundLayout.setVisibility(View.INVISIBLE);
        }

        // Notify the view that the data has changed
        pcGridAdapter.notifyDataSetChanged();
    }

    @Override
    public int getAdapterFragmentLayoutId() {
        return R.layout.pc_grid_view;
    }

    @Override
    public void receiveAbsListView(AbsListView listView) {
        listView.setAdapter(pcGridAdapter);
        listView.setOnItemClickListener(new OnItemClickListener() {
            @Override
            public void onItemClick(AdapterView<?> arg0, View arg1, int pos,
                                    long id) {
                ComputerObject computer = (ComputerObject) pcGridAdapter.getItem(pos);
                if (computer.details.state == ComputerDetails.State.UNKNOWN ||
                    computer.details.state == ComputerDetails.State.OFFLINE) {
                    // Open the context menu if a PC is offline or refreshing
                    openContextMenu(arg1);
                } else if (computer.details.pairState != PairState.PAIRED) {
                    // Pair an unpaired machine by default
                    doPair(computer.details);
                } else {
                    doAppList(computer.details, false, false);
                }
            }
        });
        UiHelper.applyStatusBarPadding(listView);
        registerForContextMenu(listView);
    }

    public static class ComputerObject {
        public ComputerDetails details;

        public ComputerObject(ComputerDetails details) {
            if (details == null) {
                throw new IllegalArgumentException("details must not be null");
            }
            this.details = details;
        }

        @Override
        public String toString() {
            return details.name;
        }
    }
}
