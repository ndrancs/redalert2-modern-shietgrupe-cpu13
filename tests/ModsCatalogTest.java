// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression test for the launcher's mod list (ModsCatalog.java): the same
// rules as the engine's tests/mod_catalog_test.cpp, which stays the authority.
// CI compiles it with javac and runs it; no Android APIs are touched.
package io.github.ra2native.RA2;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.List;

public final class ModsCatalogTest {
    private static int failures = 0;

    private static void check(boolean condition, String what) {
        if (!condition) {
            System.err.println("FAIL: " + what);
            ++failures;
        }
    }

    private static File dir(File parent, String name) throws IOException {
        File dir = new File(parent, name);
        if (!dir.mkdirs()) throw new IOException("mkdirs " + dir);
        return dir;
    }

    private static void write(File dir, String name, String text) throws IOException {
        Files.write(new File(dir, name).toPath(), text.getBytes(StandardCharsets.UTF_8));
    }

    private static ModsCatalog.Entry find(List<ModsCatalog.Entry> entries, String folder) {
        for (ModsCatalog.Entry entry : entries) if (entry.folder.equals(folder)) return entry;
        return null;
    }

    public static void main(String[] args) throws Exception {
        File root = Files.createTempDirectory("ra2-mods-test").toFile();
        File mods = dir(root, "Mods");

        // A full manifest; a lower-case section and key spelling still counts.
        write(dir(mods, "Alpha"), "mod.ini",
                "\uFEFF; a comment\n[mod]\nid=alpha-id\nNAME=Alpha Mod\nDescription=A test mod\n"
                        + "Version=1.2\nGame=yr\nRequires=phobos, base\n");
        // No mod.ini: the folder's name is all there is, and it runs in both games.
        dir(mods, "Bravo");
        // An archive zipped with its folder inside: the manifest is one level down.
        dir(dir(mods, "Charlie"), "Charlie-1.0");
        write(new File(mods, "Charlie/Charlie-1.0"), "mod.ini", "[Mod]\nName=Charlie\nGame=ra2\n");
        // A mod that needs a layer this build lacks.
        write(dir(mods, "Delta"), "mod.ini", "[Mod]\nName=Delta\nRequires=ares\n");
        // The Ares mods' own case: Requires=base only, but the folder ships ares.dll.
        write(dir(mods, "Golf"), "mod.ini", "[Mod]\nName=Golf\nRequires=base\n");
        write(new File(mods, "Golf"), "ares.dll", "");
        // No manifest at all: the shipped DLL still names its layer (PLANTOMODS M2).
        dir(mods, "Hotel");
        write(new File(mods, "Hotel"), "ARES.DLL", "");
        // Two folders of one name (the first root wins) and a stray file.
        write(dir(mods, "Echo"), "mod.ini", "[Mod]\nName=Echo\n");
        // An unknown Game= value is not guessed at: the row runs nowhere.
        write(dir(mods, "India"), "mod.ini", "[Mod]\nName=India\nGame=weird\n");
        write(root, "stray.zip", "");
        write(mods, "loose.zip", "");

        List<ModsCatalog.Entry> yuri = ModsCatalog.scan(root, null, true, true, false);
        check(yuri.size() == 8, "eight mods found, got " + yuri.size());
        check(yuri.get(0).folder.equals("Alpha"), "sorted by folder name");
        ModsCatalog.Entry alpha = find(yuri, "Alpha");
        check(alpha != null, "Alpha listed");
        if (alpha != null) {
            check(alpha.id.equals("alpha-id"), "Id read in lower case");
            check(alpha.title().equals("Alpha Mod"), "the shown name is Name=");
            check(alpha.version.equals("1.2"), "Version read");
            check(alpha.description.equals("A test mod"), "Description read");
            check(alpha.requires.equals("phobos, base"), "Requires read");
            check(alpha.runsHere, "a YR mod runs in YR");
            check(alpha.needsExtension(), "phobos needs the extension layer");
            check(alpha.missing.isEmpty(), "phobos + base are offered, missing: " + alpha.missing);
        }
        ModsCatalog.Entry bravo = find(yuri, "Bravo");
        check(bravo != null && bravo.title().equals("Bravo"), "no mod.ini: the folder's name");
        check(bravo != null && bravo.runsHere, "no Game= runs in both games");
        check(bravo != null && !bravo.needsExtension(), "no Requires= needs no layer");
        ModsCatalog.Entry charlie = find(yuri, "Charlie");
        check(charlie != null && charlie.title().equals("Charlie"), "the nested folder's manifest is read");
        check(charlie != null && !charlie.runsHere, "a Game=ra2 mod does not run in YR");
        ModsCatalog.Entry delta = find(yuri, "Delta");
        check(delta != null && delta.missing.size() == 1 && delta.missing.get(0).equals("ares"),
                "Ares is missing from this build");
        check(delta != null && delta.needsExtension(), "Ares needs the extension layer");
        check(delta != null && !delta.missing.isEmpty(), "an unavailable mod is marked");
        ModsCatalog.Entry golf = find(yuri, "Golf");
        check(golf != null && golf.missing.size() == 1 && golf.missing.get(0).equals("ares"),
                "a mod shipping ares.dll is marked as needing Ares");
        ModsCatalog.Entry hotel = find(yuri, "Hotel");
        check(hotel != null && hotel.missing.size() == 1 && hotel.missing.get(0).equals("ares"),
                "a DLL without a manifest still names its layer");
        ModsCatalog.Entry india = find(yuri, "India");
        check(india != null && !india.runsHere && !india.gameKnown, "an unknown Game= runs nowhere");
        check(ModsCatalog.knownGame("") && ModsCatalog.knownGame("both") && ModsCatalog.knownGame("Yuri")
                && !ModsCatalog.knownGame("weird"), "only the known Game= values are accepted");

        List<ModsCatalog.Entry> ra2 = ModsCatalog.scan(root, null, false, true, false);
        ModsCatalog.Entry charlieRa2 = find(ra2, "Charlie");
        check(charlieRa2 != null && charlieRa2.runsHere, "a Game=ra2 mod runs in RA2");
        ModsCatalog.Entry alphaRa2 = find(ra2, "Alpha");
        check(alphaRa2 != null && !alphaRa2.runsHere, "a Game=yr mod does not run in RA2");

        // The game folder is a second root; the settings folder's folder of a name wins.
        File gameRoot = Files.createTempDirectory("ra2-game").toFile();
        File gameMods = dir(gameRoot, "Mods");
        write(dir(gameMods, "Echo"), "mod.ini", "[Mod]\nName=GameFolderEcho\n");
        write(dir(gameMods, "Foxtrot"), "mod.ini", "[Mod]\nName=Foxtrot\nGame=both\n");
        List<ModsCatalog.Entry> both = ModsCatalog.scan(root, gameRoot, true, true, false);
        check(find(both, "Foxtrot") != null, "the game folder's mods are listed");
        ModsCatalog.Entry echo = find(both, "Echo");
        check(echo != null && echo.title().equals("Echo"), "the settings folder's spelling wins");
        check(both.size() == 9, "nine mods across both roots, got " + both.size());
        ModsCatalog.Entry foxtrot = find(both, "Foxtrot");
        check(foxtrot != null && foxtrot.runsHere, "Game=both runs in either game");

        check(ModsCatalog.pendingZips(root, gameRoot) == 1, "one .zip waits in the settings Mods folder");

        // What Remove may delete: a mod folder directly in Mods, never a nested
        // folder, a file, a root or a path outside (PLANTOMODS M2).
        check(ModsCatalog.removable(new File(mods, "Bravo")), "a mod folder directly in Mods is removable");
        check(ModsCatalog.removable(new File(gameMods, "Foxtrot")), "the game folder's Mods is removable too");
        check(!ModsCatalog.removable(new File(mods, "Charlie/Charlie-1.0")), "a nested folder is not removable");
        check(!ModsCatalog.removable(new File(mods, "loose.zip")), "a file is not removable");
        check(!ModsCatalog.removable(mods), "the Mods folder itself is not removable");
        check(!ModsCatalog.removable(root), "a folder outside Mods is not removable");
        check(!ModsCatalog.removable(null), "nothing is not removable");

        // The requirement names the engine knows; any other name is missing. The
        // launcher's switches decide which of the two layers is provided.
        check(ModsCatalog.offered("base", false, false), "base is the game itself");
        check(ModsCatalog.offered("Phobos", true, false), "phobos is offered when the switch is on, matched in any case");
        check(!ModsCatalog.offered("phobos", false, false), "phobos switched off is not provided");
        check(ModsCatalog.offered("ares", false, true), "ares is offered when its switch is on");
        check(!ModsCatalog.offered("ares", true, false), "ares switched off is not provided");
        check(!ModsCatalog.offered("something", true, true), "an unknown requirement is missing");
        // The shipped DLLs add exact tokens: an already-named layer is not doubled,
        // and "aresx" is not "ares".
        check(ModsCatalog.withShippedLayers("base", true, false).equals("base, ares"), "ares.dll adds ares");
        check(ModsCatalog.withShippedLayers("Ares, base", true, false).equals("Ares, base"), "an existing Ares is kept once");
        check(ModsCatalog.withShippedLayers("", false, true).equals("phobos"), "phobos.dll adds phobos");
        check(ModsCatalog.withShippedLayers("aresx", true, false).equals("aresx, ares"), "a substring is not a token");
        check(ModsCatalog.withShippedLayers("base", true, true).equals("base, ares, phobos"), "both DLLs are named");

        // Missing extension layers stay visible as warnings but do not disable a mod row.
        List<ModsCatalog.Entry> noPhobos = ModsCatalog.scan(root, null, true, false, false);
        ModsCatalog.Entry alphaOff = find(noPhobos, "Alpha");
        check(alphaOff != null && alphaOff.missing.size() == 1 && alphaOff.missing.get(0).equals("phobos"),
                "the missing Phobos layer is recorded for the warning");
        check(ModsCatalog.selectable(alphaOff), "a same-game mod remains selectable for compatibility testing");
        List<ModsCatalog.Entry> allLayers = ModsCatalog.scan(root, null, true, true, true);
        check(find(allLayers, "Delta").missing.isEmpty(), "an Ares mod runs with the Ares layer on");
        check(find(allLayers, "Golf").missing.isEmpty(), "an ares.dll mod runs with the Ares layer on");

        // The effective-state matrix (PLANTOMODS M0.2), the mirror of resolve_selection.
        ModsCatalog.Resolution noMod = ModsCatalog.resolve(false, "", true, true, true, true);
        check(!noMod.phobos && !noMod.ares && !noMod.refused(), "no mod: both layers off");
        ModsCatalog.Resolution bothOn = ModsCatalog.resolve(true, "", true, true, true, true);
        check(bothOn.phobos && bothOn.ares && !bothOn.refused(), "base-only mod: both layers on");
        ModsCatalog.Resolution phobosOff = ModsCatalog.resolve(true, "", true, true, false, true);
        check(!phobosOff.phobos && phobosOff.ares, "Phobos preference off: Phobos off, Ares on");
        ModsCatalog.Resolution aresOff = ModsCatalog.resolve(true, "", true, true, true, false);
        check(aresOff.phobos && !aresOff.ares, "Ares preference off: Phobos on, Ares off");
        ModsCatalog.Resolution bothOff = ModsCatalog.resolve(true, "", true, true, false, false);
        check(!bothOff.phobos && !bothOff.ares && !bothOff.refused(), "both preferences off: both off");
        ModsCatalog.Resolution needPhobosOff = ModsCatalog.resolve(true, "phobos", true, true, false, true);
        check(needPhobosOff.refused(), "a Phobos mod with Phobos off is refused");
        ModsCatalog.Resolution needAresOff = ModsCatalog.resolve(true, "ares", true, true, true, false);
        check(needAresOff.refused(), "an Ares mod with Ares off is refused");
        ModsCatalog.Resolution needAresAbsent = ModsCatalog.resolve(true, "ares", true, false, true, true);
        check(needAresAbsent.refused() && !needAresAbsent.ares, "an Ares mod in a Phobos-only build is refused");
        ModsCatalog.Resolution needBoth = ModsCatalog.resolve(true, "phobos, ares", true, true, true, true);
        check(!needBoth.refused() && needBoth.phobos && needBoth.ares, "both layers satisfy a mod needing both");
        ModsCatalog.Resolution needBothNoAres = ModsCatalog.resolve(true, "phobos, ares", true, true, true, false);
        check(needBothNoAres.refused(), "a mod needing both is refused with Ares off");
        ModsCatalog.Resolution ra2Host = ModsCatalog.resolve(true, "phobos", false, false, true, true);
        check(ra2Host.refused() && !ra2Host.phobos && !ra2Host.ares, "Red Alert 2 has neither layer, so a Phobos mod is refused");

        // The per-game mod choice (PLANTOMODS M2): a present key wins even when
        // empty; only a missing one migrates the legacy "mod".
        check(ModsCatalog.selection(true, "", "Old Mod").isEmpty(), "an explicit None is not overridden");
        check(ModsCatalog.selection(true, "New Mod", "Old Mod").equals("New Mod"), "a present key is the choice");
        check(ModsCatalog.selection(false, "", "Old Mod").equals("Old Mod"), "a missing key takes the legacy mod");
        check(ModsCatalog.selection(false, "", "").isEmpty(), "nothing to migrate stays None");

        // A manifest with no [Mod] section changes nothing.
        ModsCatalog.Entry empty = new ModsCatalog.Entry("Empty");
        ModsCatalog.parse("[Rules]\nName=Not this one\n", empty);
        check(empty.name.isEmpty(), "keys outside [Mod] are ignored");

        // An imported archive's name: the provider may report anything, but
        // only a plain, bounded .zip name is ever used (and it becomes the mod
        // folder's name).
        check(ModsCatalog.safeArchiveName("Mod.zip").equals("Mod.zip"), "a plain name is kept");
        check(ModsCatalog.safeArchiveName("../../etc/passwd").equals("passwd.zip"), "no path escapes the name");
        check(ModsCatalog.safeArchiveName("C:\\mods\\Mental Omega.zip").equals("Mental Omega.zip"), "a Windows path is cut");
        check(ModsCatalog.safeArchiveName(".hidden").equals("hidden.zip"), "never a hidden name");
        check(ModsCatalog.safeArchiveName("a\u0000b\nc:d*.zip").equals("abcd.zip"), "control and reserved characters are dropped");
        check(ModsCatalog.safeArchiveName("").equals("mod.zip"), "an empty name is still usable");
        check(ModsCatalog.safeArchiveName(null).equals("mod.zip"), "a missing name is still usable");
        check(ModsCatalog.safeArchiveName("x.rar").equals("x.rar.zip"), "only .zip is imported");
        check(ModsCatalog.safeArchiveName("x.ZIP").equals("x.ZIP"), "the .zip ending is any case");
        check(ModsCatalog.safeArchiveName(new String(new char[300]).replace('\0', 'a')).length() <= 104,
                "the name is bounded");

        // The mod startup section of a diagnostic report (the launcher's Share button):
        // the load order, the chosen mod and every folder, and never a full path.
        String startup = ModsCatalog.startupSummary("yr", "Alpha", yuri, 1, true, false, true, false);
        check(startup.contains("game=Yuri's Revenge (yr)"), "the startup names the game");
        check(startup.contains("1. base game: Yuri's Revenge"), "the base game is first");
        check(startup.contains("2. Phobos layer: on"), "the Phobos layer state");
        check(startup.contains("3. Ares layer: not in this build"), "an absent Ares layer is said");
        check(startup.contains("4. mod: Alpha Mod (folder Alpha, version 1.2)"), "the chosen mod, with its version");
        check(startup.contains("- Alpha [selected]"), "the chosen folder is marked");
        check(startup.contains("missing=none"), "nothing is missing for Alpha");
        check(startup.contains("pending mod archives (.zip): 1"), "the waiting archives");
        check(!startup.contains(root.getAbsolutePath()), "no full path is written");
        String vanilla = ModsCatalog.startupSummary("ra2", "", ra2, 0, true, true, false, false);
        check(vanilla.contains("game=Red Alert 2 (ra2)"), "the other game is named");
        check(vanilla.contains("mod: none (vanilla)"), "no mod is vanilla");
        check(vanilla.contains("extension layers: none (Yuri's Revenge only)"), "RA2 has no extension layers");
        String notFound = ModsCatalog.startupSummary("yr", "Nowhere", yuri, 0, true, true, true, true);
        check(notFound.contains("mod: 'Nowhere' (not found"), "a missing selection falls back to vanilla");
        check(notFound.contains("Ares layer: on"), "a present layer switched on is on");

        // Generic mod health audit (Wave 28): catches 0-byte/truncated MIXes, empty INI/MPMaps,
        // missing base prerequisites, and misplaced nested folders, while allowing intentional 0-byte stubs.
        File healthRoot = Files.createTempDirectory("ra2-health-test").toFile();
        File healthMods = dir(healthRoot, "Mods");
        File healthGame = Files.createTempDirectory("ra2-health-game").toFile();
        write(healthGame, "gamemd.exe", "MZ");
        write(healthGame, "ra2md.mix", "123456");

        // 1. Broken mod: 0-byte expandmd82.mix, intentional 0-byte movies01.mix, truncated expandmd80.mix,
        //    empty INI/MPMaps.ini, and missing RequiredFiles entry langmd.mix (DLLs ignored).
        File broken = dir(healthMods, "BrokenMod");
        write(broken, "mod.ini", "[Mod]\nName=Broken\n");
        write(broken, "expandmd82.mix", "");
        write(broken, "movies01.mix", "");
        // Unencrypted new-format MIX claiming count=1, dataSize=50MB but file is only 22 bytes.
        byte[] truncMix = new byte[22];
        truncMix[4] = 1; // count = 1
        truncMix[9] = 0x03; // dataSize = 0x03000000 (~50 MB)
        Files.write(new File(broken, "expandmd80.mix").toPath(), truncMix);
        // Valid small old-format MIX: count=1, dataSize=4, total = 6 + 12 + 4 = 22 bytes.
        byte[] goodMix = new byte[22];
        goodMix[0] = 1; goodMix[2] = 4;
        Files.write(new File(broken, "expandmd99.mix").toPath(), goodMix);
        File brokenIni = dir(broken, "INI");
        write(brokenIni, "MPMaps.ini", "");
        File brokenRes = dir(broken, "Resources");
        write(brokenRes, "ClientDefinitions.ini",
                "[Settings]\nMPMapsPath=INI/MPMaps.ini\nRequiredFiles=gamemd.exe,BINKW32.dll,ra2md.mix,langmd.mix\n");

        // 2. Misplaced nested mod folder (has .nomedia beside inner subfolder so realRoot cannot unwrap).
        File nested = dir(healthMods, "NestedMod");
        write(nested, ".nomedia", "");
        File inner = dir(nested, "InnerMod");
        Files.write(new File(inner, "expandmd01.mix").toPath(), goodMix);

        List<ModsCatalog.Entry> healthList = ModsCatalog.scan(healthRoot, healthGame, true, true, false);
        ModsCatalog.Entry brokenEntry = find(healthList, "BrokenMod");
        check(brokenEntry != null, "BrokenMod scanned");
        if (brokenEntry != null) {
            String joined = String.join(" | ", brokenEntry.issues);
            check(joined.contains("expandmd82.mix is empty"), "0-byte expandmd82.mix flagged: " + joined);
            check(!joined.contains("movies01.mix"), "intentional 0-byte movies01.mix ignored: " + joined);
            check(joined.contains("expandmd80.mix is truncated"), "truncated expandmd80.mix flagged: " + joined);
            check(!joined.contains("expandmd99.mix"), "valid expandmd99.mix clean: " + joined);
            check(joined.contains("MPMaps.ini is empty"), "0-byte MPMaps.ini flagged: " + joined);
            check(joined.contains("missing base file langmd.mix"), "missing langmd.mix flagged: " + joined);
            check(!joined.contains("BINKW32.dll"), "Windows DLL skipped: " + joined);
            check(!joined.contains("ra2md.mix"), "present ra2md.mix clean: " + joined);
        }
        ModsCatalog.Entry nestedEntry = find(healthList, "NestedMod");
        check(nestedEntry != null && nestedEntry.issues.size() == 1
                && nestedEntry.issues.get(0).contains("nested inside 'InnerMod/'"),
                "nested folder beside .nomedia flagged");
        String healthSummary = ModsCatalog.startupSummary("yr", "BrokenMod", healthList, 0, true, false, true, false);
        check(healthSummary.contains("issues="), "diagnostics startupSummary includes issues");
        check(!healthSummary.contains(healthRoot.getAbsolutePath()), "health summary leaks no full path");

        if (failures == 0) System.out.println("mods catalog (java): all checks passed");
        else {
            System.err.println(failures + " check(s) failed");
            System.exit(1);
        }
    }
}

