// SPDX-License-Identifier: GPL-3.0-or-later
// The mods the launcher offers (PLAN2.md section 6): what a Mods/<name> folder says
// about itself, which game it runs in, and whether this build provides what its
// Requires= lists.
//
// This is a small mirror of platform/sdl/mod_catalog.hpp, which stays the engine's
// authority: the game re-reads the same mod.ini at start and refuses a mod whose
// requirements the build lacks (main.cpp), so a mistake here can only hide or
// mislabel a row - it can never make an unsupported mod run.
package io.github.ra2native.RA2;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Locale;

final class ModsCatalog {

    // The extension layers this build can offer, as the build really defines
    // them (NativeCapabilities mirrors capabilities.hpp; the launcher passes the
    // values in, so this catalog has no boolean of its own - PLANTOMODS M0.1).
    // The launcher's switches decide whether an offered layer is on.
    static boolean phobosBuild = false;
    static boolean aresBuild = false;

    /** One Mods/<folder>. */
    static final class Entry {
        /** The folder's name: the value the settings store (the engine matches folders). */
        final String folder;
        // The [Mod] fields, empty when the mod.ini is absent or does not give them.
        String id = "";
        String name = "";
        String description = "";
        String version = "";
        String game = "";
        String requires = "";
        /** The requirement names this build does not provide (empty: it can run). */
        final List<String> missing = new ArrayList<>();
        /** File integrity / placement warnings (empty when healthy; never includes full paths). */
        final List<String> issues = new ArrayList<>();
        /** Whether the mod's Game= allows the game the list was asked about. */
        boolean runsHere = true;
        /** Whether Game= was a value the catalog understands (an unknown one runs nowhere). */
        boolean gameKnown = true;
        /** Whether Requires= names an extension layer, which is then switched on at start. */
        boolean needsLayer;
        /** The folder this entry was read from (null for a hand-made entry). */
        File path;

        Entry(String folder) { this.folder = folder; }

        /** The name shown: the mod.ini's Name=, else its Id=, else the folder's. */
        String title() { return !name.isEmpty() ? name : (!id.isEmpty() ? id : folder); }

        /** Whether the start of this mod needs the extension layer on (phobos/ares). */
        boolean needsExtension() { return needsLayer; }
    }

    private ModsCatalog() {}

    /**
     * Scans the Mods folder of the app's settings folder and of the game folder (the
     * engine's order: the first folder of a name wins), sorted by folder name.
     * `yuri` is the game the list is for; `phobos`/`ares` are the layers the launcher's
     * switches left on - a requirement they name counts as provided only when on.
     */
    static List<Entry> scan(File settingsDir, File gameDir, boolean yuri, boolean phobos, boolean ares) {
        List<Entry> out = new ArrayList<>();
        for (File root : new File[]{settingsDir, gameDir}) {
            if (root == null) continue;
            File mods = childNamed(root, "Mods");
            if (mods == null) continue;
            File[] children = mods.listFiles();
            if (children == null) continue;
            for (File child : children) {
                if (!child.isDirectory() || child.getName().startsWith(".")) continue;
                boolean listed = false;
                for (Entry e : out) listed = listed || e.folder.equalsIgnoreCase(child.getName());
                if (listed) continue;
                Entry entry = read(child, gameDir, phobos, ares);
                entry.gameKnown = knownGame(entry.game);
                entry.runsHere = runsIn(entry.game, yuri);
                out.add(entry);
            }
        }
        Collections.sort(out, (a, b) -> a.folder.compareToIgnoreCase(b.folder));
        return out;
    }

    /** How many .zip archives wait in the Mods folders: the game unpacks them at start. */
    static int pendingZips(File settingsDir, File gameDir) {
        int count = 0;
        for (File root : new File[]{settingsDir, gameDir}) {
            if (root == null) continue;
            File mods = childNamed(root, "Mods");
            File[] children = mods == null ? null : mods.listFiles();
            if (children == null) continue;
            for (File child : children)
                if (child.isFile() && child.getName().toLowerCase(Locale.ROOT).endsWith(".zip")) ++count;
        }
        return count;
    }

