// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for the launcher's diagnostic summary (DiagnosticBundle.java):
// the archive name, the crash context, the settings and the composed summary. No
// Android APIs are touched, so it runs with javac/java like ModsCatalogTest.
package io.github.ra2native.RA2;

import java.util.LinkedHashMap;
import java.util.Map;
import java.util.TimeZone;

public final class DiagnosticBundleTest {
    private static int failures = 0;

    private static void check(boolean condition, String what) {
        if (!condition) {
            System.err.println("FAIL: " + what);
            ++failures;
        }
    }

    public static void main(String[] args) {
        TimeZone utc = TimeZone.getTimeZone("UTC");
        check(DiagnosticBundle.stamp(0, utc, "yyyyMMdd-HHmmss").equals("19700101-000000"), "the epoch in UTC");
        check(DiagnosticBundle.stamp(1_700_000_000_000L, utc, "yyyyMMdd-HHmmss").equals("20231114-221320"),
                "a fixed time in UTC");
        check(DiagnosticBundle.fileName(1_700_000_000_000L, utc).equals("ra2-diagnostics-20231114-221320.zip"),
                "the archive name is timestamped");
        check(DiagnosticBundle.fileName(0, utc).matches("ra2-diagnostics-\\d{8}-\\d{6}\\.zip"),
                "the archive name's shape");

        String crash = DiagnosticBundle.crashSection(true, false, true);
        check(crash.contains("pending_crash=yes"), "a pending crash");
        check(crash.contains("native_log_crashed=no"), "the native log did not end in a crash");
        check(crash.contains("last_process_exit_crashed=yes"), "Android's last exit was a crash");

        Map<String, String> settings = new LinkedHashMap<>();
        settings.put("game", "yr");
        settings.put("mod_yr", "Alpha");
        String section = DiagnosticBundle.settingsSection(settings);
        check(section.startsWith("--- launcher settings ---\n"), "the settings section's title");
        check(section.contains("game=yr\nmod_yr=Alpha\n"), "the settings keep their order");
        settings.put("ext_phobos", "");
        check(DiagnosticBundle.settingsSection(settings).contains("ext_phobos=\n"),
                "an empty value is still written");
        check(DiagnosticBundle.settingsSection(new LinkedHashMap<>()).contains("(none read)"),
                "no settings is said");

        DiagnosticBundle.Info info = new DiagnosticBundle.Info();
        info.packageName = "io.github.ra2native.RA2";
        info.version = "1.2.3";
        info.buildMode = "phobos";
        info.phobosBuild = true;
        info.device = "Test Device";
        info.android = "Android 17 (sdk 37)";
        info.gameFolder = "/games/ra2";
        info.settingsPath = "/data/settings";
        info.nowMillis = 1_700_000_000_000L;
        info.zone = utc;
        info.modStartup = "--- mod startup ---\ngame=Yuri's Revenge (yr)\n";
        info.settings.put("game", "yr");
        info.pendingCrash = false;
        info.logCrashed = true;
        info.lastExitCrashed = false;
        String summary = DiagnosticBundle.summary(info);
        check(summary.startsWith("RA2 Modern launcher diagnostics\n"), "the summary's title");
        check(summary.contains("generated=2023-11-14 22:13:20 +0000"), "the generation time");
        check(summary.contains("package=io.github.ra2native.RA2"), "the package");
        check(summary.contains("version=1.2.3"), "the version");
        check(summary.contains("build_mode=phobos"), "the build mode");
        check(summary.contains("capabilities=phobos=true ares=false"), "the capabilities");
        check(summary.contains("device=Test Device"), "the device");
        check(summary.contains("android=Android 17 (sdk 37)"), "the Android version");
        check(summary.contains("game_folder=/games/ra2"), "the game folder");
        check(summary.contains("settings_file=/data/settings"), "the settings path");
        check(summary.contains("native_log_crashed=yes"), "the crash context is in the summary");
        check(summary.contains("--- mod startup ---"), "the mod startup is included");
        check(summary.contains("--- launcher settings ---\ngame=yr\n"), "the settings are included");
        check(summary.indexOf("--- crash context ---") < summary.indexOf("--- mod startup ---"),
                "crash context before mod startup");
        check(summary.indexOf("--- mod startup ---") < summary.indexOf("--- launcher settings ---"),
                "mod startup before settings");

        // A mostly empty Info is still a complete, readable summary.
        DiagnosticBundle.Info empty = new DiagnosticBundle.Info();
        empty.nowMillis = 0;
        empty.zone = utc;
        String bare = DiagnosticBundle.summary(empty);
        check(bare.contains("package=\n") && bare.contains("pending_crash=no"),
                "empty fields do not break the summary");
        check(!bare.contains("device="), "an unknown device is left out");

        if (failures == 0) System.out.println("diagnostic bundle (java): all checks passed");
        else {
            System.err.println(failures + " check(s) failed");
            System.exit(1);
        }
    }
}
