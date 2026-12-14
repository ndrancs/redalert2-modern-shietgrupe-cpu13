package io.github.ra2native.RA2;

import android.app.ActivityManager;
import android.app.Application;
import android.app.ApplicationExitInfo;
import android.os.Build;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.Comparator;
import java.util.List;

/**
 * Persistent startup diagnostics, registered in the manifest so it runs before the activity and
 * the native library: the device/build identity, the previous process's exit reasons (Android's
 * ApplicationExitInfo keeps a native crash's tombstone trace), and uncaught Java exceptions.
 * Bounded and local: nothing is uploaded; the native engine keeps its own log in
 * files/RA2Native/Logs/ra2-native.log.
 */
public class RA2Application extends Application {
    private static final String TAG = "RA2Diagnostics";
    private static final int MAX_TRACES = 3;

    private File dir() {
        File d = new File(getFilesDir(), "RA2Native/Diagnostics");
        //noinspection ResultOfMethodCallIgnored
        d.mkdirs();
        return d;
    }

    private void write(String name, String text) {
        File file = new File(dir(), name);
        try (FileOutputStream out = new FileOutputStream(file)) {
            out.write(text.getBytes(StandardCharsets.UTF_8));
            out.getFD().sync();
        } catch (IOException e) {
            Log.w(TAG, "cannot write " + file, e);
        }
    }

    @Override
    public void onCreate() {
        super.onCreate();
        SessionLog.i(this, "application created: pid=" + android.os.Process.myPid()
                + " log=" + SessionLog.file(this));
        try {
            write("device.txt", "package=" + getPackageName()
                    + "\nversion=" + getPackageManager().getPackageInfo(getPackageName(), 0).versionName
                    + "\nmodel=" + Build.MANUFACTURER + " " + Build.MODEL
                    + "\nandroid=" + Build.VERSION.RELEASE + " sdk=" + Build.VERSION.SDK_INT
                    + "\nabis=" + Arrays.toString(Build.SUPPORTED_ABIS)
                    + "\npid=" + android.os.Process.myPid()
                    + "\nstarted_ms=" + System.currentTimeMillis() + "\n");
        } catch (Exception e) {
            Log.w(TAG, "device identity", e);
        }
        // A crash to export: Android's exit history or the native log of the last session
        // (the engine's handler exits cleanly, so the exit reason alone does not tell).
        if (Diagnostics.lastExitCrashed(this) || Diagnostics.logCrashed(this)) {
            write("pending-crash.txt", "The last session ended in a crash.\n");
        } else {
            Diagnostics.clearPending(this);
        }
        collectExits();
        final Thread.UncaughtExceptionHandler previous = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler((thread, error) -> {
            SessionLog.crash(this, "uncaught exception on " + thread.getName()
                    + "\n" + Log.getStackTraceString(error));
            write("java-crash.txt", "thread=" + thread.getName() + "\n" + Log.getStackTraceString(error));
            if (previous != null) previous.uncaughtException(thread, error);
        });
    }

    /** The last process exits and, for the latest native crashes/ANRs, their system traces. */
    private void collectExits() {
        if (Build.VERSION.SDK_INT < 30) {
            write("process-exits.txt", "the exit history needs Android 11 (API 30)\n");
            return;
        }
        try {
            ActivityManager manager = (ActivityManager) getSystemService(ACTIVITY_SERVICE);
            List<ApplicationExitInfo> exits = manager.getHistoricalProcessExitReasons(getPackageName(), 0, 8);
            StringBuilder text = new StringBuilder();
            int traces = 0;
            for (ApplicationExitInfo exit : exits) {
                text.append("timestamp_ms=").append(exit.getTimestamp())
                        .append(" reason=").append(exit.getReason())
                        .append(" status=").append(exit.getStatus())
                        .append(" importance=").append(exit.getImportance())
                        .append(" pss_kb=").append(exit.getPss())
                        .append(" description=").append(exit.getDescription()).append('\n');
                byte[] summary = exit.getProcessStateSummary();
                if (summary != null) {
                    text.append("state_summary=").append(new String(summary, StandardCharsets.UTF_8)).append('\n');
                }
                boolean interesting = exit.getReason() == ApplicationExitInfo.REASON_CRASH_NATIVE
                        || exit.getReason() == ApplicationExitInfo.REASON_ANR
                        || exit.getReason() == ApplicationExitInfo.REASON_CRASH;
                if (interesting && traces < MAX_TRACES) {
                    File trace = new File(dir(), "exit-" + exit.getTimestamp() + ".trace");
                    if (!trace.exists()) {
                        try (InputStream in = exit.getTraceInputStream();
                             FileOutputStream out = new FileOutputStream(trace)) {
                            if (in != null) {
                                byte[] buf = new byte[8192];
                                int n, total = 0;
                                while (total < (2 << 20) && (n = in.read(buf)) > 0) {
                                    out.write(buf, 0, n);
                                    total += n;
                                }
                            }
                        } catch (IOException e) {
                            Log.w(TAG, "exit trace", e);
                        }
                    }
                    ++traces;
                }
            }
            write("process-exits.txt", text.toString());
            pruneTraces();
        } catch (Exception e) {
            write("process-exits.txt", "the exit history is unavailable: " + e + "\n");
        }
    }

    /** Keeps the newest traces only: the diagnostics folder stays small. */
    private void pruneTraces() {
        File[] traces = dir().listFiles((d, name) -> name.startsWith("exit-") && name.endsWith(".trace"));
        if (traces == null) return;
        Arrays.sort(traces, Comparator.comparingLong(File::lastModified).reversed());
        for (int i = MAX_TRACES; i < traces.length; ++i) {
            //noinspection ResultOfMethodCallIgnored
            traces[i].delete();
        }
    }
}