    /** Finds a child folder of `parent` by name in any case (Ares mods and the engine both use "Mods"). */
    static File childNamed(File parent, String name) {
        File[] children = parent == null ? null : parent.listFiles();
        if (children == null) return null;
        for (File child : children) if (child.getName().equalsIgnoreCase(name)) return child;
        return null;
    }

    /**
     * A safe file name for an imported archive, from whatever a content provider
     * reports as its display name: the last path component only, no control
     * characters or path/Windows-reserved characters, never a hidden name, a
     * bounded length and a .zip ending. The engine imports Mods/&lt;name&gt;.zip, so
     * this name also becomes the mod folder's name.
     */
    static String safeArchiveName(String shown) {
        String name = shown == null ? "" : shown;
        int slash = Math.max(name.lastIndexOf('/'), name.lastIndexOf('\\'));
        if (slash >= 0) name = name.substring(slash + 1);
        StringBuilder clean = new StringBuilder();
        for (int i = 0; i < name.length() && clean.length() < 100; ++i) {
            char c = name.charAt(i);
            if (c < 0x20 || c == 0x7F || c == ':' || c == '*' || c == '?' || c == '"' || c == '<'
                    || c == '>' || c == '|') continue;
            clean.append(c);
        }
        // A bounded name never ends inside a surrogate pair.
        if (clean.length() > 0 && Character.isHighSurrogate(clean.charAt(clean.length() - 1)))
            clean.setLength(clean.length() - 1);
        name = clean.toString().trim();
        while (name.startsWith(".")) name = name.substring(1);
        if (name.isEmpty()) name = "mod";
        if (!name.toLowerCase(Locale.ROOT).endsWith(".zip")) name += ".zip";
        return name;
    }

    /**
     * The mod startup section of a diagnostic report: what the engine applies at start
     * (the base game, the extension layers, the chosen mod), every folder the launcher
     * found in the engine's order, and how many archives wait. Plain text and no Android
     * APIs, so tests/ModsCatalogTest.java checks it and the launcher's Share button puts
     * it in the exported archive. Only names and manifest fields are written, never a
     * full path.
     */
    static String startupSummary(String game, String selectedFolder, List<Entry> mods, int pendingZips,
                                 boolean phobosBuild, boolean aresBuild,
                                 boolean phobosOn, boolean aresOn) {
        boolean yuri = "yr".equalsIgnoreCase(game);
        String gameName = yuri ? "Yuri's Revenge" : "Red Alert 2";
        String selected = selectedFolder == null ? "" : selectedFolder;
        Entry chosen = null;
        for (Entry entry : mods) if (entry.folder.equalsIgnoreCase(selected)) chosen = entry;
        StringBuilder text = new StringBuilder();
        text.append("--- mod startup ---\n");
        text.append("game=").append(gameName).append(" (").append(yuri ? "yr" : "ra2").append(")\n");
        text.append("load order (what the engine applies at start):\n");
        int step = 1;
        text.append("  ").append(step++).append(". base game: ").append(gameName).append('\n');
        if (yuri) {
            text.append("  ").append(step++).append(". Phobos layer: ")
                    .append(layerState(phobosBuild, phobosOn)).append('\n');
            text.append("  ").append(step++).append(". Ares layer: ")
                    .append(layerState(aresBuild, aresOn)).append('\n');
        } else {
            text.append("  ").append(step++).append(". extension layers: none (Yuri's Revenge only)\n");
        }
        if (selected.isEmpty()) {
            text.append("  ").append(step).append(". mod: none (vanilla)\n");
        } else if (chosen != null) {
            text.append("  ").append(step).append(". mod: ").append(chosen.title())
                    .append(" (folder ").append(chosen.folder)
                    .append(", version ").append(chosen.version.isEmpty() ? "unknown" : chosen.version)
                    .append(")\n");
        } else {
            text.append("  ").append(step).append(". mod: '").append(selected)
                    .append("' (not found in the Mods folders: the start falls back to vanilla)\n");
        }
        text.append("mods found (").append(mods.size()).append(", the engine's order):\n");
        if (mods.isEmpty()) text.append("  (none)\n");
        for (Entry entry : mods) {
            boolean isChosen = !selected.isEmpty() && entry.folder.equalsIgnoreCase(selected);
            text.append("  - ").append(entry.folder).append(isChosen ? " [selected]" : "")
                    .append(" name=").append(entry.title())
                    .append(" game=").append(entry.game.isEmpty() ? "both" : entry.game)
                    .append(" version=").append(entry.version.isEmpty() ? "-" : entry.version)
                    .append(" requires=").append(entry.requires.isEmpty() ? "-" : entry.requires)
                    .append(" needs_layer=").append(entry.needsExtension() ? "yes" : "no")
                    .append(" runs_here=").append(entry.runsHere ? "yes" : "no")
                    .append(" missing=").append(entry.missing.isEmpty() ? "none" : joinNames(entry.missing));
            if (!entry.issues.isEmpty()) {
                text.append(" issues=").append(joinNames(entry.issues));
            }
            text.append('\n');
        }
        text.append("pending mod archives (.zip): ").append(pendingZips).append('\n');
        return text.toString();
    }

