/**
 * Created by Karim Mreisi.
 */

package com.limelight.binding.input.virtual_controller;

import android.app.AlertDialog;
import android.content.Context;
import android.content.DialogInterface;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;
import android.preference.PreferenceManager;
import android.util.DisplayMetrics;
import android.view.KeyEvent;
import android.view.View;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;

import com.limelight.LimeLog;
import com.limelight.R;
import com.limelight.binding.input.ControllerHandler;
import com.limelight.nvstream.input.KeyboardPacket;

import java.util.ArrayList;
import java.util.List;

public class VirtualController {
    public static class ControllerInputContext {
        public short inputMap = 0x0000;
        public byte leftTrigger = 0x00;
        public byte rightTrigger = 0x00;
        public short rightStickX = 0x0000;
        public short rightStickY = 0x0000;
        public short leftStickX = 0x0000;
        public short leftStickY = 0x0000;
    }

    public interface QuickMenuHost {
        void onToggleKeyboard();
        boolean isPerfOverlayVisible();
        void onTogglePerfOverlay();
        void onSendKeyShortcut(int androidKeyCode, byte modifiers);
        void onDisconnectStream();
        void onControlsVisibilityChanged(boolean visible);
    }

    public enum ControllerMode {
        Active,
        MoveButtons,
        ResizeButtons
    }

    private static final boolean _PRINT_DEBUG_INFORMATION = false;
    private static final float CONFIG_BUTTON_IDLE_ALPHA = 0.45f;

    private final ControllerHandler controllerHandler;
    private final Context context;
    private final Handler handler;
    private QuickMenuHost quickMenuHost;
    private boolean controlsVisible = true;

    private final Runnable delayedRetransmitRunnable = new Runnable() {
        @Override
        public void run() {
            sendControllerInputContextInternal();
        }
    };

    private FrameLayout frame_layout = null;

    ControllerMode currentMode = ControllerMode.Active;
    ControllerInputContext inputContext = new ControllerInputContext();

    private Button buttonConfigure = null;

    private List<VirtualControllerElement> elements = new ArrayList<>();

