package com.limelight.utils;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.DialogInterface;
import android.content.pm.PackageManager;
import android.os.Build;
import android.text.InputType;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

import com.limelight.LimeLog;
import com.limelight.R;
import com.limelight.binding.PlatformBinding;
import com.limelight.computers.ComputerManagerService;
import com.limelight.nvstream.http.ComputerDetails;
import com.limelight.nvstream.http.NvHTTP;
import com.limelight.nvstream.http.PairingManager;
import com.limelight.nvstream.http.PairingManager.PairState;

import java.io.IOException;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicReference;

/**
 * Parsec-style 1-click pairing client for Android (zero AndroidX).
 * Connects to the temporary invite listener started by Luar Play Desktop.
 */
public final class LuarInviteHelper {
    private static final int PROBE_TIMEOUT_MS = 2500;
    private static final int PAIR_REQUEST_DELAY_MS = 400;
    private static final int PAIR_REQUEST_CONNECT_TIMEOUT_MS = 4000;
    private static final int PAIR_REQUEST_READ_TIMEOUT_MS = 5000;

    public interface InviteSubmitCallback {
        void onSubmit(String inviteCode);
    }

    public interface Listener {
        void onBeforeNetworkWork();
        void onPairedSuccess(ComputerDetails computer, boolean newlyPaired);
        void onFinishedOrFailed();
    }

    private LuarInviteHelper() {
    }

    public static void showJoinInviteDialog(final Activity activity, String prefill,
                                            final InviteSubmitCallback onSubmit) {
        showJoinInviteDialog(activity, prefill, onSubmit, null);
    }