    private static String layerState(boolean inBuild, boolean on) {
        return !inBuild ? "not in this build" : (on ? "on" : "off");
    }

    private static String joinNames(List<String> names) {
        StringBuilder text = new StringBuilder();
        for (String name : names) text.append(text.length() == 0 ? "" : ", ").append(name);
        return text.toString();
    }

    private static Entry read(File folder, File gameDir, boolean phobos, boolean ares) {
        Entry entry = new Entry(folder.getName());
        entry.path = folder;
        File root = realRoot(folder);
        File ini = childNamed(root, "mod.ini");
        if (ini != null && ini.isFile()) parse(readText(ini), entry);
        // A mod that ships Ares's or Phobos's DLL really needs that layer (the
        // Ares mods' mod.ini only says Requires=base): name it, so it is never
        // applied silently without it. Only the file names are checked - the
        // Windows DLL is never loaded - and a missing or invalid manifest does
        // not hide them (PLANTOMODS M2; mod_import.cpp's mod_info does the same).
        entry.requires = withShippedLayers(entry.requires,
                containsAnyCase(root, "ares.dll"), containsAnyCase(root, "phobos.dll"));
        entry.needsLayer = names(entry.requires, "phobos") || names(entry.requires, "ares");
        for (String name : requirementNames(entry.requires)) if (!offered(name, phobos, ares)) entry.missing.add(name);
        auditHealth(entry, root, gameDir);
        return entry;
    }

    /** Known intentional 0-byte stub overrides mods ship to silence stock archives. */
    private static boolean isIntentionalZeroMix(String lowerName) {
        return lowerName.equals("movies01.mix") || lowerName.equals("movmd03.mix")
                || lowerName.equals("maps01.mix") || lowerName.equals("mapsmd03.mix")
                || lowerName.equals("multi.mix") || lowerName.equals("multimd.mix")
                || lowerName.equals("cache.mix") || lowerName.equals("cachemd.mix")
                || lowerName.equals("local.mix") || lowerName.equals("localmd.mix")
                || lowerName.equals("ra2.mix") || lowerName.equals("ra2md.mix")
                || lowerName.equals("language.mix") || lowerName.equals("langmd.mix");
    }

    private static boolean isModPayloadFile(String lowerName) {
        if (lowerName.equals("mod.ini")) return false;
        return lowerName.endsWith(".mix") || lowerName.endsWith(".ini") || lowerName.endsWith(".csf");
    }

    private static boolean dirHasModPayload(File dir) {
        File[] children = dir == null ? null : dir.listFiles();
        if (children == null) return false;
        for (File f : children) {
            String low = f.getName().toLowerCase(Locale.ROOT);
            if (f.isFile() && isModPayloadFile(low)) return true;
            if (f.isDirectory() && (low.equals("ini") || low.equals("resources"))) return true;
        }
        return false;
    }