    public VirtualController(final ControllerHandler controllerHandler, FrameLayout layout, final Context context) {
        this.controllerHandler = controllerHandler;
        this.frame_layout = layout;
        this.context = context;
        this.handler = new Handler(Looper.getMainLooper());

        buttonConfigure = new Button(context);
        buttonConfigure.setAlpha(CONFIG_BUTTON_IDLE_ALPHA);
        buttonConfigure.setFocusable(false);
        buttonConfigure.setBackgroundResource(R.drawable.ic_settings);
        buttonConfigure.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                if (currentMode == ControllerMode.MoveButtons || currentMode == ControllerMode.ResizeButtons) {
                    currentMode = ControllerMode.Active;
                    buttonConfigure.setAlpha(CONFIG_BUTTON_IDLE_ALPHA);
                    VirtualControllerConfigurationLoader.saveProfile(VirtualController.this, context);
                    Toast.makeText(context, R.string.ultimate_osc_saved, Toast.LENGTH_SHORT).show();
                    buttonConfigure.invalidate();
                    for (VirtualControllerElement element : elements) {
                        element.invalidate();
                    }
                    return;
                }

                showQuickMenu();
            }
        });

    }

    public void setQuickMenuHost(QuickMenuHost host) {
        this.quickMenuHost = host;
    }

    public boolean areControlsVisible() {
        return controlsVisible;
    }

    public void setControlsVisible(boolean visible) {
        this.controlsVisible = visible;
        int visibility = visible ? View.VISIBLE : View.INVISIBLE;
        for (VirtualControllerElement element : elements) {
            element.setVisibility(visibility);
        }
        // Keep buttonConfigure visible so the user can always reopen the Quick Menu
        buttonConfigure.setVisibility(View.VISIBLE);
        if (quickMenuHost != null) {
            quickMenuHost.onControlsVisibilityChanged(visible);
        }
    }

    private void showQuickMenu() {
        final boolean perfVisible = quickMenuHost != null && quickMenuHost.isPerfOverlayVisible();
        String[] items = new String[] {
                context.getString(controlsVisible ? R.string.ultimate_hud_hide_controls : R.string.ultimate_hud_show_controls),
                context.getString(R.string.ultimate_hud_toggle_keyboard),
                context.getString(R.string.ultimate_hud_key_esc),
                context.getString(R.string.ultimate_hud_key_alt_tab),
                context.getString(R.string.ultimate_hud_key_win),
                context.getString(perfVisible ? R.string.ultimate_hud_hide_perf : R.string.ultimate_hud_show_perf),
                context.getString(R.string.ultimate_hud_move_buttons),
                context.getString(R.string.ultimate_hud_resize_buttons),
                context.getString(R.string.ultimate_hud_opacity),
                context.getString(R.string.ultimate_hud_reset_layout),
                context.getString(R.string.ultimate_hud_disconnect)
        };

        new AlertDialog.Builder(context)
                .setTitle(R.string.ultimate_hud_title)
                .setItems(items, new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface dialog, int which) {
                        switch (which) {
                            case 0:
                                setControlsVisible(!controlsVisible);
                                break;
                            case 1:
                                if (quickMenuHost != null) {
                                    quickMenuHost.onToggleKeyboard();
                                }
                                break;
                            case 2:
                                if (quickMenuHost != null) {
                                    quickMenuHost.onSendKeyShortcut(KeyEvent.KEYCODE_ESCAPE, (byte) 0);
                                }
                                break;
                            case 3:
                                if (quickMenuHost != null) {
                                    quickMenuHost.onSendKeyShortcut(KeyEvent.KEYCODE_TAB, KeyboardPacket.MODIFIER_ALT);
                                }
                                break;
                            case 4:
                                if (quickMenuHost != null) {
                                    quickMenuHost.onSendKeyShortcut(KeyEvent.KEYCODE_META_LEFT, (byte) 0);
                                }
                                break;
                            case 5:
                                if (quickMenuHost != null) {
                                    quickMenuHost.onTogglePerfOverlay();
                                }
                                break;
                            case 6:
                                currentMode = ControllerMode.MoveButtons;
                                setControlsVisible(true);
                                buttonConfigure.setAlpha(1.0f);
                                Toast.makeText(context, R.string.ultimate_osc_mode_move, Toast.LENGTH_SHORT).show();
                                for (VirtualControllerElement element : elements) {
                                    element.invalidate();
                                }
                                break;
                            case 7:
                                currentMode = ControllerMode.ResizeButtons;
                                setControlsVisible(true);
                                buttonConfigure.setAlpha(1.0f);
                                Toast.makeText(context, R.string.ultimate_osc_mode_resize, Toast.LENGTH_SHORT).show();
                                for (VirtualControllerElement element : elements) {
                                    element.invalidate();
                                }
                                break;
                            case 8:
                                showOpacityDialog();
                                break;
                            case 9:
                                SharedPreferences oscPrefs = context.getSharedPreferences(
                                        VirtualControllerConfigurationLoader.OSC_PREFERENCE, Context.MODE_PRIVATE);
                                oscPrefs.edit().clear().apply();
                                refreshLayout();
                                setControlsVisible(true);
                                Toast.makeText(context, R.string.ultimate_osc_reset_done, Toast.LENGTH_SHORT).show();
                                break;
                            case 10:
                                if (quickMenuHost != null) {
                                    quickMenuHost.onDisconnectStream();
                                }
                                break;
                        }
                    }
                })
                .setNegativeButton(android.R.string.cancel, null)
                .show();
    }

    private void showOpacityDialog() {
        final SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(context);
        int currentOpacity = prefs.getInt("seekbar_osc_opacity", 90);
        final int minOpacity = 10;

        LinearLayout container = new LinearLayout(context);
        container.setOrientation(LinearLayout.VERTICAL);
        int pad = (int) (20 * context.getResources().getDisplayMetrics().density);
        container.setPadding(pad, pad / 2, pad, pad / 2);

        final TextView label = new TextView(context);
        label.setText(currentOpacity + "%");
        label.setTextSize(20);
        container.addView(label);

        final SeekBar seekBar = new SeekBar(context);
        seekBar.setMax(100 - minOpacity);
        seekBar.setProgress(Math.max(0, Math.min(100 - minOpacity, currentOpacity - minOpacity)));
        seekBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar sb, int progress, boolean fromUser) {
                int opacity = progress + minOpacity;
                label.setText(opacity + "%");
                setOpacity(opacity);
            }

            @Override
            public void onStartTrackingTouch(SeekBar sb) {
            }

            @Override
            public void onStopTrackingTouch(SeekBar sb) {
            }
        });
        container.addView(seekBar);

        new AlertDialog.Builder(context)
                .setTitle(R.string.ultimate_hud_opacity)
                .setView(container)
                .setPositiveButton(android.R.string.ok, new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface dialog, int which) {
                        int opacity = seekBar.getProgress() + minOpacity;
                        prefs.edit().putInt("seekbar_osc_opacity", opacity).apply();
                        setOpacity(opacity);
                    }
                })
                .setNegativeButton(android.R.string.cancel, null)
                .show();
    }

    Handler getHandler() {
        return handler;
    }

    public void hide() {
        for (VirtualControllerElement element : elements) {
            element.setVisibility(View.INVISIBLE);
        }

        buttonConfigure.setVisibility(View.INVISIBLE);
    }

    public void show() {
        int elementVisibility = controlsVisible ? View.VISIBLE : View.INVISIBLE;
        for (VirtualControllerElement element : elements) {
            element.setVisibility(elementVisibility);
        }

        buttonConfigure.setVisibility(View.VISIBLE);
    }

    public void removeElements() {
        for (VirtualControllerElement element : elements) {
            frame_layout.removeView(element);
        }
        elements.clear();

        frame_layout.removeView(buttonConfigure);
    }

    public void setOpacity(int opacity) {
        for (VirtualControllerElement element : elements) {
            element.setOpacity(opacity);
        }
    }


    public void addElement(VirtualControllerElement element, int x, int y, int width, int height) {
        elements.add(element);
        FrameLayout.LayoutParams layoutParams = new FrameLayout.LayoutParams(width, height);
        layoutParams.setMargins(x, y, 0, 0);

        frame_layout.addView(element, layoutParams);
    }

    public List<VirtualControllerElement> getElements() {
        return elements;
    }

    private static final void _DBG(String text) {
        if (_PRINT_DEBUG_INFORMATION) {
            LimeLog.info("VirtualController: " + text);
        }
    }

    public void refreshLayout() {
        removeElements();

        DisplayMetrics screen = context.getResources().getDisplayMetrics();

        int buttonSize = (int)(screen.heightPixels*0.06f);
        FrameLayout.LayoutParams params = new FrameLayout.LayoutParams(buttonSize, buttonSize);
        params.leftMargin = 15;
        params.topMargin = 15;
        frame_layout.addView(buttonConfigure, params);

        // Start with the default layout
        VirtualControllerConfigurationLoader.createDefaultLayout(this, context);

        // Apply user preferences onto the default layout
        VirtualControllerConfigurationLoader.loadFromPreferences(this, context);
    }

    public ControllerMode getControllerMode() {
        return currentMode;
    }

    public ControllerInputContext getControllerInputContext() {
        return inputContext;
    }

    private void sendControllerInputContextInternal() {
        _DBG("INPUT_MAP + " + inputContext.inputMap);
        _DBG("LEFT_TRIGGER " + inputContext.leftTrigger);
        _DBG("RIGHT_TRIGGER " + inputContext.rightTrigger);
        _DBG("LEFT STICK X: " + inputContext.leftStickX + " Y: " + inputContext.leftStickY);
        _DBG("RIGHT STICK X: " + inputContext.rightStickX + " Y: " + inputContext.rightStickY);

        if (controllerHandler != null) {
            controllerHandler.reportOscState(
                    inputContext.inputMap,
                    inputContext.leftStickX,
                    inputContext.leftStickY,
                    inputContext.rightStickX,
                    inputContext.rightStickY,
                    inputContext.leftTrigger,
                    inputContext.rightTrigger
            );
        }
    }

    void sendControllerInputContext() {
        // Cancel retransmissions of prior gamepad inputs
        handler.removeCallbacks(delayedRetransmitRunnable);

        sendControllerInputContextInternal();

        // HACK: GFE sometimes discards gamepad packets when they are received
        // very shortly after another. This can be critical if an axis zeroing packet
        // is lost and causes an analog stick to get stuck. To avoid this, we retransmit
        // the gamepad state a few times unless another input event happens before then.
        handler.postDelayed(delayedRetransmitRunnable, 25);
        handler.postDelayed(delayedRetransmitRunnable, 50);
        handler.postDelayed(delayedRetransmitRunnable, 75);
    }
}
