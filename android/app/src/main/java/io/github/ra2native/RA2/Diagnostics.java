package io.github.ra2native.RA2;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.AlertDialog;
import android.app.ApplicationExitInfo;
import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.os.Environment;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.List;
import java.util.TimeZone;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/**
 * Local crash diagnostics, exported on request after a crash: the native engine log
 * (files/RA2Native/Logs), the records this app keeps (files/RA2Native/Diagnostics: the
 * device identity, Android's exit reasons and the system's traces for the latest native
 * crashes), zipped into cache/reports and shared through ReportProvider. The launcher's
 * Share button adds a Startup/summary.txt (mod startup, settings, crash context) and the
 * raw settings file to the same archive. Nothing is uploaded automatically and game files
 * are never included.
 */
public final class Diagnostics {
    private Diagnostics() {}

    static File internalDir(Context c) {
        File d = new File(c.getFilesDir(), "RA2Native/Diagnostics");
        //noinspection ResultOfMethodCallIgnored
        d.mkdirs();
        return d;
    }

    static File reportsDir(Context c) {
        File d = new File(c.getCacheDir(), "reports");
        //noinspection ResultOfMethodCallIgnored
        d.mkdirs();
        return d;
    }

    /** Whether the last session left a crash to export (written by RA2Application). */
    static boolean pendingCrash(Context c) {
        return new File(internalDir(c), "pending-crash.txt").isFile();
    }

    static void clearPending(Context c) {
        //noinspection ResultOfMethodCallIgnored
        new File(internalDir(c), "pending-crash.txt").delete();
    }

    static File externalLogsDir(Context c) {
        File ext = c.getExternalFilesDir(null);
        return ext != null ? new File(ext, "Logs") : null;
    }

    /** Whether the native log of the last session ends in a crash record. */
    static boolean logCrashed(Context c) {
        File extLogs = externalLogsDir(c);
        File log = (extLogs != null) ? new File(extLogs, "ra2-native.log") : null;
        if (log == null || !log.isFile()) {
            log = new File(c.getFilesDir(), "RA2Native/Logs/ra2-native.log");
        }
        if (!log.isFile() || log.length() > (16 << 20)) {
            return false;
        }
        StringBuilder text = new StringBuilder();
        try (InputStream in = new FileInputStream(log)) {
            byte[] buffer = new byte[8192];
            int n;
            while ((n = in.read(buffer)) > 0) {
                text.append(new String(buffer, 0, n, "UTF-8"));
            }
        } catch (IOException e) {
            return false;
        }
        String all = text.toString();
        int at = all.lastIndexOf("ra2-native: crash");
        if (at < 0) {
            at = all.lastIndexOf("ra2-native: nested crash");
        }
        // A crash record is the end of the session unless a later start's lines follow it.
        return at >= 0 && all.indexOf("ra2-native: session started", at) < 0;
    }

    /** Whether the most recent process exit Android recorded was a crash. */
    static boolean lastExitCrashed(Context c) {
        try {
            if (android.os.Build.VERSION.SDK_INT < 30) {
                return false;
            }
            ActivityManager manager = (ActivityManager) c.getSystemService(Context.ACTIVITY_SERVICE);
            List<ApplicationExitInfo> exits = manager.getHistoricalProcessExitReasons(c.getPackageName(), 0, 1);
            if (exits.isEmpty()) {
                return false;
            }
            int reason = exits.get(0).getReason();
            return reason == ApplicationExitInfo.REASON_CRASH_NATIVE
                    || reason == ApplicationExitInfo.REASON_CRASH
                    || reason == ApplicationExitInfo.REASON_ANR;
        } catch (Exception e) {
            return false;
        }
    }

    /** A ZIP of the logs and crash records (null on failure). */
    static File export(Context c) {
        return export(c, null, null);
    }

    /**
     * A ZIP of the logs, the crash records and, when given, the startup summary and the
     * raw settings file (the summary at the root, the settings under Startup/). Missing
     * files are skipped, never fatal. Null on failure.
     */
    static File export(Context c, String summary, File settings) {
        return export(c, summary, settings, System.currentTimeMillis());
    }

