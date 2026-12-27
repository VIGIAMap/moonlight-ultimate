package com.limelight;

import android.app.Activity;
import android.content.Context;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Vibrator;
import android.hardware.input.InputManager;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import com.limelight.utils.UiHelper;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/** Practical network and game-controller checks for Moonlight Ultimate. */
public class UltimateToolsActivity extends Activity implements InputManager.InputDeviceListener {
    private LinearLayout content;
    private TextView networkResult;
    private TextView controllerResult;
    private TextView inputResult;
    private InputManager inputManager;

    private final InputManager.InputDeviceListener inputDeviceListener = this;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setTitle(R.string.ultimate_tools_title);

        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(getResources().getColor(R.color.ultimate_background));
        UiHelper.applyStatusBarPadding(scroll);
        content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        int horizontal = dp(20);
        content.setPadding(horizontal, dp(16), horizontal, dp(28));
        scroll.addView(content);
        scroll.setFocusableInTouchMode(true);
        setContentView(scroll);
        UiHelper.notifyNewRootView(this);
        scroll.requestFocus();

        addHeading(getString(R.string.ultimate_tools_title));

        addHeading(getString(R.string.ultimate_network_check_title));
        addBody(getString(R.string.ultimate_network_check_description));
        networkResult = addBody("");
        addAction(getString(R.string.ultimate_network_refresh), new Runnable() {
            @Override public void run() { refreshNetworkStatus(); }
        });

