package com.limelight.utils;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.DialogInterface;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;
import android.widget.Toast;

import com.limelight.BuildConfig;
import com.limelight.R;
import com.limelight.UpdateApkProvider;

import java.io.File;
import java.util.Locale;

/** UI orchestration for checking, downloading, permitting, and installing GitHub APK updates. */
public final class UltimateUpdateHelper {
    private static boolean startupCheckedThisSession = false;
    private static boolean pendingInstallAfterPermission = false;

    private UltimateUpdateHelper() {
    }

    public static void checkForUpdatesOnStartup(final Activity activity) {
        if (activity == null || startupCheckedThisSession) {
            return;
        }
        startupCheckedThisSession = true;
        UltimateUpdateChecker.checkLatestAndroidRelease(BuildConfig.VERSION_NAME,
                new UltimateUpdateChecker.Callback() {
                    @Override
                    public void onResult(final UltimateUpdateChecker.UpdateInfo info) {
                        if (!info.updateAvailable) {
                            return;
                        }
                        activity.runOnUiThread(new Runnable() {
                            @Override
                            public void run() {
                                if (!activity.isFinishing() && !activity.isDestroyed()) {
                                    showUpdateDialog(activity, info);
                                }
                            }
                        });
                    }

                    @Override
                    public void onError(String message) {
                        // Silent on automatic startup check.
                    }
                });
    }

    public static void showUpdateDialog(final Activity activity, final UltimateUpdateChecker.UpdateInfo info) {
        if (activity == null || info == null || activity.isFinishing() || activity.isDestroyed()) {
            return;
        }

        final String message;
        if (!info.apkDownloadUrl.isEmpty() && info.apkSizeBytes > 0) {
            String sizeText = String.format(Locale.getDefault(), "%.1f MB",
                    info.apkSizeBytes / (1024.0 * 1024.0));
            message = activity.getString(R.string.ultimate_update_available_message_size,
                    info.tagName, sizeText);
        } else {
            message = activity.getString(R.string.ultimate_update_available_message, info.tagName);
        }

        AlertDialog.Builder builder = new AlertDialog.Builder(activity)
                .setTitle(R.string.ultimate_update_available_title)
                .setMessage(message);

        if (!info.apkDownloadUrl.isEmpty()) {
            builder.setPositiveButton(R.string.ultimate_update_install_now,
                    new DialogInterface.OnClickListener() {
                        @Override
                        public void onClick(DialogInterface dialog, int which) {
                            startDownloadAndInstall(activity, info);
                        }
                    });
            builder.setNeutralButton(R.string.ultimate_update_download,
                    new DialogInterface.OnClickListener() {
                        @Override
                        public void onClick(DialogInterface dialog, int which) {
                            openInBrowser(activity, info.htmlUrl);
                        }
                    });
            builder.setNegativeButton(R.string.ultimate_update_later, null);
        } else {
            builder.setPositiveButton(R.string.ultimate_update_download,
                    new DialogInterface.OnClickListener() {
                        @Override
                        public void onClick(DialogInterface dialog, int which) {
                            openInBrowser(activity, info.htmlUrl);
                        }
                    });
            builder.setNegativeButton(android.R.string.cancel, null);
        }

        builder.show();
    }