    static File export(Context c, String summary, File settings, long now) {
        File dir = reportsDir(c);
        File zip = new File(dir, uniqueName(dir, DiagnosticBundle.fileName(now)));
        try (ZipOutputStream out = new ZipOutputStream(new FileOutputStream(zip))) {
            add(out, new File(c.getFilesDir(), "RA2Native/Logs"), "Logs");
            // On Android, hostos::log_dir() writes the live ra2-native.log under
            // getExternalFilesDir(null)/Logs.
            File nativeLogs = externalLogsDir(c);
            if (nativeLogs != null && nativeLogs.isDirectory()) {
                add(out, nativeLogs, "Logs-native");
            }
            // SessionLog writes to shared storage when the app has all-files access.
            File sharedLogs = new File(Environment.getExternalStorageDirectory(), "Documents/Ra2Native/Logs");
            if (sharedLogs.isDirectory()) {
                add(out, sharedLogs, "Logs-shared");
            }
            add(out, internalDir(c), "Diagnostics");
            if (summary != null) {
                addText(out, DiagnosticBundle.SUMMARY_ENTRY, summary);
            }
            if (settings != null && settings.isFile()) {
                add(out, settings, DiagnosticBundle.SETTINGS_ENTRY);
            }
        } catch (Exception e) {
            //noinspection ResultOfMethodCallIgnored
            zip.delete();
            return null;
        }
        prune(c);
        return zip;
    }

    /** A free file name in dir: the timestamped name, or its -2, -3 variant. */
    private static String uniqueName(File dir, String name) {
        if (!new File(dir, name).exists()) {
            return name;
        }
        int dot = name.lastIndexOf('.');
        String base = dot > 0 ? name.substring(0, dot) : name;
        String ending = dot > 0 ? name.substring(dot) : "";
        for (int i = 2; ; ++i) {
            String candidate = base + "-" + i + ending;
            if (!new File(dir, candidate).exists()) {
                return candidate;
            }
        }
    }

    private static void addText(ZipOutputStream out, String entry, String text) throws IOException {
        out.putNextEntry(new ZipEntry(entry));
        out.write(text.getBytes(StandardCharsets.UTF_8));
        out.closeEntry();
    }

    private static void add(ZipOutputStream out, File file, String entry) throws IOException {
        if (file.isDirectory()) {
            File[] children = file.listFiles();
            if (children != null) {
                for (File child : children) {
                    add(out, child, entry + "/" + child.getName());
                }
            }
            return;
        }
        if (!file.isFile() || file.length() > (8 << 20)) {
            return;   // bounded: a noisy log cannot fill the export
        }
        out.putNextEntry(new ZipEntry(entry));
        try (InputStream in = new FileInputStream(file)) {
            byte[] buffer = new byte[8192];
            int n;
            while ((n = in.read(buffer)) > 0) {
                out.write(buffer, 0, n);
            }
        }
        out.closeEntry();
    }

    private static void prune(Context c) {
        File[] zips = reportsDir(c).listFiles((d, name) -> name.endsWith(".zip"));
        if (zips == null) {
            return;
        }
        Arrays.sort(zips, (a, b) -> Long.compare(b.lastModified(), a.lastModified()));
        for (int i = 2; i < zips.length; ++i) {
            //noinspection ResultOfMethodCallIgnored
            zips[i].delete();
        }
    }

    /** After a crash: offers once to export the last session's diagnostics. */
    static void promptIfCrashed(Activity activity) {
        if (!pendingCrash(activity)) {
            return;
        }
        new AlertDialog.Builder(activity)
                .setTitle("The last session stopped")
                .setMessage("Its log and crash records were kept. Export them for a bug report?")
                .setPositiveButton("Share", (dialog, which) -> {
                    clearPending(activity);
                    share(activity, null, null);
                })
                .setNegativeButton("Later", (dialog, which) -> clearPending(activity))
                .show();
    }

    /**
     * Zips and shares through ReportProvider; returns the ZIP when the chooser was
     * started, null on failure. The summary and the settings file are optional.
     */
    static File share(Activity activity, String summary, File settings) {
        long now = System.currentTimeMillis();
        File zip = export(activity, summary, settings, now);
        if (zip == null) {
            return null;
        }
        Uri uri = Uri.parse("content://" + activity.getPackageName() + ".reports/" + zip.getName());
        Intent send = new Intent(Intent.ACTION_SEND).setType("application/zip")
                .putExtra(Intent.EXTRA_STREAM, uri)
                .putExtra(Intent.EXTRA_SUBJECT, "RA2 Android diagnostics "
                        + DiagnosticBundle.stamp(now, TimeZone.getDefault(), "yyyy-MM-dd HH:mm"))
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        send.setClipData(ClipData.newRawUri("RA2 diagnostics", uri));
        try {
            activity.startActivity(Intent.createChooser(send, "Export diagnostics"));
        } catch (Exception e) {
            SessionLog.w(activity, "no app to share the diagnostics", e);
            return null;
        }
        return zip;
    }
}
