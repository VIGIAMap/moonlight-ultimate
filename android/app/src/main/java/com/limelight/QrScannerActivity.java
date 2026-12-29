package com.limelight;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.hardware.Camera;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Vibrator;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.widget.TextView;
import android.widget.Toast;

import com.google.zxing.BarcodeFormat;
import com.google.zxing.BinaryBitmap;
import com.google.zxing.DecodeHintType;
import com.google.zxing.MultiFormatReader;
import com.google.zxing.NotFoundException;
import com.google.zxing.PlanarYUVLuminanceSource;
import com.google.zxing.Result;
import com.google.zxing.common.HybridBinarizer;
import com.limelight.utils.LuarInviteParser;
import com.limelight.utils.UiHelper;

import java.io.IOException;
import java.util.Collections;
import java.util.EnumMap;
import java.util.List;
import java.util.Map;

/**
 * Lightweight offline QR code scanner for Luar Play pairing invites
 * ({@code luar://pair?...}). Zero AndroidX, compatible with minSdk 21.
 */
@SuppressWarnings("deprecation")
public class QrScannerActivity extends Activity implements SurfaceHolder.Callback, Camera.PreviewCallback {
    public static final String EXTRA_QR_RESULT = "qr_result";
    private static final int REQUEST_CAMERA_PERMISSION = 4201;
    private static final long DECODE_INTERVAL_MS = 120L;

    private SurfaceView previewSurface;
    private SurfaceHolder surfaceHolder;
    private TextView statusText;
    private TextView torchButton;

    private Camera camera;
    private int cameraId = -1;
    private boolean surfaceReady;
    private boolean torchEnabled;
    private boolean resultDelivered;
    private long lastDecodeTimeMs;
    private int previewWidth;
    private int previewHeight;

    private HandlerThread decodeThread;
    private Handler decodeHandler;
    private MultiFormatReader qrReader;
    private volatile boolean decodingFrame;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        UiHelper.setLocale(this);
        setContentView(R.layout.activity_qr_scanner);

        previewSurface = findViewById(R.id.qrPreviewSurface);
        statusText = findViewById(R.id.qrStatusText);
        torchButton = findViewById(R.id.qrTorchButton);
        View topBar = findViewById(R.id.qrTopBar);
        if (topBar != null) {
            UiHelper.applyStatusBarPadding(topBar);
        }

