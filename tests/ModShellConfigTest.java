// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.ra2native.RA2;

import java.io.File;
import java.io.FileOutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.LinkedHashMap;
import java.util.Map;

/** Pure JVM host test for ModShellConfig (run in Android CI alongside ModsCatalogTest). */
public final class ModShellConfigTest {
    private static final byte[] PNG_SIG = new byte[]{
            (byte) 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0, 0, 0, 0
    };

    private static void writeText(File f, String s) throws Exception {
        f.getParentFile().mkdirs();
        try (FileOutputStream out = new FileOutputStream(f)) {
            out.write(s.getBytes(StandardCharsets.UTF_8));
        }
    }

    private static void writePng(File f) throws Exception {
        f.getParentFile().mkdirs();
        try (FileOutputStream out = new FileOutputStream(f)) {
            out.write(PNG_SIG);
        }
    }

    private static void check(boolean cond, String msg) {
        if (!cond) throw new AssertionError(msg);
    }

    public static void main(String[] args) throws Exception {
        File tmp = Files.createTempDirectory("modshelltest").toFile();
        try {
            check(!ModShellConfig.hasShellData(tmp), "empty dir has no shell data");

            writeText(new File(tmp, "Resources/ClientDefinitions.ini"),
                    "[Themes]\n0=TestMod,MyTheme\\\n"
                            + "[Settings]\nLongGameName=Test Mod Enhanced\nMPMapsPath=INI/MPMaps.ini\n"
                            + "LongSupportURL=https://example.com/support\nChangelogURL=https://example.com/log\n");
            writeText(new File(tmp, "Resources/GlobalThemeSettings.ini"),
                    "[General]\nAltUIBackgroundColor=10,12,14\nPanelBorderColor=150,150,150\n"
                            + "WindowBorderColor=100,100,100\nUILabelColor=0,200,0\n");
            writeText(new File(tmp, "Resources/MyTheme/DTACnCNetClient.ini"),
                    "[General]\nAltUIBackgroundColor=20,24,28,255\nWindowBorderColor=255,40,40\n"
                            + "UILabelColor=255,255,240\n");
            writeText(new File(tmp, "Resources/MyTheme/MainMenu.ini"),
                    "[btnSkirmish]\nIdleTexture=MainMenu/skirmish.png\nHoverTexture=MainMenu/skirmish_c.png\n"
                            + "[btnLan]\nIdleTexture=MainMenu/lan.png\n"
                            + "[btnExtras]\nIdleTexture=MainMenu/extras.png\n"
                            + "[btnDiscord]\nURL=https://example.com/discord\n"
                            + "[btnOptions]\nText=Options\nIdleTexture=MainMenu/button.png\n");
            writePng(new File(tmp, "Resources/MyTheme/MainMenu/mainmenubg.png"));
            writePng(new File(tmp, "Resources/MyTheme/gamelobbybg.png"));
            writePng(new File(tmp, "Resources/MyTheme/optionsbg.png"));
            writeText(new File(tmp, "Resources/MyTheme/MainMenuTheme.ogg"), "OGG");
            writeText(new File(tmp, "Resources/MyTheme/button.wav"), "WAV");
            writeText(new File(tmp, "Resources/MyTheme/checkbox.wav"), "WAV");
            writeText(new File(tmp, "Resources/return.wav"), "WAV");
            writePng(new File(tmp, "Resources/MyTheme/MainMenu/skirmish.png"));
            writePng(new File(tmp, "Resources/MyTheme/MainMenu/skirmish_c.png"));
            writePng(new File(tmp, "Resources/MyTheme/MainMenu/lan.png"));
            writePng(new File(tmp, "Resources/MyTheme/MainMenu/extras.png"));
            writePng(new File(tmp, "Resources/MyTheme/MainMenu/button.png"));
            writePng(new File(tmp, "Resources/MyTheme/MainMenu/back.png"));
            writePng(new File(tmp, "Resources/MyTheme/alphaicon.png"));
            writePng(new File(tmp, "Resources/gammaicon.png"));
            writePng(new File(tmp, "Resources/MyTheme/randomicon.png"));

            writeText(new File(tmp, "Resources/GameOptions.ini"),
                    "[General]\nSides=Alpha,Beta,Gamma\nInternalSideIndices=0,3,11\n"
                            + "[MPColors]\nCrimson=255,0,0,7\nAzure=0,128,255,13\n"
                            + "[SkirmishLobby]\nCheckBoxes=chkShortGame,chkMultiEng\n"
                            + "DropDowns=cmbCredits,cmbTechMode\n"
                            + "[chkMultiEng]\nText=Multi Engineer\nChecked=yes\nCustomIniPath=INI/Game Options/MultiEng.ini\n"
                            + "[cmbTechMode]\nDataWriteMode=MapCode\nToolTip=Tech Mode\nItems=Default.ini,High.ini\nDefaultIndex=1\n");

            writeText(new File(tmp, "INI/MPMaps.ini"),
                    "[GameModes]\n0=Standard\n1=Meatgrinder\n2=Co-Op Campaign\n"
                            + "[MultiMaps]\n0=Maps/Alpha.map\n1=Maps/Missing.map\n"
                            + "[Maps/Alpha.map]\nDescription=Alpha Arena\nMaxPlayers=4\nAuthor=Tester\nGameModes=Standard,Meatgrinder\n"
                            + "Size=0,0,92,94\nLocalSize=2,4,88,88\nWaypoint0=117052\nWaypoint1=129064\n");
            writeText(new File(tmp, "Maps/Alpha.map"), "[Basic]\nName=Alpha\n");
            writePng(new File(tmp, "Maps/Alpha.png"));

            check(ModShellConfig.hasShellData(tmp), "mod with ClientDefinitions has shell data");
            ModShellConfig cfg = ModShellConfig.load(tmp, "Fallback");
            check(cfg.title.equals("Test Mod Enhanced"), "LongGameName parsed");
            check(cfg.bgColor == 0x14181C, "RGBA AltUIBackgroundColor parsed");
            check(cfg.panelBorderColor == 0x969696, "Global PanelBorderColor inherited");
            check(cfg.windowBorderColor == 0xFF2828, "Theme WindowBorderColor overridden");
            check(cfg.labelColor == 0xFFFFF0, "Theme UILabelColor overridden");
            check(cfg.mainMenuBg != null && cfg.lobbyBg != null, "backgrounds resolved");
            check(cfg.optionsBg != null, "optionsbg resolved");
            check(cfg.menuMusic != null, "menuMusic resolved");
            check(cfg.sfxButton != null && cfg.sfxCheckbox != null && cfg.sfxReturn != null, "UI SFX resolved");
            check(cfg.skirmishIdle != null && cfg.backIdle != null, "self-labeled buttons resolved");
            check(cfg.lanIdle != null && cfg.extrasIdle != null, "LAN & Extras custom buttons resolved");
            check(cfg.modLinks.size() == 3, "mod links parsed from MainMenu.ini and ClientDefinitions.ini: " + cfg.modLinks.size());
            check(cfg.optionsIdle == null, "blank frame with Text= rejected as self-labeled");
            check(cfg.buttonFrameIdle != null, "blank frame resolved separately");
            check(cfg.sides.size() == 3 && cfg.sides.get(2).internalIndex == 11, "sides + internal indices parsed");
            check(cfg.randomSideIcon != null, "randomicon.png resolved");
            check(cfg.sides.get(0).iconPng != null, "theme side icon resolved");
            check(cfg.sides.get(1).iconPng == null, "missing side icon is null");
            check(cfg.sides.get(2).iconPng != null, "shared Resources side icon resolved");
            check(cfg.colors.size() == 2 && cfg.colors.get(1).gameIndex == 13, "colors parsed");
            check(cfg.checkOptions.size() == 1 && cfg.checkOptions.get(0).id.equals("chkMultiEng"), "dynamic check filtered");
            check(cfg.dropDownOptions.size() == 1 && cfg.dropDownOptions.get(0).defaultIndex == 1, "dynamic dropdown parsed");
            check(cfg.gameModes.size() == 3 && cfg.gameModes.get(0).equals("All Maps")
                    && cfg.gameModes.contains("Standard") && cfg.gameModes.contains("Meatgrinder"),
                    "All Maps + non-coop modes collected");
            check(cfg.maps.size() == 1 && cfg.maps.get(0).maxPlayers == 4 && cfg.maps.get(0).previewPng != null, "maps + preview parsed");
            check(cfg.maps.get(0).waypointCount == 2
                    && !Float.isNaN(cfg.maps.get(0).waypointU[0])
                    && cfg.maps.get(0).waypointU[0] >= 0f && cfg.maps.get(0).waypointU[0] <= 1f,
                    "waypoints projected onto preview");

            // Test mod with NO [GameModes] section (e.g. Rise of the East style)
            File tmp2 = Files.createTempDirectory("modshelltest2").toFile();
            try {
                writeText(new File(tmp2, "INI/MPMaps.ini"),
                        "[MultiMaps]\n0=Maps/Test/battle_arena\n"
                                + "[Maps/Test/battle_arena]\nDescription=Battle Arena\nMaxPlayers=2\nGameModes=Battle,Competitive\n");
                writeText(new File(tmp2, "maps/test/battle_arena.map"), "[Basic]\nName=Battle Arena\n");
                ModShellConfig cfg2 = ModShellConfig.load(tmp2, "NoModesMod");
                check(cfg2.maps.size() == 1, "extensionless case-insensitive map resolved");
                check(cfg2.gameModes.size() == 3
                        && cfg2.gameModes.get(0).equals("All Maps")
                        && cfg2.gameModes.contains("Battle")
                        && cfg2.gameModes.contains("Competitive"),
                        "modes synthesized from maps when [GameModes] missing: " + cfg2.gameModes);
            } finally {
                deleteRec(tmp2);
            }

            ModShellConfig.LaunchRequest req = new ModShellConfig.LaunchRequest();
            req.mapPath = "Maps/Alpha.map";
            req.playerSide = 11;
            req.playerColor = 13;
            req.playerColorName = "Azure";
            req.mpColorCount = 15;
            req.credits = 15000;
            req.aiDiff[1] = 2;
            req.aiColor[1] = 7;
            req.aiColorName[1] = "Crimson";
            String ini = ModShellConfig.formatLaunchIni(req);
            check(ini.contains("map=Maps/Alpha.map\n"), "launch ini has map");
            check(ini.contains("player_side=11\n"), "launch ini has player_side");
            check(ini.contains("player_color_name=Azure\n"), "launch ini has player_color_name");
            check(ini.contains("mp_color_count=15\n"), "launch ini has mp_color_count");
            check(ini.contains("credits=15000\n"), "launch ini has credits");
            check(ini.contains("ai1_diff=2\n"), "launch ini has ai1_diff");
            check(ini.contains("ai1_color_name=Crimson\n"), "launch ini has ai1_color_name");

            // Test BattleFSFileName campaign parsing and DTACnCNetClient.ini MainMenuTheme resolution
            File tmp3 = Files.createTempDirectory("modshelltest3").toFile();
            try {
                writeText(new File(tmp3, "Resources/ClientDefinitions.ini"),
                        "[Themes]\n0=CampMod,T/\n[Settings]\nBattleFSFileName=SPMaps.ini\n");
                writeText(new File(tmp3, "Resources/T/DTACnCNetClient.ini"),
                        "[General]\nMainMenuTheme=T/CustomTheme\n");
                writeText(new File(tmp3, "Resources/T/CustomTheme.ogg"), new String(new byte[2048], StandardCharsets.ISO_8859_1));
                writeText(new File(tmp3, "INI/SPMaps.ini"),
                        "[HDR]\nDescription=--- Act One ---\n"
                                + "[SEP]\nDescription=------\n"
                                + "[M1]\nScenario=M1.MAP\nSide=0\nSideName=Allies\nDescription=Mission 1\nLongDescription=Line A@Line B\n"
                                + "[M2]\nScenario=M2.MAP\nEnabled=false\nDescription=Disabled Mission\n"
                                + "[Battles]\n0=HDR\n1=SEP\n2=M1\n3=M2\n");
                ModShellConfig cfg3 = ModShellConfig.load(tmp3, "CampMod");
                check(cfg3.menuMusic != null && cfg3.menuMusic.getName().equals("CustomTheme.ogg"),
                        "MainMenuTheme resolved playable .ogg");
                check(cfg3.campaigns.size() == 2
                        && cfg3.campaigns.get(0).isHeader
                        && !cfg3.campaigns.get(1).isHeader
                        && cfg3.campaigns.get(1).scenario.equals("M1.MAP")
                        && cfg3.campaigns.get(1).description.equals("Line A\nLine B"),
                        "Campaign entries parsed cleanly: " + cfg3.campaigns.size());
            } finally {
                deleteRec(tmp3);
            }

            Map<String, String> opts = new LinkedHashMap<>();
            opts.put("chkMultiEng", "true");
            opts.put("cmbTechMode", "1");
            check(ModShellConfig.formatGameOptionsEnv(opts).equals("chkMultiEng=true,cmbTechMode=1"), "env formatted");

            // Test patchIniSection updates existing keys, adds missing keys/sections, preserves others
            File iniFile = new File(tmp, "RA2MD.ini");
            writeText(iniFile, "[Video]\nScreenWidth=1280\n[Sound]\nScoreVolume=0.50\n");
            Map<String, Map<String, String>> patch = new LinkedHashMap<>();
            Map<String, String> snd = new LinkedHashMap<>();
            snd.put("ScoreVolume", "0.80");
            snd.put("SoundVolume", "0.70");
            patch.put("Sound", snd);
            Map<String, String> opt = new LinkedHashMap<>();
            opt.put("ScrollRate", "4");
            patch.put("Options", opt);
            check(ModShellConfig.patchIniSection(iniFile, patch), "patchIniSection succeeded");
            ModShellConfig.IniDoc patched = ModShellConfig.readIni(iniFile);
            check(patched.get("Video", "ScreenWidth", "").equals("1280"), "unrelated section preserved");
            check(patched.get("Sound", "ScoreVolume", "").equals("0.80"), "existing key updated");
            check(patched.get("Sound", "SoundVolume", "").equals("0.70"), "missing key added");
            check(patched.get("Options", "ScrollRate", "").equals("4"), "missing section added");

            System.out.println("ModShellConfigTest: all checks passed");
        } finally {
            deleteRec(tmp);
        }
    }

    private static void deleteRec(File f) {
        if (f == null || !f.exists()) return;
        File[] kids = f.listFiles();
        if (kids != null) {
            for (File k : kids) deleteRec(k);
        }
        f.delete();
    }
}
