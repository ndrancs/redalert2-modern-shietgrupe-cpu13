package io.github.ra2native.RA2;

import android.content.Context;
import android.os.Build;
import android.os.Environment;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

/**
 * The launcher's own log, for everything that happens before the native engine takes over:
 * activity lifecycle, settings reads and writes, the native library load and the JNI calls.
 * Every line goes to logcat and is appended to Logs/java.log next to the engine's own log
 * (Documents/Ra2Native when shared storage is available, the app's private folder otherwise),
 * so a failure before the engine starts is recorded instead of only shown on screen.
 * Bounded: the file rotates once at 1 MB.
 */
final class SessionLog {
    private static final String TAG = "RA2Launcher";
    private static final long MAX_BYTES = 1 << 20;
    private static final SimpleDateFormat STAMP =
            new SimpleDateFormat("yyyy-MM-dd HH:mm:ss.SSS", Locale.US);

    private SessionLog() {}

    /** The log file: shared storage when the app may use it, else the private folder. */
    static File file(Context context) {
        if (Build.VERSION.SDK_INT >= 30 && Environment.isExternalStorageManager()) {
            File dir = new File(Environment.getExternalStorageDirectory(), "Documents/Ra2Native/Logs");
            if (dir.isDirectory() || dir.mkdirs()) {
                return new File(dir, "java.log");
            }
        }
        File dir = new File(context.getFilesDir(), "RA2Native/Logs");
        //noinspection ResultOfMethodCallIgnored
        dir.mkdirs();
        return new File(dir, "java.log");
    }

    static void i(Context context, String message) {
        Log.i(TAG, message);
        append(context, message);
    }

    static void w(Context context, String message, Throwable error) {
        Log.w(TAG, message, error);
        append(context, message + "\n" + Log.getStackTraceString(error));
    }

    /** A crash record: written (and synced) before the process dies. */
    static void crash(Context context, String text) {
        Log.e(TAG, text);
        append(context, "CRASH " + text);
    }

    private static synchronized void append(Context context, String text) {
        File file = file(context);
        try {
            if (file.length() > MAX_BYTES) {
                File old = new File(file.getParentFile(), file.getName() + ".1");
                //noinspection ResultOfMethodCallIgnored
                old.delete();
                //noinspection ResultOfMethodCallIgnored
                file.renameTo(old);
            }
            try (FileOutputStream out = new FileOutputStream(file, true)) {
                out.write((STAMP.format(new Date()) + " " + text + "\n").getBytes(StandardCharsets.UTF_8));
                out.getFD().sync();
            }
        } catch (Exception e) {
            Log.w(TAG, "cannot write " + file, e);
        }
    }
}