    /** Resolves a relative slash-separated path under `root` case-insensitively. */
    private static File resolveRelativeAnyCase(File root, String rel) {
        if (root == null || rel == null || rel.isEmpty()) return null;
        String norm = rel.replace('\\', '/');
        File cur = root;
        for (String part : norm.split("/")) {
            String p = part.trim();
            if (p.isEmpty() || p.equals(".")) continue;
            if (p.equals("..")) return null;
            cur = childNamed(cur, p);
            if (cur == null) return null;
        }
        return cur;
    }

    /** Checks a single unencrypted MIX archive header for obvious truncation/corruption. */
    static String inspectMixFile(File file) {
        if (file == null || !file.isFile()) return null;
        String name = file.getName();
        String low = name.toLowerCase(Locale.ROOT);
        long len = file.length();
        if (len == 0) {
            return isIntentionalZeroMix(low) ? null : (name + " is empty (0 B)");
        }
        if (len < 6) {
            return name + " is truncated (" + len + " B)";
        }
        byte[] hdr = new byte[10];
        int n = 0;
        try (FileInputStream in = new FileInputStream(file)) {
            while (n < hdr.length) {
                int r = in.read(hdr, n, hdr.length - n);
                if (r < 0) break;
                n += r;
            }
        } catch (IOException ignored) {
            return null;
        }
        if (n < 6) return name + " is truncated";
        int first = (hdr[0] & 0xFF) | ((hdr[1] & 0xFF) << 8);
        long count;
        long dataSize;
        long hdrEnd;
        if (first == 0) {
            if (n < 10) return name + " is truncated";
            long flags = (hdr[0] & 0xFFL) | ((hdr[1] & 0xFFL) << 8)
                    | ((hdr[2] & 0xFFL) << 16) | ((hdr[3] & 0xFFL) << 24);
            if ((flags & 0x00020000L) != 0) return null; // encrypted MIX: header cannot be read plaintext
            count = (hdr[4] & 0xFFL) | ((hdr[5] & 0xFFL) << 8);
            dataSize = (hdr[6] & 0xFFL) | ((hdr[7] & 0xFFL) << 8)
                    | ((hdr[8] & 0xFFL) << 16) | ((hdr[9] & 0xFFL) << 24);
            hdrEnd = 10L + count * 12L;
        } else {
            count = first;
            dataSize = (hdr[2] & 0xFFL) | ((hdr[3] & 0xFFL) << 8)
                    | ((hdr[4] & 0xFFL) << 16) | ((hdr[5] & 0xFFL) << 24);
            hdrEnd = 6L + count * 12L;
        }
        if (count == 0 || hdrEnd > len) {
            return name + " has a corrupt or truncated MIX header";
        }
        long expected = hdrEnd + dataSize;
        // Allow small XCC Mixer compaction slack (<1 MB and >=95% present) while flagging partial transfers.
        if (expected > len + 1024L * 1024L && len * 100L < expected * 95L) {
            long gotMb = len / (1024L * 1024L);
            long expMb = expected / (1024L * 1024L);
            return name + " is truncated (" + gotMb + " MB of " + expMb + " MB)";
        }
        return null;
    }