    private static void startDownloadAndInstall(final Activity activity,
                                                final UltimateUpdateChecker.UpdateInfo info) {
        int pad = (int) (20 * activity.getResources().getDisplayMetrics().density);
        LinearLayout layout = new LinearLayout(activity);
        layout.setOrientation(LinearLayout.VERTICAL);
        layout.setPadding(pad, pad / 2, pad, pad / 2);

        final TextView statusText = new TextView(activity);
        statusText.setText(activity.getString(R.string.ultimate_update_downloading_indeterminate, 0.0f));
        layout.addView(statusText);

        final ProgressBar progressBar = new ProgressBar(activity, null,
                android.R.attr.progressBarStyleHorizontal);
        progressBar.setMax(100);
        progressBar.setIndeterminate(info.apkSizeBytes <= 0);
        LinearLayout.LayoutParams pbParams = new LinearLayout.LayoutParams(-1, -2);
        pbParams.topMargin = pad / 2;
        layout.addView(progressBar, pbParams);

        final UltimateUpdateChecker.DownloadHandle[] handleRef = new UltimateUpdateChecker.DownloadHandle[1];

        final AlertDialog dialog = new AlertDialog.Builder(activity)
                .setTitle(R.string.ultimate_update_downloading_title)
                .setView(layout)
                .setCancelable(false)
                .setNegativeButton(android.R.string.cancel, new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which) {
                        if (handleRef[0] != null) {
                            handleRef[0].cancel();
                        }
                    }
                })
                .create();
        dialog.show();

        handleRef[0] = UltimateUpdateChecker.downloadApk(activity, info,
                new UltimateUpdateChecker.DownloadCallback() {
                    @Override
                    public void onProgress(final long downloadedBytes, final long totalBytes) {
                        activity.runOnUiThread(new Runnable() {
                            @Override
                            public void run() {
                                if (!dialog.isShowing()) {
                                    return;
                                }
                                float downloadedMb = downloadedBytes / (1024.0f * 1024.0f);
                                if (totalBytes > 0) {
                                    float totalMb = totalBytes / (1024.0f * 1024.0f);
                                    int percent = (int) Math.min(100L, (downloadedBytes * 100L) / totalBytes);
                                    progressBar.setIndeterminate(false);
                                    progressBar.setProgress(percent);
                                    statusText.setText(activity.getString(
                                            R.string.ultimate_update_downloading_progress,
                                            percent, downloadedMb, totalMb));
                                } else {
                                    progressBar.setIndeterminate(true);
                                    statusText.setText(activity.getString(
                                            R.string.ultimate_update_downloading_indeterminate,
                                            downloadedMb));
                                }
                            }
                        });
                    }

                    @Override
                    public void onCompleted(final File apkFile) {
                        activity.runOnUiThread(new Runnable() {
                            @Override
                            public void run() {
                                if (dialog.isShowing()) {
                                    dialog.dismiss();
                                }
                                if (!activity.isFinishing() && !activity.isDestroyed()) {
                                    launchApkInstaller(activity);
                                }
                            }
                        });
                    }

                    @Override
                    public void onError(final String message) {
                        activity.runOnUiThread(new Runnable() {
                            @Override
                            public void run() {
                                if (dialog.isShowing()) {
                                    dialog.dismiss();
                                }
                                if (!activity.isFinishing() && !activity.isDestroyed()) {
                                    Toast.makeText(activity,
                                            activity.getString(R.string.ultimate_update_download_error, message),
                                            Toast.LENGTH_LONG).show();
                                }
                            }
                        });
                    }
                });
    }

    public static void launchApkInstaller(final Activity activity) {
        if (activity == null || activity.isFinishing() || activity.isDestroyed()) {
            return;
        }
        File apkFile = UpdateApkProvider.getApkFile(activity);
        if (!apkFile.exists()) {
            Toast.makeText(activity,
                    activity.getString(R.string.ultimate_update_download_error, "APK missing"),
                    Toast.LENGTH_SHORT).show();
            return;
        }

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O
                && !activity.getPackageManager().canRequestPackageInstalls()) {
            pendingInstallAfterPermission = true;
            new AlertDialog.Builder(activity)
                    .setTitle(R.string.ultimate_update_permission_title)
                    .setMessage(R.string.ultimate_update_permission_message)
                    .setPositiveButton(R.string.ultimate_update_open_settings,
                            new DialogInterface.OnClickListener() {
                                @Override
                                public void onClick(DialogInterface dialog, int which) {
                                    try {
                                        Intent intent = new Intent(
                                                Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                                                Uri.parse("package:" + activity.getPackageName()));
                                        activity.startActivity(intent);
                                    } catch (Exception e) {
                                        pendingInstallAfterPermission = false;
                                        Toast.makeText(activity,
                                                activity.getString(R.string.ultimate_update_download_error,
                                                        e.getMessage()),
                                                Toast.LENGTH_SHORT).show();
                                    }
                                }
                            })
                    .setNegativeButton(R.string.ultimate_update_later,
                            new DialogInterface.OnClickListener() {
                                @Override
                                public void onClick(DialogInterface dialog, int which) {
                                    pendingInstallAfterPermission = false;
                                }
                            })
                    .show();
            return;
        }

        pendingInstallAfterPermission = false;
        try {
            Intent intent = new Intent(Intent.ACTION_VIEW);
            intent.setDataAndType(UpdateApkProvider.getApkUri(), UpdateApkProvider.APK_MIME_TYPE);
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_GRANT_READ_URI_PERMISSION);
            activity.startActivity(intent);
        } catch (Exception e) {
            Toast.makeText(activity,
                    activity.getString(R.string.ultimate_update_download_error,
                            e.getMessage() == null ? e.getClass().getSimpleName() : e.getMessage()),
                    Toast.LENGTH_LONG).show();
        }
    }

    public static void resumePendingInstallIfAllowed(Activity activity) {
        if (!pendingInstallAfterPermission || activity == null) {
            return;
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O
                && activity.getPackageManager().canRequestPackageInstalls()
                && UpdateApkProvider.getApkFile(activity).exists()) {
            launchApkInstaller(activity);
        }
    }

    private static void openInBrowser(Activity activity, String url) {
        try {
            activity.startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url)));
        } catch (Exception ignored) {
        }
    }
}
