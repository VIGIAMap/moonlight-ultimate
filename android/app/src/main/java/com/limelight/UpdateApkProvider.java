package com.limelight;

import android.content.ContentProvider;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;

import java.io.File;
import java.io.FileNotFoundException;
import java.util.List;

/** Read-only ContentProvider exposing the downloaded Luar Play update APK to the system installer. */
public class UpdateApkProvider extends ContentProvider {
    public static final String AUTHORITY = "update." + BuildConfig.APPLICATION_ID;
    public static final String APK_MIME_TYPE = "application/vnd.android.package-archive";
    public static final String APK_FILENAME = "Luar-Play.apk";
    private static final String UPDATES_DIR = "updates";
    private static final String APK_PATH = "apk";

    public static File getUpdatesDir(Context context) {
        return new File(context.getCacheDir(), UPDATES_DIR);
    }

    public static File getApkFile(Context context) {
        return new File(getUpdatesDir(context), APK_FILENAME);
    }

    public static Uri getApkUri() {
        return new Uri.Builder()
                .scheme(ContentResolver.SCHEME_CONTENT)
                .authority(AUTHORITY)
                .appendPath(APK_PATH)
                .appendPath(APK_FILENAME)
                .build();
    }

    private File resolveAllowedApk(Uri uri) throws FileNotFoundException {
        List<String> segments = uri.getPathSegments();
        if (segments == null || segments.size() != 2
                || !APK_PATH.equals(segments.get(0))
                || !APK_FILENAME.equals(segments.get(1))) {
            throw new FileNotFoundException("Invalid update URI");
        }
        Context context = getContext();
        if (context == null) {
            throw new FileNotFoundException("Provider context unavailable");
        }
        File file = getApkFile(context);
        if (!file.exists() || !file.isFile()) {
            throw new FileNotFoundException("Update APK not found");
        }
        return file;
    }

    @Override
    public boolean onCreate() {
        return true;
    }

    @Override
    public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        if (!"r".equals(mode)) {
            throw new UnsupportedOperationException("UpdateApkProvider is read-only");
        }
        return ParcelFileDescriptor.open(resolveAllowedApk(uri), ParcelFileDescriptor.MODE_READ_ONLY);
    }

    @Override
    public Cursor query(Uri uri, String[] projection, String selection,
                        String[] selectionArgs, String sortOrder) {
        File file;
        try {
            file = resolveAllowedApk(uri);
        } catch (FileNotFoundException e) {
            return null;
        }
        String[] cols = projection != null ? projection
                : new String[] { OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE };
        MatrixCursor cursor = new MatrixCursor(cols, 1);
        Object[] row = new Object[cols.length];
        for (int i = 0; i < cols.length; i++) {
            if (OpenableColumns.DISPLAY_NAME.equals(cols[i])) {
                row[i] = APK_FILENAME;
            } else if (OpenableColumns.SIZE.equals(cols[i])) {
                row[i] = file.length();
            }
        }
        cursor.addRow(row);
        return cursor;
    }

    @Override
    public String getType(Uri uri) {
        return APK_MIME_TYPE;
    }

    @Override
    public Uri insert(Uri uri, ContentValues values) {
        throw new UnsupportedOperationException("UpdateApkProvider is read-only");
    }

    @Override
    public int delete(Uri uri, String selection, String[] selectionArgs) {
        throw new UnsupportedOperationException("UpdateApkProvider is read-only");
    }

    @Override
    public int update(Uri uri, ContentValues values, String selection, String[] selectionArgs) {
        throw new UnsupportedOperationException("UpdateApkProvider is read-only");
    }
}