    /**
     * Generic mod file health audit (no Android APIs, no full paths): flags empty/truncated
     * .mix archives, misplaced nested folders (e.g. alongside .nomedia), empty INI/MPMaps files,
     * and missing base-game files listed in ClientDefinitions.ini RequiredFiles=.
     */
    static void auditHealth(Entry entry, File root, File gameDir) {
        if (entry == null || root == null || !root.isDirectory()) return;
        File[] children = root.listFiles();
        if (children == null) return;

        boolean hasPayload = false;
        File nestedCandidate = null;
        int mixIssues = 0;
        for (File f : children) {
            String name = f.getName();
            if (name.startsWith(".")) continue;
            String low = name.toLowerCase(Locale.ROOT);
            if (f.isFile()) {
                if (isModPayloadFile(low)) hasPayload = true;
                if (low.endsWith(".mix")) {
                    String err = inspectMixFile(f);
                    if (err != null) {
                        if (mixIssues < 4) entry.issues.add(err);
                        ++mixIssues;
                    }
                }
            } else if (f.isDirectory()) {
                if (low.equals("ini") || low.equals("resources")) hasPayload = true;
                if (nestedCandidate == null && dirHasModPayload(f)) nestedCandidate = f;
            }
        }
        if (mixIssues > 4) {
            entry.issues.add((mixIssues - 4) + " more .mix file issue(s)");
        }
        if (!hasPayload && nestedCandidate != null) {
            entry.issues.add("mod files are nested inside '" + nestedCandidate.getName() + "/'");
            return;
        }

        // Check INI/ for 0-byte .ini files (e.g. truncated MPMaps.ini / SPMaps.ini).
        File iniDir = childNamed(root, "INI");
        if (iniDir != null && iniDir.isDirectory()) {
            File[] iniFiles = iniDir.listFiles();
            if (iniFiles != null) {
                int emptyInis = 0;
                for (File f : iniFiles) {
                    if (f.isFile() && f.getName().toLowerCase(Locale.ROOT).endsWith(".ini") && f.length() == 0) {
                        if (emptyInis < 2) entry.issues.add("INI/" + f.getName() + " is empty (0 B)");
                        ++emptyInis;
                    }
                }
                if (emptyInis > 2) entry.issues.add((emptyInis - 2) + " more empty INI file(s)");
            }
        }

        // Check CnCNet ClientDefinitions.ini [Settings] MPMapsPath= and RequiredFiles=.
        File clientDefs = resolveRelativeAnyCase(root, "Resources/ClientDefinitions.ini");
        if (clientDefs != null && clientDefs.isFile()) {
            String text = readText(clientDefs);
            String mpMaps = readIniValue(text, "Settings", "MPMapsPath");
            if (mpMaps.isEmpty()) mpMaps = "INI/MPMaps.ini";
            File mpFile = resolveRelativeAnyCase(root, mpMaps);
            if (mpFile == null || !mpFile.isFile()) {
                entry.issues.add("missing client maps list (" + mpMaps + ")");
            } else if (mpFile.length() == 0) {
                // Only add if INI/ check didn't already report this exact file.
                String already = "INI/" + mpFile.getName() + " is empty (0 B)";
                if (!entry.issues.contains(already)) {
                    entry.issues.add(mpMaps + " is empty (0 B)");
                }
            }
            if (gameDir != null && gameDir.isDirectory()) {
                String req = readIniValue(text, "Settings", "RequiredFiles");
                if (!req.isEmpty()) {
                    int missingReq = 0;
                    for (String part : req.split(",")) {
                        String reqName = part.trim();
                        if (reqName.isEmpty()) continue;
                        String lowReq = reqName.toLowerCase(Locale.ROOT);
                        if (lowReq.endsWith(".dll")) continue; // Windows-only DLLs not needed on Android
                        File inGame = childNamed(gameDir, reqName);
                        File inMod = childNamed(root, reqName);
                        boolean ok = (inGame != null && inGame.isFile() && inGame.length() > 0)
                                || (inMod != null && inMod.isFile() && inMod.length() > 0);
                        if (!ok) {
                            if (missingReq < 2) entry.issues.add("missing base file " + reqName);
                            ++missingReq;
                        }
                    }
                    if (missingReq > 2) entry.issues.add((missingReq - 2) + " more missing base file(s)");
                }
            }
        }
    }