        addHeading(getString(R.string.ultimate_controller_check_title));
        addBody(getString(R.string.ultimate_controller_check_description));
        controllerResult = addBody("");
        inputResult = addBody(getString(R.string.ultimate_controller_waiting));
        addAction(getString(R.string.ultimate_controller_test_vibration), new Runnable() {
            @Override public void run() {
                Vibrator vibrator = (Vibrator) getSystemService(Context.VIBRATOR_SERVICE);
                if (vibrator != null && vibrator.hasVibrator()) {
                    vibrator.vibrate(180);
                    inputResult.setText(R.string.ultimate_controller_vibration_ok);
                } else {
                    inputResult.setText(R.string.ultimate_controller_vibration_none);
                }
            }
        });
        refreshControllers();
    }

    @Override
    protected void onResume() {
        super.onResume();
        inputManager = (InputManager) getSystemService(Context.INPUT_SERVICE);
        if (inputManager != null) {
            inputManager.registerInputDeviceListener(inputDeviceListener, new Handler());
        }
        refreshNetworkStatus();
        refreshControllers();
    }

    @Override
    protected void onPause() {
        if (inputManager != null) {
            inputManager.unregisterInputDeviceListener(inputDeviceListener);
            inputManager = null;
        }
        super.onPause();
    }

    @Override
    public void onInputDeviceAdded(int deviceId) {
        refreshControllers();
    }

    @Override
    public void onInputDeviceRemoved(int deviceId) {
        refreshControllers();
    }

    @Override
    public void onInputDeviceChanged(int deviceId) {
        refreshControllers();
    }

    private void refreshNetworkStatus() {
        ConnectivityManager manager = (ConnectivityManager) getSystemService(Context.CONNECTIVITY_SERVICE);
        if (manager == null) {
            networkResult.setText(R.string.ultimate_network_unavailable);
            return;
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
            Network network = manager.getActiveNetwork();
            NetworkCapabilities caps = network == null ? null : manager.getNetworkCapabilities(network);
            if (caps == null) {
                networkResult.setText(R.string.ultimate_network_disconnected);
                return;
            }
            String transport;
            if (caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)) {
                transport = getString(R.string.ultimate_network_wifi);
            }
            else if (caps.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET)) {
                transport = getString(R.string.ultimate_network_ethernet);
            }
            else if (caps.hasTransport(NetworkCapabilities.TRANSPORT_CELLULAR)) {
                transport = getString(R.string.ultimate_network_mobile);
            }
            else if (caps.hasTransport(NetworkCapabilities.TRANSPORT_VPN)) {
                transport = getString(R.string.ultimate_network_vpn);
            }
            else {
                transport = getString(R.string.ultimate_network_other);
            }
            boolean internet = caps.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET);
            boolean validated = Build.VERSION.SDK_INT >= Build.VERSION_CODES.M
                    && caps.hasCapability(NetworkCapabilities.NET_CAPABILITY_VALIDATED);
            networkResult.setText(getString(R.string.ultimate_network_result,
                    transport,
                    internet ? getString(R.string.ultimate_status_yes) : getString(R.string.ultimate_status_no),
                    validated ? getString(R.string.ultimate_network_validated)
                            : getString(R.string.ultimate_network_not_validated)));
        }
        else {
            android.net.NetworkInfo info = manager.getActiveNetworkInfo();
            networkResult.setText(info != null && info.isConnected()
                    ? getString(R.string.ultimate_network_connected_legacy, info.getTypeName())
                    : getString(R.string.ultimate_network_disconnected));
        }
    }

    private void refreshControllers() {
        List<String> names = new ArrayList<>();
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice device = InputDevice.getDevice(id);
            if (device == null || device.isVirtual()) continue;
            int sources = device.getSources();
            if ((sources & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                    || (sources & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK) {
                names.add(device.getName());
            }
        }
        if (names.isEmpty()) {
            controllerResult.setText(R.string.ultimate_controller_none);
        }
        else {
            StringBuilder result = new StringBuilder(getString(R.string.ultimate_controller_detected));
            for (String name : names) result.append("\n• ").append(name);
            controllerResult.setText(result.toString());
        }
    }

    @Override
    public boolean onKeyDown(int keyCode, KeyEvent event) {
        if (event.getDevice() != null && isController(event.getDevice())) {
            inputResult.setText(getString(R.string.ultimate_controller_button_down,
                    event.getDevice().getName(), KeyEvent.keyCodeToString(keyCode)));
            return true;
        }
        return super.onKeyDown(keyCode, event);
    }

    @Override
    public boolean onKeyUp(int keyCode, KeyEvent event) {
        if (event.getDevice() != null && isController(event.getDevice())) {
            inputResult.setText(getString(R.string.ultimate_controller_button_up,
                    event.getDevice().getName(), KeyEvent.keyCodeToString(keyCode)));
            return true;
        }
        return super.onKeyUp(keyCode, event);
    }

    @Override
    public boolean onGenericMotionEvent(MotionEvent event) {
        if ((event.getSource() & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
                && event.getAction() == MotionEvent.ACTION_MOVE) {
            StringBuilder values = new StringBuilder();
            appendAxis(values, event, MotionEvent.AXIS_X, "X");
            appendAxis(values, event, MotionEvent.AXIS_Y, "Y");
            appendAxis(values, event, MotionEvent.AXIS_Z, "Z");
            appendAxis(values, event, MotionEvent.AXIS_RZ, "RZ");
            appendAxis(values, event, MotionEvent.AXIS_LTRIGGER, "LT");
            appendAxis(values, event, MotionEvent.AXIS_RTRIGGER, "RT");
            inputResult.setText(getString(R.string.ultimate_controller_axes,
                    event.getDevice() == null ? getString(R.string.ultimate_controller_unknown) : event.getDevice().getName(),
                    values.length() == 0 ? "—" : values.toString()));
            return true;
        }
        return super.onGenericMotionEvent(event);
    }

    private boolean isController(InputDevice device) {
        int sources = device.getSources();
        return (sources & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                || (sources & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
    }

    private void appendAxis(StringBuilder result, MotionEvent event, int axis, String label) {
        float value = event.getAxisValue(axis);
        if (Math.abs(value) > 0.08f) {
            if (result.length() > 0) result.append("   ");
            result.append(label).append(':').append(String.format(Locale.US, "%.2f", value));
        }
    }

    private TextView addHeading(String text) {
        TextView view = new TextView(this);
        view.setText(text);
        view.setTextColor(getResources().getColor(R.color.ultimate_accent));
        view.setTextSize(19);
        view.setTypeface(null, android.graphics.Typeface.BOLD);
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(-1, -2);
        params.topMargin = dp(18);
        params.bottomMargin = dp(6);
        content.addView(view, params);
        return view;
    }

    private TextView addBody(String text) {
        TextView view = new TextView(this);
        view.setText(text);
        view.setTextSize(15);
        view.setTextColor(getResources().getColor(R.color.ultimate_muted));
        view.setPadding(0, dp(6), 0, dp(8));
        content.addView(view, new LinearLayout.LayoutParams(-1, -2));
        return view;
    }

    private void addAction(String text, final Runnable action) {
        TextView button = new TextView(this);
        button.setText(text);
        button.setTextColor(getResources().getColor(R.color.ultimate_accent));
        button.setTextSize(16);
        button.setFocusable(true);
        button.setClickable(true);
        button.setPadding(dp(12), dp(12), dp(12), dp(12));
        button.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View view) { action.run(); }
        });
        content.addView(button, new LinearLayout.LayoutParams(-1, -2));
    }

    private int dp(int value) {
        return (int) (value * getResources().getDisplayMetrics().density + 0.5f);
    }
}