        View closeButton = findViewById(R.id.qrCloseButton);
        if (closeButton != null) {
            closeButton.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    setResult(RESULT_CANCELED);
                    finish();
                }
            });
        }

        if (torchButton != null) {
            torchButton.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    toggleTorch();
                }
            });
        }

        qrReader = new MultiFormatReader();
        Map<DecodeHintType, Object> hints = new EnumMap<>(DecodeHintType.class);
        hints.put(DecodeHintType.POSSIBLE_FORMATS, Collections.singletonList(BarcodeFormat.QR_CODE));
        hints.put(DecodeHintType.TRY_HARDER, Boolean.TRUE);
        qrReader.setHints(hints);

        surfaceHolder = previewSurface.getHolder();
        surfaceHolder.addCallback(this);
    }

    @Override
    protected void onResume() {
        super.onResume();
        startDecodeThread();

        if (!hasCameraPermission()) {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
                requestPermissions(new String[] { Manifest.permission.CAMERA }, REQUEST_CAMERA_PERMISSION);
            }
            return;
        }
        if (surfaceReady) {
            openCameraAndStartPreview();
        }
    }

    @Override
    protected void onPause() {
        releaseCamera();
        stopDecodeThread();
        super.onPause();
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (requestCode == REQUEST_CAMERA_PERMISSION) {
            if (grantResults != null && grantResults.length > 0 && grantResults[0] == PackageManager.PERMISSION_GRANTED) {
                if (surfaceReady) {
                    openCameraAndStartPreview();
                }
            } else {
                Toast.makeText(this, R.string.ultimate_qr_camera_permission_denied, Toast.LENGTH_LONG).show();
                setResult(RESULT_CANCELED);
                finish();
            }
        }
    }

    private boolean hasCameraPermission() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.M) {
            return true;
        }
        return checkSelfPermission(Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED;
    }

    private void startDecodeThread() {
        if (decodeThread != null) {
            return;
        }
        decodeThread = new HandlerThread("LuarQrDecoder");
        decodeThread.start();
        decodeHandler = new Handler(decodeThread.getLooper());
    }

    private void stopDecodeThread() {
        if (decodeThread != null) {
            decodeThread.quitSafely();
            decodeThread = null;
            decodeHandler = null;
        }
    }

    private int findCameraId() {
        int count = Camera.getNumberOfCameras();
        if (count <= 0) {
            return -1;
        }
        Camera.CameraInfo info = new Camera.CameraInfo();
        for (int i = 0; i < count; i++) {
            Camera.getCameraInfo(i, info);
            if (info.facing == Camera.CameraInfo.CAMERA_FACING_BACK) {
                return i;
            }
        }
        return 0;
    }

    private void openCameraAndStartPreview() {
        if (camera != null || resultDelivered || !hasCameraPermission()) {
            return;
        }
        cameraId = findCameraId();
        if (cameraId < 0) {
            Toast.makeText(this, R.string.ultimate_qr_camera_unavailable, Toast.LENGTH_LONG).show();
            finish();
            return;
        }
        try {
            camera = Camera.open(cameraId);
            Camera.Parameters params = camera.getParameters();
            List<String> focusModes = params.getSupportedFocusModes();
            if (focusModes != null) {
                if (focusModes.contains(Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE)) {
                    params.setFocusMode(Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE);
                } else if (focusModes.contains(Camera.Parameters.FOCUS_MODE_AUTO)) {
                    params.setFocusMode(Camera.Parameters.FOCUS_MODE_AUTO);
                }
            }
            List<Camera.Size> sizes = params.getSupportedPreviewSizes();
            Camera.Size best = choosePreviewSize(sizes, 1280, 720);
            if (best != null) {
                params.setPreviewSize(best.width, best.height);
                previewWidth = best.width;
                previewHeight = best.height;
            } else {
                Camera.Size current = params.getPreviewSize();
                previewWidth = current.width;
                previewHeight = current.height;
            }
            camera.setParameters(params);

            updateCameraDisplayOrientation();

            List<String> flashModes = params.getSupportedFlashModes();
            boolean hasTorch = flashModes != null && flashModes.contains(Camera.Parameters.FLASH_MODE_TORCH);
            if (torchButton != null) {
                torchButton.setVisibility(hasTorch ? View.VISIBLE : View.GONE);
            }

            camera.setPreviewDisplay(surfaceHolder);
            camera.setPreviewCallback(this);
            camera.startPreview();
        } catch (IOException | RuntimeException e) {
            LimeLog.warning("QR scanner camera error: " + e.getMessage());
            releaseCamera();
            Toast.makeText(this, R.string.ultimate_qr_camera_unavailable, Toast.LENGTH_LONG).show();
            finish();
        }
    }

    private Camera.Size choosePreviewSize(List<Camera.Size> sizes, int targetWidth, int targetHeight) {
        if (sizes == null || sizes.isEmpty()) {
            return null;
        }
        Camera.Size best = sizes.get(0);
        long targetPixels = (long) targetWidth * targetHeight;
        long bestDiff = Long.MAX_VALUE;
        for (Camera.Size s : sizes) {
            long pixels = (long) s.width * s.height;
            long diff = Math.abs(pixels - targetPixels);
            if (diff < bestDiff) {
                bestDiff = diff;
                best = s;
            }
        }
        return best;
    }

    private void updateCameraDisplayOrientation() {
        if (camera == null || cameraId < 0) {
            return;
        }
        Camera.CameraInfo info = new Camera.CameraInfo();
        Camera.getCameraInfo(cameraId, info);
        int rotation = getWindowManager().getDefaultDisplay().getRotation();
        int degrees = 0;
        switch (rotation) {
            case Surface.ROTATION_90:
                degrees = 90;
                break;
            case Surface.ROTATION_180:
                degrees = 180;
                break;
            case Surface.ROTATION_270:
                degrees = 270;
                break;
            default:
                degrees = 0;
                break;
        }
        int result;
        if (info.facing == Camera.CameraInfo.CAMERA_FACING_FRONT) {
            result = (info.orientation + degrees) % 360;
            result = (360 - result) % 360;
        } else {
            result = (info.orientation - degrees + 360) % 360;
        }
        camera.setDisplayOrientation(result);
    }

    private void toggleTorch() {
        if (camera == null) {
            return;
        }
        try {
            Camera.Parameters params = camera.getParameters();
            List<String> flashModes = params.getSupportedFlashModes();
            if (flashModes == null || !flashModes.contains(Camera.Parameters.FLASH_MODE_TORCH)) {
                return;
            }
            torchEnabled = !torchEnabled;
            params.setFlashMode(torchEnabled ? Camera.Parameters.FLASH_MODE_TORCH : Camera.Parameters.FLASH_MODE_OFF);
            camera.setParameters(params);
        } catch (RuntimeException ignored) {
        }
    }

    private void releaseCamera() {
        if (camera != null) {
            try {
                camera.setPreviewCallback(null);
                camera.stopPreview();
            } catch (RuntimeException ignored) {
            }
            try {
                camera.release();
            } catch (RuntimeException ignored) {
            }
            camera = null;
        }
        torchEnabled = false;
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        surfaceReady = true;
        if (hasCameraPermission()) {
            openCameraAndStartPreview();
        }
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        if (camera != null) {
            try {
                camera.stopPreview();
                updateCameraDisplayOrientation();
                camera.setPreviewDisplay(holder);
                camera.setPreviewCallback(this);
                camera.startPreview();
            } catch (IOException | RuntimeException ignored) {
            }
        }
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        surfaceReady = false;
        releaseCamera();
    }

    @Override
    public void onPreviewFrame(final byte[] data, Camera cam) {
        if (data == null || resultDelivered || decodingFrame || decodeHandler == null) {
            return;
        }
        long now = System.currentTimeMillis();
        if (now - lastDecodeTimeMs < DECODE_INTERVAL_MS) {
            return;
        }
        lastDecodeTimeMs = now;
        final int width = previewWidth;
        final int height = previewHeight;
        if (width <= 0 || height <= 0 || data.length < width * height) {
            return;
        }

        decodingFrame = true;
        decodeHandler.post(new Runnable() {
            @Override
            public void run() {
                try {
                    String decoded = decodeQr(data, width, height);
                    if (decoded != null && !decoded.isEmpty()) {
                        handleDecodedText(decoded.trim());
                    }
                } finally {
                    decodingFrame = false;
                }
            }
        });
    }

    private String decodeQr(byte[] data, int width, int height) {
        // Try centered square crop first (faster), then full frame fallback.
        int crop = Math.min(width, height);
        int left = (width - crop) / 2;
        int top = (height - crop) / 2;
        String text = tryDecodeRegion(data, width, height, left, top, crop, crop);
        if (text != null) {
            return text;
        }
        return tryDecodeRegion(data, width, height, 0, 0, width, height);
    }

    private String tryDecodeRegion(byte[] data, int dataWidth, int dataHeight,
                                   int left, int top, int width, int height) {
        try {
            PlanarYUVLuminanceSource source = new PlanarYUVLuminanceSource(
                    data, dataWidth, dataHeight, left, top, width, height, false);
            BinaryBitmap bitmap = new BinaryBitmap(new HybridBinarizer(source));
            Result raw = qrReader.decodeWithState(bitmap);
            return raw != null ? raw.getText() : null;
        } catch (NotFoundException | RuntimeException e) {
            return null;
        } finally {
            qrReader.reset();
        }
    }

    private void handleDecodedText(final String text) {
        if (resultDelivered) {
            return;
        }
        if (LuarInviteParser.isInviteUri(text) && LuarInviteParser.parse(text).valid) {
            resultDelivered = true;
            runOnUiThread(new Runnable() {
                @Override
                public void run() {
                    try {
                        Vibrator vib = (Vibrator) getSystemService(VIBRATOR_SERVICE);
                        if (vib != null && vib.hasVibrator()) {
                            vib.vibrate(50);
                        }
                    } catch (RuntimeException ignored) {
                    }
                    Intent data = new Intent();
                    data.putExtra(EXTRA_QR_RESULT, text);
                    setResult(RESULT_OK, data);
                    finish();
                }
            });
        } else {
            runOnUiThread(new Runnable() {
                @Override
                public void run() {
                    if (statusText != null && !resultDelivered) {
                        statusText.setText(R.string.ultimate_qr_not_luar_invite);
                    }
                }
            });
        }
    }
}