    private static String readIniValue(String text, String targetSection, String targetKey) {
        if (text == null || text.isEmpty()) return "";
        String section = "";
        for (String raw : text.split("\r?\n")) {
            String line = raw;
            if (!line.isEmpty() && line.charAt(0) == '\uFEFF') line = line.substring(1);
            int semi = line.indexOf(';');
            if (semi >= 0) line = line.substring(0, semi);
            line = line.trim();
            if (line.isEmpty()) continue;
            if (line.startsWith("[") && line.endsWith("]")) {
                section = line.substring(1, line.length() - 1).trim();
                continue;
            }
            if (!section.equalsIgnoreCase(targetSection)) continue;
            int eq = line.indexOf('=');
            if (eq <= 0) continue;
            String key = line.substring(0, eq).trim();
            if (key.equalsIgnoreCase(targetKey)) return line.substring(eq + 1).trim();
        }
        return "";
    }

    /**
     * Requires= with the layers a mod's own shipped DLLs name added (the mirror
     * of mod_catalog.hpp's with_shipped_layers): exact tokens, so "aresx" is not
     * "ares".
     */
    static String withShippedLayers(String requires, boolean hasAresDll, boolean hasPhobosDll) {
        if (hasAresDll && !names(requires, "ares")) requires += (requires.isEmpty() ? "" : ", ") + "ares";
        if (hasPhobosDll && !names(requires, "phobos")) requires += (requires.isEmpty() ? "" : ", ") + "phobos";
        return requires;
    }

    /** Whether the folder holds an entry of this name in any case (a file or a folder). */
    private static boolean containsAnyCase(File folder, String name) {
        File[] children = folder == null ? null : folder.listFiles();
        if (children == null) return false;
        for (File child : children) if (child.getName().equalsIgnoreCase(name)) return true;
        return false;
    }

    /**
     * The real root of an unpacked mod: the folder itself, or the single folder it
     * holds (an archive zipped with its folder inside), up to three levels - the
     * engine's mod_root_of.
     */
    private static File realRoot(File folder) {
        File root = folder;
        for (int depth = 0; depth < 3; ++depth) {
            File[] children = root.listFiles();
            if (children == null || children.length != 1 || !children[0].isDirectory()) break;
            root = children[0];
        }
        return root;
    }

    /**
     * Reads [Mod] of a mod.ini's text into `entry`: Id, Name, Description, Version,
     * Game, Requires. The same rules as mod_catalog.hpp's parse_manifest: UTF-8 BOM
     * skipped, ';' and '#' lines ignored, keys matched in any case, values trimmed.
     * Returns whether any [Mod] key was found (without a manifest the engine leaves
     * the mod's requirements alone).
     */
    static boolean parse(String text, Entry entry) {
        boolean inMod = false, found = false;
        if (!text.isEmpty() && text.charAt(0) == '\uFEFF') text = text.substring(1);
        for (String raw : text.split("\n")) {
            String line = raw.trim();
            if (line.isEmpty() || line.charAt(0) == ';' || line.charAt(0) == '#') continue;
            if (line.charAt(0) == '[') {
                inMod = line.equalsIgnoreCase("[Mod]");
                continue;
            }
            int equals = line.indexOf('=');
            if (!inMod || equals < 0) continue;
            String key = line.substring(0, equals).trim();
            String value = line.substring(equals + 1).trim();
            if (value.isEmpty()) continue;
            if (key.equalsIgnoreCase("Id")) { entry.id = value; found = true; }
            else if (key.equalsIgnoreCase("Name")) { entry.name = value; found = true; }
            else if (key.equalsIgnoreCase("Description")) { entry.description = value; found = true; }
            else if (key.equalsIgnoreCase("Version")) { entry.version = value; found = true; }
            else if (key.equalsIgnoreCase("Game")) { entry.game = value; found = true; }
            else if (key.equalsIgnoreCase("Requires")) { entry.requires = value; found = true; }
        }
        return found;
    }

    /** The game a mod's Game= names, the engine's runs_in_game: empty or "both" runs in either,
     *  yr/yuri and ra2 are exact, an unknown value allows neither (PLANTOMODS M2). */
    private static boolean runsIn(String game, boolean yuri) {
        if (!knownGame(game)) return false;
        String g = game.trim();
        if (g.isEmpty() || g.equalsIgnoreCase("both")) return true;
        if (g.equalsIgnoreCase("yr") || g.equalsIgnoreCase("yuri")) return yuri;
        return !yuri;   // ra2
    }