    public static void showJoinInviteDialog(final Activity activity, String prefill,
                                            final InviteSubmitCallback onSubmit,
                                            final Runnable onScanQr) {
        if (activity == null || activity.isFinishing()) {
            return;
        }

        String initial = prefill == null ? "" : prefill.trim();
        if (initial.isEmpty()) {
            ClipboardManager cm = (ClipboardManager) activity.getSystemService(Context.CLIPBOARD_SERVICE);
            if (cm != null && cm.hasPrimaryClip()) {
                ClipData clip = cm.getPrimaryClip();
                if (clip != null && clip.getItemCount() > 0) {
                    CharSequence text = clip.getItemAt(0).coerceToText(activity);
                    if (text != null && LuarInviteParser.isInviteUri(text.toString())) {
                        initial = text.toString().trim();
                    }
                }
            }
        }

        int pad = (int) (16 * activity.getResources().getDisplayMetrics().density);
        LinearLayout container = new LinearLayout(activity);
        container.setOrientation(LinearLayout.VERTICAL);
        container.setPadding(pad, pad / 2, pad, 0);

        TextView desc = new TextView(activity);
        desc.setText(R.string.ultimate_invite_dialog_message);
        desc.setTextSize(14);
        container.addView(desc);

        final EditText input = new EditText(activity);
        input.setHint("luar://pair?lan=...&port=47995&token=...");
        input.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        input.setSingleLine(false);
        input.setMaxLines(4);
        if (!initial.isEmpty()) {
            input.setText(initial);
            input.setSelection(initial.length());
        }
        container.addView(input);

        AlertDialog.Builder builder = new AlertDialog.Builder(activity)
                .setTitle(R.string.ultimate_invite_title)
                .setView(container)
                .setPositiveButton(R.string.ultimate_invite_connect_button, new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface dialog, int which) {
                        String code = input.getText() == null ? "" : input.getText().toString().trim();
                        if (code.isEmpty()) {
                            Toast.makeText(activity, R.string.ultimate_invite_invalid, Toast.LENGTH_LONG).show();
                            return;
                        }
                        if (onSubmit != null) {
                            onSubmit.onSubmit(code);
                        }
                    }
                })
                .setNegativeButton(android.R.string.cancel, null);

        boolean hasCamera = activity.getPackageManager() != null
                && activity.getPackageManager().hasSystemFeature(PackageManager.FEATURE_CAMERA_ANY);
        if (onScanQr != null && hasCamera) {
            builder.setNeutralButton(R.string.ultimate_invite_scan_qr, new DialogInterface.OnClickListener() {
                @Override
                public void onClick(DialogInterface dialog, int which) {
                    onScanQr.run();
                }
            });
        }
        builder.show();
    }

    public static void joinInvite(final Activity activity,
                                  final ComputerManagerService.ComputerManagerBinder managerBinder,
                                  final String rawInvite,
                                  final Listener listener) {
        if (activity == null || activity.isFinishing()) {
            if (listener != null) {
                listener.onFinishedOrFailed();
            }
            return;
        }
        if (managerBinder == null) {
            Toast.makeText(activity, R.string.error_manager_not_running, Toast.LENGTH_LONG).show();
            if (listener != null) {
                listener.onFinishedOrFailed();
            }
            return;
        }
        final LuarInviteParser.Invite invite = LuarInviteParser.parse(rawInvite);
        if (!invite.valid) {
            Toast.makeText(activity, R.string.ultimate_invite_invalid, Toast.LENGTH_LONG).show();
            if (listener != null) {
                listener.onFinishedOrFailed();
            }
            return;
        }

        final SpinnerDialog[] spinnerHolder = new SpinnerDialog[1];
        spinnerHolder[0] = SpinnerDialog.displayDialog(
                activity,
                activity.getString(R.string.ultimate_invite_title),
                activity.getString(R.string.ultimate_invite_connecting, invite.hostName),
                false);

        new Thread(new Runnable() {
            @Override
            public void run() {
                String errorMessage = null;
                ComputerDetails pairedComputer = null;
                boolean newlyPaired = false;

                try {
                    if (listener != null) {
                        listener.onBeforeNetworkWork();
                    }

                    String targetHost = probeBestTarget(invite);
                    if (targetHost == null) {
                        errorMessage = activity.getString(R.string.ultimate_invite_unreachable, invite.hostName);
                    } else {
                        ComputerDetails details = new ComputerDetails();
                        details.manualAddress = new ComputerDetails.AddressTuple(targetHost, NvHTTP.DEFAULT_HTTP_PORT);
                        boolean added = managerBinder.addComputerBlocking(details);
                        if (!added || details.activeAddress == null) {
                            errorMessage = activity.getString(R.string.ultimate_invite_host_offline, invite.hostName);
                        } else {
                            ComputerDetails stored = details.uuid != null ? managerBinder.getComputer(details.uuid) : null;
                            final ComputerDetails effective = stored != null ? stored : details;

                            NvHTTP httpConn = new NvHTTP(
                                    ServerHelper.getCurrentAddressFromComputer(effective),
                                    effective.httpsPort,
                                    managerBinder.getUniqueId(),
                                    effective.serverCert,
                                    PlatformBinding.getCryptoProvider(activity));

                            if (httpConn.getPairState() == PairState.PAIRED) {
                                pairedComputer = effective;
                                newlyPaired = false;
                            } else {
                                final String pinStr = PairingManager.generatePinString();
                                final String clientName = LuarInviteParser.sanitizeDeviceName(
                                        Build.MODEL, "Luar Play Android");
                                final AtomicReference<String> requestError = new AtomicReference<>(null);

                                updateSpinner(activity, spinnerHolder,
                                        activity.getString(R.string.ultimate_invite_waiting_accept, invite.hostName));

                                // Start /pair-request slightly after pm.pair() begins so Sunshine expects the PIN.
                                Thread notifyThread = new Thread(new Runnable() {
                                    @Override
                                    public void run() {
                                        try {
                                            Thread.sleep(PAIR_REQUEST_DELAY_MS);
                                        } catch (InterruptedException e) {
                                            return;
                                        }
                                        String err = sendPairRequest(activity, targetHost, invite.port,
                                                invite.token, pinStr, clientName);
                                        if (err != null) {
                                            requestError.set(err);
                                        }
                                    }
                                }, "LuarInvite-PairRequest");
                                notifyThread.start();

                                PairingManager pm = httpConn.getPairingManager();
                                PairState pairState = pm.pair(httpConn.getServerInfo(true), pinStr);

                                try {
                                    notifyThread.join(1000);
                                } catch (InterruptedException ignored) {
                                }

                                if (pairState == PairState.PAIRED) {
                                    ComputerDetails targetStored = managerBinder.getComputer(effective.uuid);
                                    if (targetStored != null) {
                                        targetStored.serverCert = pm.getPairedCert();
                                    }
                                    effective.serverCert = pm.getPairedCert();
                                    managerBinder.invalidateStateForComputer(effective.uuid);
                                    pairedComputer = effective;
                                    newlyPaired = true;
                                } else {
                                    String notifyErr = requestError.get();
                                    if (notifyErr != null) {
                                        errorMessage = notifyErr;
                                    } else if (pairState == PairState.PIN_WRONG) {
                                        errorMessage = activity.getString(R.string.pair_incorrect_pin);
                                    } else if (pairState == PairState.ALREADY_IN_PROGRESS) {
                                        errorMessage = activity.getString(R.string.pair_already_in_progress);
                                    } else if (effective.runningGameId != 0) {
                                        errorMessage = activity.getString(R.string.pair_pc_ingame);
                                    } else {
                                        errorMessage = activity.getString(R.string.pair_fail);
                                    }
                                }
                            }
                        }
                    }
                } catch (Exception e) {
                    LimeLog.warning("Invite join failed: " + e.getMessage());
                    errorMessage = e.getMessage() != null && !e.getMessage().isEmpty()
                            ? e.getMessage()
                            : activity.getString(R.string.pair_fail);
                }

                final String finalError = errorMessage;
                final ComputerDetails finalComputer = pairedComputer;
                final boolean finalNewlyPaired = newlyPaired;

                activity.runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        dismissSpinner(spinnerHolder);
                        if (finalComputer != null) {
                            Toast.makeText(activity, R.string.ultimate_invite_success, Toast.LENGTH_SHORT).show();
                            if (listener != null) {
                                listener.onPairedSuccess(finalComputer, finalNewlyPaired);
                            }
                        } else {
                            if (finalError != null && !activity.isFinishing()) {
                                Dialog.displayDialog(activity,
                                        activity.getString(R.string.ultimate_invite_title),
                                        finalError,
                                        false);
                            }
                            if (listener != null) {
                                listener.onFinishedOrFailed();
                            }
                        }
                    }
                });
            }
        }, "LuarInvite-Join").start();
    }

    private static void updateSpinner(final Activity activity, final SpinnerDialog[] holder, final String msg) {
        activity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (activity.isFinishing()) {
                    return;
                }
                dismissSpinner(holder);
                holder[0] = SpinnerDialog.displayDialog(
                        activity,
                        activity.getString(R.string.ultimate_invite_title),
                        msg,
                        false);
            }
        });
    }

    private static void dismissSpinner(SpinnerDialog[] holder) {
        if (holder != null && holder[0] != null) {
            try {
                holder[0].dismiss();
            } catch (Exception ignored) {
            }
            holder[0] = null;
        }
    }

    private static String probeBestTarget(final LuarInviteParser.Invite invite) {
        List<String> candidates = invite.getCandidateHosts();
        if (candidates.isEmpty()) {
            return null;
        }

        final AtomicReference<String> winner = new AtomicReference<>(null);
        final CountDownLatch latch = new CountDownLatch(candidates.size());

        for (final String candidate : candidates) {
            new Thread(new Runnable() {
                @Override
                public void run() {
                    Socket socket = new Socket();
                    try {
                        socket.connect(new InetSocketAddress(LuarInviteParser.stripBrackets(candidate), invite.port),
                                PROBE_TIMEOUT_MS);
                        winner.compareAndSet(null, LuarInviteParser.stripBrackets(candidate));
                    } catch (IOException ignored) {
                    } finally {
                        try {
                            socket.close();
                        } catch (IOException ignored) {
                        }
                        latch.countDown();
                    }
                }
            }, "LuarInvite-Probe").start();
        }

        try {
            long deadline = System.currentTimeMillis() + PROBE_TIMEOUT_MS + 300;
            while (winner.get() == null && latch.getCount() > 0 && System.currentTimeMillis() < deadline) {
                latch.await(100, TimeUnit.MILLISECONDS);
            }
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }

        return winner.get();
    }

    private static String sendPairRequest(Activity activity, String host, int port,
                                          String token, String pin, String clientName) {
        HttpURLConnection conn = null;
        try {
            URL url = new URL("http", LuarInviteParser.formatHostForUrl(host), port, "/pair-request");
            conn = (HttpURLConnection) url.openConnection();
            conn.setRequestMethod("POST");
            conn.setConnectTimeout(PAIR_REQUEST_CONNECT_TIMEOUT_MS);
            conn.setReadTimeout(PAIR_REQUEST_READ_TIMEOUT_MS);
            conn.setDoOutput(true);
            conn.setRequestProperty("Content-Type", "application/json; charset=UTF-8");
            conn.setRequestProperty("Accept", "application/json");

            byte[] payload = LuarInviteParser.buildPairRequestJson(token, pin, clientName)
                    .getBytes(StandardCharsets.UTF_8);
            conn.setFixedLengthStreamingMode(payload.length);

            OutputStream out = conn.getOutputStream();
            out.write(payload);
            out.flush();
            out.close();

            int status = conn.getResponseCode();
            if (status == HttpURLConnection.HTTP_OK) {
                return null;
            }
            if (status == HttpURLConnection.HTTP_FORBIDDEN) {
                return activity.getString(R.string.ultimate_invite_expired);
            }
            return activity.getString(R.string.ultimate_invite_send_failed);
        } catch (IOException e) {
            LimeLog.warning("Failed to deliver /pair-request: " + e.getMessage());
            return activity.getString(R.string.ultimate_invite_send_failed);
        } finally {
            if (conn != null) {
                conn.disconnect();
            }
        }
    }
}
