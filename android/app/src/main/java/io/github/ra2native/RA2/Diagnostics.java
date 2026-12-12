package io.github.ra2native.RA2;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.AlertDialog;
import android.app.ApplicationExitInfo;
import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.Arrays;
import java.util.List;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/**
 * Local crash diagnostics, exported on request after a crash: the native engine log
 * (files/RA2Native/Logs), the records this app keeps (files/RA2Native/Diagnostics: the
 * device identity, Android's exit reasons and the system's traces for the latest native
 * crashes), zipped into cache/reports and shared through ReportProvider. Nothing is
 * uploaded automatically and game files are never included.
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

    /** Whether the native log of the last session ends in a crash record. */
    static boolean logCrashed(Context c) {
        File log = new File(c.getFilesDir(), "RA2Native/Logs/ra2-native.log");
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
        File zip = new File(reportsDir(c), "ra2-diagnostics-" + System.currentTimeMillis() + ".zip");
        try (ZipOutputStream out = new ZipOutputStream(new FileOutputStream(zip))) {
            add(out, new File(c.getFilesDir(), "RA2Native/Logs"), "Logs");
            add(out, internalDir(c), "Diagnostics");
        } catch (Exception e) {
            //noinspection ResultOfMethodCallIgnored
            zip.delete();
            return null;
        }
        prune(c);
        return zip;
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
                    share(activity);
                })
                .setNegativeButton("Later", (dialog, which) -> clearPending(activity))
                .show();
    }

    private static void share(Activity activity) {
        File zip = export(activity);
        if (zip == null) {
            return;
        }
        Uri uri = Uri.parse("content://" + activity.getPackageName() + ".reports/" + zip.getName());
        Intent send = new Intent(Intent.ACTION_SEND).setType("application/zip")
                .putExtra(Intent.EXTRA_STREAM, uri)
                .putExtra(Intent.EXTRA_SUBJECT, "RA2 Android diagnostics")
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        send.setClipData(ClipData.newRawUri("RA2 diagnostics", uri));
        activity.startActivity(Intent.createChooser(send, "Export diagnostics"));
    }
}