    /** Whether a Game= value is one the catalog understands (mod_catalog.hpp's known_game). */
    static boolean knownGame(String game) {
        String g = game == null ? "" : game.trim();
        return g.isEmpty() || g.equalsIgnoreCase("both") || g.equalsIgnoreCase("ra2")
                || g.equalsIgnoreCase("yr") || g.equalsIgnoreCase("yuri");
    }

    /** Whether `list` (comma separated) has the entry `name`, matched in any case. */
    private static boolean names(String list, String name) {
        for (String item : requirementNames(list)) if (item.equalsIgnoreCase(name)) return true;
        return false;
    }

    /** The non-empty, trimmed names of a Requires= list. */
    static List<String> requirementNames(String list) {
        List<String> names = new ArrayList<>();
        if (list == null) return names;
        for (String part : list.split(",")) {
            String name = part.trim();
            if (!name.isEmpty()) names.add(name);
        }
        return names;
    }

    /** Whether the layers left on provide a Requires= name (the game itself always is). */
    static boolean offered(String name, boolean phobos, boolean ares) {
        if (name.equalsIgnoreCase("base")) return true;
        return (name.equalsIgnoreCase("phobos") && phobos) || (name.equalsIgnoreCase("ares") && ares);
    }

    /**
     * The per-game mod choice (PLANTOMODS M2; the mirror of mod_catalog.hpp's
     * selection): a key present in the settings file - even with an empty value -
     * is the user's choice (empty is None); only a missing key falls back to the
     * legacy single "mod". The launcher saves the result, so a stale legacy key
     * can never override an explicit None.
     */
    static String selection(boolean keyPresent, String current, String legacy) {
        return keyPresent ? current : legacy;
    }

    /** The effective per-run state; the mirror of mod_catalog.hpp's resolve_selection. */
    static final class Resolution {
        boolean phobos;
        boolean ares;
        final List<String> missing = new ArrayList<>();
        boolean refused() { return !missing.isEmpty(); }
    }

    /** Only a mismatched or invalid Game= blocks launching a discovered mod.
     * Missing extension behavior is kept as a warning so users can test partial support. */
    static boolean selectable(Entry entry) { return entry != null && entry.runsHere; }

    /**
     * The effective layer state for one start: no mod means both layers off; a
     * mod turns on each layer the build has and whose switch is on; a requirement
     * the effective layers do not cover are recorded for the launch warning.
     */
    static Resolution resolve(boolean hasMod, String requires, boolean availablePhobos,
                              boolean availableAres, boolean preferPhobos, boolean preferAres) {
        Resolution state = new Resolution();
        if (!hasMod) return state;
        state.phobos = availablePhobos && preferPhobos;
        state.ares = availableAres && preferAres;
        for (String name : requirementNames(requires))
            if (!offered(name, state.phobos, state.ares)) state.missing.add(name);
        return state;
    }

    /**
     * Whether the launcher may remove a folder: a real directory directly in a Mods
     * folder, whose canonical parent is exactly that folder (a link or a path
     * outside never qualifies). The base game and the saves never do either
     * (PLANTOMODS M2: removal only touches managed mod data).
     */
    static boolean removable(File target) {
        if (target == null || !target.isDirectory()) return false;
        File parent = target.getParentFile();
        if (parent == null || !parent.getName().equalsIgnoreCase("Mods")) return false;
        try {
            Path child = target.getCanonicalFile().toPath();
            Path root = parent.getCanonicalFile().toPath();
            return child.getParent() != null && child.getParent().equals(root);
        } catch (IOException e) {
            return false;
        }
    }

    private static String readText(File file) {
        try (FileInputStream in = new FileInputStream(file)) {
            byte[] buffer = new byte[(int) Math.min(file.length(), 1 << 20)];
            int n = in.read(buffer);
            return new String(buffer, 0, Math.max(n, 0), StandardCharsets.UTF_8);
        } catch (Exception e) {
            return "";
        }
    }
}
