// SPDX-License-Identifier: GPL-3.0-or-later
// The text and the archive name of the launcher's diagnostic export. Pure Java (no
// Android APIs), so tests/DiagnosticBundleTest.java checks it on a host; Diagnostics.java
// writes the ZIP and fires the share intent, and LauncherActivity fills Info in.
package io.github.ra2native.RA2;

import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.LinkedHashMap;
import java.util.Locale;
import java.util.Map;
import java.util.TimeZone;

final class DiagnosticBundle {
    private DiagnosticBundle() {}

    /** The summary's entry in the ZIP. */
    static final String SUMMARY_ENTRY = "summary.txt";
    /** The raw settings file's entry in the ZIP (the summary also lists its values). */
    static final String SETTINGS_ENTRY = "Startup/settings.txt";

    /** ra2-diagnostics-20261218-143005.zip: the local time, to the second. */
    static String fileName(long millis) {
        return fileName(millis, TimeZone.getDefault());
    }

    static String fileName(long millis, TimeZone zone) {
        return "ra2-diagnostics-" + stamp(millis, zone, "yyyyMMdd-HHmmss") + ".zip";
    }

    static String stamp(long millis, TimeZone zone, String pattern) {
        SimpleDateFormat format = new SimpleDateFormat(pattern, Locale.US);
        format.setTimeZone(zone);
        return format.format(new Date(millis));
    }

    /** Everything the summary needs, filled by the launcher at the moment of the share. */
    static final class Info {
        String packageName = "";
        String version = "";
        String buildMode = "";
        boolean phobosBuild;
        boolean aresBuild;
        String device = "";
        String android = "";
        String gameFolder = "";
        String settingsPath = "";
        long nowMillis;
        TimeZone zone = TimeZone.getDefault();
        /** ModsCatalog.startupSummary: the game, the layers, the mod and every folder found. */
        String modStartup = "";
        final Map<String, String> settings = new LinkedHashMap<>();
        boolean pendingCrash;
        boolean logCrashed;
        boolean lastExitCrashed;
    }

    /**
     * The crash context as the app knows it before the engine runs: a crash left to
     * export, the native log ending in a crash record, and Android's last exit reason.
     * The exit reasons and the system traces themselves are in the ZIP's Diagnostics
     * folder; the native and Java logs are in Logs.
     */
    static String crashSection(boolean pendingCrash, boolean logCrashed, boolean lastExitCrashed) {
        return "--- crash context ---\n"
                + "pending_crash=" + yes(pendingCrash) + "\n"
                + "native_log_crashed=" + yes(logCrashed) + "\n"
                + "last_process_exit_crashed=" + yes(lastExitCrashed) + "\n"
                + "(exit reasons and system traces: Diagnostics; native and Java logs: Logs)\n";
    }

    /** Every launcher setting as stored (key=value, the map's order). */
    static String settingsSection(Map<String, String> settings) {
        StringBuilder text = new StringBuilder("--- launcher settings ---\n");
        if (settings.isEmpty()) text.append("(none read)\n");
        for (Map.Entry<String, String> entry : settings.entrySet())
            text.append(entry.getKey()).append('=').append(entry.getValue()).append('\n');
        return text.toString();
    }

    /** The complete summary: identity, crash context, mod startup and settings. */
    static String summary(Info info) {
        StringBuilder text = new StringBuilder();
        text.append("RA2 Modern launcher diagnostics\n");
        text.append("generated=").append(stamp(info.nowMillis, info.zone, "yyyy-MM-dd HH:mm:ss Z")).append('\n');
        text.append("package=").append(info.packageName).append('\n');
        text.append("version=").append(info.version).append('\n');
        text.append("build_mode=").append(info.buildMode).append('\n');
        text.append("capabilities=phobos=").append(info.phobosBuild)
                .append(" ares=").append(info.aresBuild).append('\n');
        if (!info.device.isEmpty()) text.append("device=").append(info.device).append('\n');
        if (!info.android.isEmpty()) text.append("android=").append(info.android).append('\n');
        if (!info.gameFolder.isEmpty()) text.append("game_folder=").append(info.gameFolder).append('\n');
        if (!info.settingsPath.isEmpty()) text.append("settings_file=").append(info.settingsPath).append('\n');
        text.append('\n');
        text.append(crashSection(info.pendingCrash, info.logCrashed, info.lastExitCrashed));
        text.append('\n');
        if (info.modStartup != null && !info.modStartup.isEmpty()) {
            text.append(info.modStartup);
            text.append('\n');
        }
        text.append(settingsSection(info.settings));
        return text.toString();
    }

    private static String yes(boolean value) {
        return value ? "yes" : "no";
    }
}
