// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.ra2native.RA2;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.media.AudioAttributes;
import android.media.MediaPlayer;
import android.media.SoundPool;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.text.Editable;
import android.text.TextUtils;
import android.text.TextWatcher;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowManager;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.PopupMenu;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Random;

/**
 * Full-fledged CnCNet-style Mod Shell (landscape):
 * - View 1: Mod Main Menu (mod's own mainmenubg*.png, logo, palette, and button art,
 *   showing only supported options: Skirmish, Campaign, Load Game, Classic Menu, Exit).
 * - View 2: Full 3-pane Skirmish Lobby (mod's own gamelobbybg.png, Game Mode filter,
 *   searchable map list with PNG preview, player/AI slots with faction/color/start/team,
 *   core & dynamic GameOptions.ini controls, launching directly into the match via
 *   RA2_NATIVE_SKIRMISH_LAUNCH).
 *
 * 100% generic across all CnCNet/DTA mods with zero mod-name hardcoding.
 */
public class ModShellActivity extends Activity {
    static final String EXTRA_MOD_DIR = "ra2_mod_dir";
    static final String EXTRA_MOD_TITLE = "ra2_mod_title";

    private static final int[] CREDIT_STEPS = {2500, 5000, 7500, 10000, 15000, 20000, 30000, 50000};
    private static final String[] SPEED_LABELS = {"Fastest", "Faster", "Fast", "Medium", "Slow", "Slower", "Slowest"};
    private static final String[] AI_DIFF_LABELS = {"Closed", "Easy", "Medium", "Brutal"};
    private static final int[] AI_DIFF_CODES = {-1, 2, 1, 0}; // YR: -1=none, 2=easy, 1=normal, 0=hard
    private static final String[] TEAM_LABELS = {"-", "A", "B", "C", "D"};

    private final Handler mainHandler = new Handler(Looper.getMainLooper());
    private final Random rng = new Random();

    private enum ViewMode { MENU, LOBBY, OPTIONS, CAMPAIGN }

    private ModShellConfig cfg;
    private String gameArg = "yr";
    private FrameLayout root;
    private ViewMode viewMode = ViewMode.MENU;
    private View launchOverlay;
    // Restored after Android recreates this activity (e.g. its process ended while the game ran):
    // the player comes back to the screen they launched from (Skirmish Lobby or Main Menu).
    private boolean restoreLobby = false;
    private static final String STATE_LOBBY = "ra2_shell_lobby";

    // Theme music & UI SFX
    private MediaPlayer musicPlayer;
    private SoundPool soundPool;
    private int sfxBtnId;
    private int sfxChkId;
    private int sfxRetId;
    private int sfxDropId;
    private int sfxLaunchId;
    private boolean musicEnabled = true;
    private boolean sfxEnabled = true;

    // Decoded backgrounds and faction flags cached across menu <-> lobby <-> options swaps
    private Bitmap mainBgBmp;
    private Bitmap lobbyBgBmp;
    private Bitmap optionsBgBmp;
    private Bitmap campaignBgBmp;
    private Bitmap logoBmp;
    private Bitmap previewBmp;
    private Bitmap randomFlagBmp;
    private final List<Bitmap> sideFlagBmps = new ArrayList<>();

    // Lobby state
    private final List<ModShellConfig.MapEntry> filteredMaps = new ArrayList<>();
    private ModShellConfig.MapEntry selectedMap;
    private String selectedMode = "Standard";
    private String mapFilter = "";
    private LinearLayout mapListContainer;
    private MapPlacementPreviewView mapPreviewView;
    private MapPlacementPreviewView fullscreenPreviewView;
    private TextView mapTitleView;
    private TextView mapMetaView;

    // Slot widgets: index 0 = human, 1..7 = AI
    private final Spinner[] diffSpinners = new Spinner[8];
    private final Spinner[] sideSpinners = new Spinner[8];
    private final Spinner[] colorSpinners = new Spinner[8];
    private final Spinner[] startSpinners = new Spinner[8];
    private final Spinner[] teamSpinners = new Spinner[8];
    private final View[] slotRows = new View[8];
    private final View[] slotColorBars = new View[8];
    private EditText playerNameEdit;

    // Core options
    private Spinner creditsSpinner;
    private Spinner unitsSpinner;
    private Spinner speedSpinner;
    private CheckBox cbShortGame;
    private CheckBox cbSuperweapons;
    private CheckBox cbMcvRepacks;
    private CheckBox cbCrates;
    private CheckBox cbBuildOffAlly;
    private CheckBox cbBases;

    // Dynamic mod options
    private final Map<String, CheckBox> dynamicChecks = new LinkedHashMap<>();
    private final Map<String, Spinner> dynamicDropdowns = new LinkedHashMap<>();

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        restoreLobby = savedInstanceState != null && savedInstanceState.getBoolean(STATE_LOBBY, false);
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        getWindow().setFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN,
                WindowManager.LayoutParams.FLAG_FULLSCREEN);
        hideSystemUi();

        root = new FrameLayout(this);
        root.setBackgroundColor(0xFF0A0D12);
        setContentView(root);

        String modDirPath = getIntent().getStringExtra(EXTRA_MOD_DIR);
        String modTitle = getIntent().getStringExtra(EXTRA_MOD_TITLE);
        String g = getIntent().getStringExtra(RA2Activity.EXTRA_ANDROID_GAME);
        if ("ra2".equals(g) || "yr".equals(g)) gameArg = g;

        if (modDirPath == null || modDirPath.isEmpty()) {
            launchEngine(null, null, null, null);
            finish();
            return;
        }
        File modDir = new File(modDirPath);
        if (!modDir.isDirectory()) {
            launchEngine(null, null, null, null);
            finish();
            return;
        }

        TextView loading = new TextView(this);
        loading.setText("Loading " + (modTitle != null && !modTitle.isEmpty() ? modTitle : modDir.getName()) + "\u2026");
        loading.setTextColor(0xFFE8ECF0);
        loading.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        loading.setGravity(Gravity.CENTER);
        root.addView(loading, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        new Thread(() -> {
            ModShellConfig loaded = ModShellConfig.load(modDir, modTitle);
            Bitmap mBg = decodeBounded(loaded.mainMenuBg, 1920);
            Bitmap lBg = (loaded.lobbyBg != null && loaded.lobbyBg.equals(loaded.mainMenuBg))
                    ? mBg : decodeBounded(loaded.lobbyBg, 1920);
            Bitmap oBg;
            if (loaded.optionsBg != null && loaded.optionsBg.equals(loaded.lobbyBg)) {
                oBg = lBg != null ? lBg : mBg;
            } else if (loaded.optionsBg != null && loaded.optionsBg.equals(loaded.mainMenuBg)) {
                oBg = mBg;
            } else {
                oBg = decodeBounded(loaded.optionsBg, 1920);
            }
            Bitmap cBg;
            if (loaded.campaignBg != null && loaded.campaignBg.equals(loaded.lobbyBg)) {
                cBg = lBg != null ? lBg : mBg;
            } else if (loaded.campaignBg != null && loaded.campaignBg.equals(loaded.mainMenuBg)) {
                cBg = mBg;
            } else {
                cBg = decodeBounded(loaded.campaignBg, 1920);
            }
            Bitmap lg = decodeBounded(loaded.logoPng, 1024);
            Bitmap rFlag = decodeBounded(loaded.randomSideIcon, 96);
            List<Bitmap> sFlags = new ArrayList<>(loaded.sides.size());
            for (ModShellConfig.SideEntry s : loaded.sides) {
                sFlags.add(decodeBounded(s.iconPng, 96));
            }
            mainHandler.post(() -> {
                if (isFinishing() || isDestroyed()) {
                    if (rFlag != null) rFlag.recycle();
                    for (Bitmap b : sFlags) if (b != null) b.recycle();
                    return;
                }
                cfg = loaded;
                mainBgBmp = mBg;
                lobbyBgBmp = lBg != null ? lBg : mBg;
                optionsBgBmp = oBg != null ? oBg : lobbyBgBmp;
                campaignBgBmp = cBg != null ? cBg : lobbyBgBmp;
                logoBmp = lg;
                randomFlagBmp = rFlag;
                sideFlagBmps.clear();
                sideFlagBmps.addAll(sFlags);
                musicEnabled = prefs().getBoolean("shell_music", true);
                sfxEnabled = prefs().getBoolean("shell_sfx", true);
                initSoundEffects();
                if (musicEnabled) startMenuMusic();
                selectedMode = loaded.gameModes.get(0);
                String savedMode = prefs().getString("mode", "");
                for (String gm : loaded.gameModes) {
                    if (gm.equals(savedMode)) {
                        selectedMode = gm;
                        break;
                    }
                }
                if (restoreLobby) {
                    showSkirmishLobby();
                } else {
                    showMainMenu();
                }
            });
        }).start();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemUi();
    }

    @Override
    public void onBackPressed() {
        if (viewMode == ViewMode.LOBBY) {
            playSfxReturn();
            saveLobbyPrefs();
            showMainMenu();
        } else if (viewMode == ViewMode.OPTIONS || viewMode == ViewMode.CAMPAIGN) {
            playSfxReturn();
            showMainMenu();
        } else {
            super.onBackPressed();
        }
    }

    @Override
    protected void onSaveInstanceState(Bundle outState) {
        super.onSaveInstanceState(outState);
        outState.putBoolean(STATE_LOBBY, viewMode == ViewMode.LOBBY);
    }

    @Override
    protected void onResume() {
        super.onResume();
        hideSystemUi();
        if (launchOverlay != null && root != null) {
            root.removeView(launchOverlay);
            launchOverlay = null;
        }
        if (cfg != null && musicEnabled) {
            startMenuMusic();
        }
    }

    @Override
    protected void onPause() {
        super.onPause();
        if (viewMode == ViewMode.LOBBY) saveLobbyPrefs();
        pauseMenuMusic();
    }

    @Override
    protected void onDestroy() {
        releaseAudio();
        recyclePreview();
        if (campaignBgBmp != null && campaignBgBmp != optionsBgBmp && campaignBgBmp != lobbyBgBmp && campaignBgBmp != mainBgBmp) {
            campaignBgBmp.recycle();
        }
        campaignBgBmp = null;
        if (optionsBgBmp != null && optionsBgBmp != lobbyBgBmp && optionsBgBmp != mainBgBmp) {
            optionsBgBmp.recycle();
        }
        optionsBgBmp = null;
        if (lobbyBgBmp != null && lobbyBgBmp != mainBgBmp) {
            lobbyBgBmp.recycle();
        }
        lobbyBgBmp = null;
        if (mainBgBmp != null) {
            mainBgBmp.recycle();
            mainBgBmp = null;
        }
        if (logoBmp != null) {
            logoBmp.recycle();
            logoBmp = null;
        }
        if (randomFlagBmp != null) {
            randomFlagBmp.recycle();
            randomFlagBmp = null;
        }
        for (Bitmap b : sideFlagBmps) {
            if (b != null) b.recycle();
        }
        sideFlagBmps.clear();
        super.onDestroy();
    }

    private void hideSystemUi() {
        getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                        | View.SYSTEM_UI_FLAG_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }

    private int rgb(int color24, int alpha) {
        return (alpha << 24) | (color24 & 0xFFFFFF);
    }

    private int dp(int v) {
        return Math.round(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v,
                getResources().getDisplayMetrics()));
    }

    private GradientDrawable panelBg(int alpha, int radiusDp, boolean accentBorder) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(rgb(cfg.bgColor, alpha));
        d.setCornerRadius(dp(radiusDp));
        d.setStroke(dp(accentBorder ? 2 : 1),
                rgb(accentBorder ? cfg.windowBorderColor : cfg.panelBorderColor, accentBorder ? 220 : 155));
        return d;
    }

    // ------------------------------------------------------------------
    // View 1: Mod Main Menu
    // ------------------------------------------------------------------

    private void showMainMenu() {
        viewMode = ViewMode.MENU;
        root.removeAllViews();

        // Fullscreen mod artwork
        if (mainBgBmp != null) {
            ImageView bg = new ImageView(this);
            bg.setScaleType(ImageView.ScaleType.CENTER_CROP);
            bg.setImageBitmap(mainBgBmp);
            root.addView(bg, matchParent());
        } else {
            root.setBackgroundColor(rgb(cfg.bgColor, 255));
        }

        // Subtle dark scrim on right side for clean contrast
        View scrim = new View(this);
        GradientDrawable grad = new GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT,
                new int[]{0x22000000, 0x33000000, 0x88000000});
        scrim.setBackground(grad);
        root.addView(scrim, matchParent());

        // Top-left logo + title badge
        LinearLayout topLeft = new LinearLayout(this);
        topLeft.setOrientation(LinearLayout.VERTICAL);
        topLeft.setPadding(dp(22), dp(18), dp(16), dp(12));
        if (logoBmp != null) {
            ImageView logo = new ImageView(this);
            logo.setAdjustViewBounds(true);
            logo.setMaxHeight(dp(96));
            logo.setMaxWidth(dp(340));
            logo.setImageBitmap(logoBmp);
            topLeft.addView(logo);
        } else {
            TextView tv = new TextView(this);
            tv.setText(cfg.title);
            tv.setTextColor(rgb(cfg.labelColor, 255));
            tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 26);
            tv.setTypeface(Typeface.DEFAULT_BOLD);
            tv.setShadowLayer(6, 0, 2, 0xCC000000);
            topLeft.addView(tv);
        }
        TextView sub = new TextView(this);
        sub.setText(cfg.maps.size() + " maps \u2022 " + cfg.sides.size() + " factions");
        sub.setTextColor(rgb(cfg.labelColor, 200));
        sub.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        sub.setShadowLayer(4, 0, 1, 0xCC000000);
        sub.setPadding(dp(2), dp(4), 0, 0);
        topLeft.addView(sub);
        FrameLayout.LayoutParams tlLp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.TOP | Gravity.START);
        root.addView(topLeft, tlLp);

        // Right-hand CnCNet-style sidebar panel (supported actions only!)
        LinearLayout sidebar = new LinearLayout(this);
        sidebar.setOrientation(LinearLayout.VERTICAL);
        sidebar.setGravity(Gravity.CENTER_VERTICAL);
        sidebar.setPadding(dp(16), dp(16), dp(16), dp(16));
        GradientDrawable sideBg = new GradientDrawable();
        sideBg.setColor(rgb(cfg.bgColor, 205));
        sidebar.setBackground(sideBg);

        // Accent bar along sidebar left edge
        View accentBar = new View(this);
        accentBar.setBackgroundColor(rgb(cfg.windowBorderColor, 210));

        LinearLayout menuWrap = new LinearLayout(this);
        menuWrap.setOrientation(LinearLayout.HORIZONTAL);
        menuWrap.addView(accentBar, new LinearLayout.LayoutParams(dp(2), ViewGroup.LayoutParams.MATCH_PARENT));
        menuWrap.addView(sidebar, new LinearLayout.LayoutParams(dp(226), ViewGroup.LayoutParams.MATCH_PARENT));

        TextView header = new TextView(this);
        header.setText(cfg.title.toUpperCase(Locale.ROOT));
        header.setTextColor(rgb(cfg.windowBorderColor, 240));
        header.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        header.setTypeface(Typeface.DEFAULT_BOLD);
        header.setGravity(Gravity.CENTER);
        header.setSingleLine(true);
        header.setEllipsize(TextUtils.TruncateAt.END);
        header.setPadding(0, 0, 0, dp(14));
        sidebar.addView(header);

        ScrollView menuScroll = new ScrollView(this);
        menuScroll.setVerticalScrollBarEnabled(false);
        LinearLayout btnList = new LinearLayout(this);
        btnList.setOrientation(LinearLayout.VERTICAL);

        btnList.addView(buildMenuButton("SKIRMISH", cfg.skirmishIdle, cfg.skirmishHover, true,
                v -> { playSfxButton(); showSkirmishLobby(); }));
        btnList.addView(buildMenuButton("CAMPAIGN", cfg.campaignIdle, cfg.campaignHover, false,
                v -> {
                    playSfxButton();
                    if (!cfg.campaigns.isEmpty()) showCampaignView();
                    else launchEngine(null, null, null, "campaign");
                }));
        File lanI = cfg.lanIdle != null ? cfg.lanIdle : cfg.multiIdle;
        File lanH = cfg.lanIdle != null ? cfg.lanHover : cfg.multiHover;
        btnList.addView(buildMenuButton("LAN / MULTIPLAYER", lanI, lanH, false,
                v -> { playSfxButton(); showLanDialog(); }));
        btnList.addView(buildMenuButton("LOAD GAME", cfg.loadGameIdle, cfg.loadGameHover, false,
                v -> { playSfxButton(); launchEngine(null, null, null, "load"); }));
        btnList.addView(buildMenuButton("OPTIONS", cfg.optionsIdle, cfg.optionsHover, false,
                v -> { playSfxButton(); showOptionsView(); }));
        if (!cfg.modLinks.isEmpty() || cfg.extrasIdle != null || cfg.creditsIdle != null) {
            File exI = cfg.extrasIdle != null ? cfg.extrasIdle : cfg.creditsIdle;
            File exH = cfg.extrasIdle != null ? cfg.extrasHover : cfg.creditsHover;
            btnList.addView(buildMenuButton("EXTRAS & INFO", exI, exH, false,
                    v -> { playSfxButton(); showExtrasDialog(); }));
        }
        btnList.addView(buildMenuButton("CLASSIC MENU", null, null, false,
                v -> { playSfxButton(); launchEngine(null, null, null, null); }));
        btnList.addView(buildMenuButton("EXIT", cfg.exitIdle, cfg.exitHover, false,
                v -> { playSfxReturn(); finish(); }));

        menuScroll.addView(btnList);
        sidebar.addView(menuScroll, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        FrameLayout.LayoutParams mwLp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.MATCH_PARENT,
                Gravity.END);
        root.addView(menuWrap, mwLp);
    }

    private View buildMenuButton(String label, File idlePng, File hoverPng,
                                 boolean primary, View.OnClickListener onClick) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(48));
        lp.bottomMargin = dp(10);

        if (idlePng != null) {
            Bitmap bIdle = decodeBounded(idlePng, 512);
            Bitmap bHover = hoverPng != null ? decodeBounded(hoverPng, 512) : bIdle;
            if (bIdle != null) {
                FrameLayout holder = new FrameLayout(this);
                holder.setLayoutParams(lp);
                holder.setBackground(panelBg(primary ? 200 : 140, 6, primary));
                holder.setPadding(dp(8), dp(6), dp(8), dp(6));
                holder.setClickable(true);
                holder.setFocusable(true);
                ImageView iv = new ImageView(this);
                iv.setScaleType(ImageView.ScaleType.FIT_CENTER);
                StateListDrawable sld = new StateListDrawable();
                if (bHover != null) {
                    sld.addState(new int[]{android.R.attr.state_pressed}, new BitmapDrawable(getResources(), bHover));
                    sld.addState(new int[]{android.R.attr.state_focused}, new BitmapDrawable(getResources(), bHover));
                }
                sld.addState(new int[]{}, new BitmapDrawable(getResources(), bIdle));
                iv.setImageDrawable(sld);
                holder.addView(iv, matchParent());
                holder.setOnClickListener(onClick);
                return holder;
            }
        }

        // Blank-frame theme (e.g. Mental Omega, RA20XX, Red Resurrection) or fallback styled button.
        TextView btn = new TextView(this);
        btn.setLayoutParams(lp);
        btn.setText(label);
        btn.setTextColor(rgb(cfg.labelColor, 255));
        btn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        btn.setTypeface(Typeface.DEFAULT_BOLD);
        btn.setGravity(Gravity.CENTER);
        btn.setClickable(true);
        btn.setFocusable(true);

        Bitmap fIdle = decodeBounded(cfg.buttonFrameIdle, 512);
        Bitmap fHover = decodeBounded(cfg.buttonFrameHover, 512);
        if (fIdle != null) {
            StateListDrawable sld = new StateListDrawable();
            if (fHover != null) {
                sld.addState(new int[]{android.R.attr.state_pressed}, new BitmapDrawable(getResources(), fHover));
            }
            sld.addState(new int[]{}, new BitmapDrawable(getResources(), fIdle));
            btn.setBackground(sld);
            btn.setShadowLayer(4, 0, 1, 0xDD000000);
        } else {
            btn.setBackground(panelBg(primary ? 235 : 195, 6, primary));
        }
        btn.setOnClickListener(onClick);
        return btn;
    }

    // ------------------------------------------------------------------
    // View 2: Full 3-Pane CnCNet-Style Skirmish Lobby
    // ------------------------------------------------------------------

    private void showSkirmishLobby() {
        viewMode = ViewMode.LOBBY;
        root.removeAllViews();

        if (lobbyBgBmp != null) {
            ImageView bg = new ImageView(this);
            bg.setScaleType(ImageView.ScaleType.CENTER_CROP);
            bg.setImageBitmap(lobbyBgBmp);
            root.addView(bg, matchParent());
        } else {
            root.setBackgroundColor(rgb(cfg.bgColor, 255));
        }
        View scrim = new View(this);
        scrim.setBackgroundColor(0x9A000000);
        root.addView(scrim, matchParent());

        LinearLayout outer = new LinearLayout(this);
        outer.setOrientation(LinearLayout.VERTICAL);
        outer.setPadding(dp(12), dp(10), dp(12), dp(10));
        root.addView(outer, matchParent());

        // Header bar
        LinearLayout topBar = new LinearLayout(this);
        topBar.setOrientation(LinearLayout.HORIZONTAL);
        topBar.setGravity(Gravity.CENTER_VERTICAL);
        topBar.setPadding(0, 0, 0, dp(6));
        TextView hTitle = new TextView(this);
        hTitle.setText(cfg.title + " \u2014 Skirmish");
        hTitle.setTextColor(rgb(cfg.windowBorderColor, 255));
        hTitle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        hTitle.setTypeface(Typeface.DEFAULT_BOLD);
        hTitle.setSingleLine(true);
        hTitle.setEllipsize(TextUtils.TruncateAt.END);
        topBar.addView(hTitle, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        TextView modeLbl = smallLabel("Mode: ");
        topBar.addView(modeLbl);
        Spinner modeSpinner = styledSpinner(cfg.gameModes);
        int mi = cfg.gameModes.indexOf(selectedMode);
        if (mi >= 0) modeSpinner.setSelection(mi);
        modeSpinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> p, View v, int pos, long id) {
                selectedMode = cfg.gameModes.get(pos);
                refreshMapList();
            }

            @Override
            public void onNothingSelected(AdapterView<?> p) {
            }
        });
        topBar.addView(modeSpinner, new LinearLayout.LayoutParams(dp(150), dp(32)));
        outer.addView(topBar, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        // 3-pane body
        LinearLayout body = new LinearLayout(this);
        body.setOrientation(LinearLayout.HORIZONTAL);
        outer.addView(body, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        // LEFT PANE: Map search + map list (~28%)
        LinearLayout leftPane = new LinearLayout(this);
        leftPane.setOrientation(LinearLayout.VERTICAL);
        leftPane.setBackground(panelBg(210, 6, false));
        leftPane.setPadding(dp(8), dp(8), dp(8), dp(8));
        LinearLayout.LayoutParams lpLeft = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 0.28f);
        lpLeft.rightMargin = dp(8);
        body.addView(leftPane, lpLeft);

        LinearLayout searchRow = new LinearLayout(this);
        searchRow.setOrientation(LinearLayout.HORIZONTAL);
        EditText search = new EditText(this);
        search.setHint("Search maps\u2026");
        search.setHintTextColor(rgb(cfg.labelColor, 120));
        search.setTextColor(rgb(cfg.labelColor, 255));
        search.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        search.setSingleLine(true);
        search.setBackground(panelBg(230, 4, false));
        search.setPadding(dp(8), dp(4), dp(8), dp(4));
        search.addTextChangedListener(new TextWatcher() {
            @Override
            public void beforeTextChanged(CharSequence s, int start, int count, int after) {
            }

            @Override
            public void onTextChanged(CharSequence s, int start, int before, int count) {
                mapFilter = s.toString().trim().toLowerCase(Locale.ROOT);
                refreshMapList();
            }

            @Override
            public void afterTextChanged(Editable s) {
            }
        });
        searchRow.addView(search, new LinearLayout.LayoutParams(0, dp(32), 1f));

        TextView randBtn = smallButton("RND", false, v -> {
            if (!filteredMaps.isEmpty()) {
                playSfxDrop();
                selectMap(filteredMaps.get(rng.nextInt(filteredMaps.size())));
            }
        });
        LinearLayout.LayoutParams rLp = new LinearLayout.LayoutParams(dp(46), dp(32));
        rLp.leftMargin = dp(4);
        searchRow.addView(randBtn, rLp);
        leftPane.addView(searchRow, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        ScrollView mapScroll = new ScrollView(this);
        mapListContainer = new LinearLayout(this);
        mapListContainer.setOrientation(LinearLayout.VERTICAL);
        mapScroll.addView(mapListContainer);
        LinearLayout.LayoutParams msLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f);
        msLp.topMargin = dp(6);
        leftPane.addView(mapScroll, msLp);

        // CENTER PANE: Players / AI slots (~42%)
        LinearLayout centerPane = new LinearLayout(this);
        centerPane.setOrientation(LinearLayout.VERTICAL);
        centerPane.setBackground(panelBg(210, 6, false));
        centerPane.setPadding(dp(8), dp(8), dp(8), dp(8));
        LinearLayout.LayoutParams lpCenter = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 0.42f);
        lpCenter.rightMargin = dp(8);
        body.addView(centerPane, lpCenter);

        centerPane.addView(buildSlotHeader());
        ScrollView slotScroll = new ScrollView(this);
        LinearLayout slotList = new LinearLayout(this);
        slotList.setOrientation(LinearLayout.VERTICAL);
        for (int s = 0; s < 8; ++s) {
            View row = buildSlotRow(s);
            slotRows[s] = row;
            slotList.addView(row);
        }
        slotScroll.addView(slotList);
        centerPane.addView(slotScroll, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        // RIGHT PANE: Map preview + Core & Dynamic GameOptions (~30%)
        LinearLayout rightPane = new LinearLayout(this);
        rightPane.setOrientation(LinearLayout.VERTICAL);
        rightPane.setBackground(panelBg(210, 6, false));
        rightPane.setPadding(dp(8), dp(8), dp(8), dp(8));
        body.addView(rightPane, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 0.30f));

        FrameLayout previewFrame = new FrameLayout(this);
        previewFrame.setBackgroundColor(0x99000000);
        mapPreviewView = new MapPlacementPreviewView(false);
        previewFrame.addView(mapPreviewView, matchParent());

        TextView expandHint = new TextView(this);
        expandHint.setText("\u2922 PLACE");
        expandHint.setTextColor(rgb(cfg.labelColor, 240));
        expandHint.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9);
        expandHint.setTypeface(Typeface.DEFAULT_BOLD);
        expandHint.setPadding(dp(5), dp(2), dp(5), dp(2));
        expandHint.setBackground(panelBg(210, 3, true));
        expandHint.setOnClickListener(v -> { playSfxButton(); showFullscreenPlacementDialog(); });
        FrameLayout.LayoutParams ehLp = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.TOP | Gravity.END);
        ehLp.topMargin = dp(3);
        ehLp.rightMargin = dp(3);
        previewFrame.addView(expandHint, ehLp);

        rightPane.addView(previewFrame, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(122)));

        mapTitleView = new TextView(this);
        mapTitleView.setTextColor(rgb(cfg.labelColor, 255));
        mapTitleView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        mapTitleView.setTypeface(Typeface.DEFAULT_BOLD);
        mapTitleView.setSingleLine(true);
        mapTitleView.setEllipsize(TextUtils.TruncateAt.END);
        mapTitleView.setPadding(0, dp(4), 0, 0);
        rightPane.addView(mapTitleView);

        mapMetaView = smallLabel("");
        mapMetaView.setPadding(0, 0, 0, dp(4));
        rightPane.addView(mapMetaView);

        ScrollView optScroll = new ScrollView(this);
        LinearLayout optList = new LinearLayout(this);
        optList.setOrientation(LinearLayout.VERTICAL);
        buildOptionsControls(optList);
        optScroll.addView(optList);
        rightPane.addView(optScroll, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        // BOTTOM BAR: Back & Launch Game
        LinearLayout bottomBar = new LinearLayout(this);
        bottomBar.setOrientation(LinearLayout.HORIZONTAL);
        bottomBar.setGravity(Gravity.CENTER_VERTICAL);
        bottomBar.setPadding(0, dp(8), 0, 0);

        TextView backBtn = smallButton("BACK", false, v -> {
            playSfxReturn();
            saveLobbyPrefs();
            showMainMenu();
        });
        bottomBar.addView(backBtn, new LinearLayout.LayoutParams(dp(120), dp(42)));

        View spacer = new View(this);
        bottomBar.addView(spacer, new LinearLayout.LayoutParams(0, 1, 1f));

        TextView launchBtn = smallButton("LAUNCH GAME", true, v -> onLaunchClicked());
        bottomBar.addView(launchBtn, new LinearLayout.LayoutParams(dp(190), dp(42)));

        outer.addView(bottomBar, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        // The player's last lobby setup (CnCNet's SaveSkirmishGameOptions): slots and options
        // first, then the map (selectMap closes the slots the map cannot hold).
        restoreLobbyPrefs();
        if (selectedMap == null) {
            String savedMap = prefs().getString("map", "");
            for (ModShellConfig.MapEntry m : cfg.maps) {
                if (m.key.equals(savedMap)) {
                    selectedMap = m;
                    break;
                }
            }
        }
        refreshMapList();
        if (selectedMap != null) selectMap(selectedMap);
    }

    private SharedPreferences prefs() {
        String key = cfg != null ? cfg.modDir.getAbsolutePath() : "default";
        return getSharedPreferences("modshell_" + Integer.toHexString(key.hashCode()), MODE_PRIVATE);
    }

    private static int pos(Spinner sp) {
        return sp != null ? sp.getSelectedItemPosition() : 0;
    }

    private static void setPos(Spinner sp, int pos) {
        if (sp != null && pos >= 0 && pos < sp.getCount()) sp.setSelection(pos);
    }

    private void saveLobbyPrefs() {
        if (cfg == null || creditsSpinner == null) return;
        SharedPreferences.Editor e = prefs().edit();
        e.putString("mode", selectedMode);
        e.putString("map", selectedMap != null ? selectedMap.key : "");
        if (playerNameEdit != null) e.putString("name", playerNameEdit.getText().toString());
        for (int s = 0; s < 8; ++s) {
            if (s > 0) e.putInt("diff" + s, pos(diffSpinners[s]));
            e.putInt("side" + s, pos(sideSpinners[s]));
            e.putInt("color" + s, pos(colorSpinners[s]));
            e.putInt("start" + s, pos(startSpinners[s]));
            e.putInt("team" + s, pos(teamSpinners[s]));
        }
        e.putInt("credits", pos(creditsSpinner));
        e.putInt("units", pos(unitsSpinner));
        e.putInt("speed", pos(speedSpinner));
        e.putBoolean("short", cbShortGame.isChecked());
        e.putBoolean("sw", cbSuperweapons.isChecked());
        e.putBoolean("mcv", cbMcvRepacks.isChecked());
        e.putBoolean("crates", cbCrates.isChecked());
        e.putBoolean("ally", cbBuildOffAlly.isChecked());
        e.putBoolean("bases", cbBases.isChecked());
        for (Map.Entry<String, CheckBox> c : dynamicChecks.entrySet()) {
            e.putBoolean("chk:" + c.getKey(), c.getValue().isChecked());
        }
        for (Map.Entry<String, Spinner> d : dynamicDropdowns.entrySet()) {
            e.putInt("dd:" + d.getKey(), pos(d.getValue()));
        }
        e.putBoolean("saved", true);
        e.apply();
    }

    private void restoreLobbyPrefs() {
        SharedPreferences p = prefs();
        if (!p.getBoolean("saved", false)) return;
        String name = p.getString("name", "");
        if (playerNameEdit != null && !name.trim().isEmpty()) playerNameEdit.setText(name);
        for (int s = 0; s < 8; ++s) {
            if (s > 0) setPos(diffSpinners[s], p.getInt("diff" + s, pos(diffSpinners[s])));
            setPos(sideSpinners[s], p.getInt("side" + s, 0));
            setPos(colorSpinners[s], p.getInt("color" + s, 0));
            setPos(startSpinners[s], p.getInt("start" + s, 0));
            setPos(teamSpinners[s], p.getInt("team" + s, 0));
        }
        setPos(creditsSpinner, p.getInt("credits", pos(creditsSpinner)));
        setPos(unitsSpinner, p.getInt("units", pos(unitsSpinner)));
        setPos(speedSpinner, p.getInt("speed", pos(speedSpinner)));
        cbShortGame.setChecked(p.getBoolean("short", cbShortGame.isChecked()));
        cbSuperweapons.setChecked(p.getBoolean("sw", cbSuperweapons.isChecked()));
        cbMcvRepacks.setChecked(p.getBoolean("mcv", cbMcvRepacks.isChecked()));
        cbCrates.setChecked(p.getBoolean("crates", cbCrates.isChecked()));
        cbBuildOffAlly.setChecked(p.getBoolean("ally", cbBuildOffAlly.isChecked()));
        cbBases.setChecked(p.getBoolean("bases", cbBases.isChecked()));
        for (Map.Entry<String, CheckBox> c : dynamicChecks.entrySet()) {
            c.getValue().setChecked(p.getBoolean("chk:" + c.getKey(), c.getValue().isChecked()));
        }
        for (Map.Entry<String, Spinner> d : dynamicDropdowns.entrySet()) {
            setPos(d.getValue(), p.getInt("dd:" + d.getKey(), pos(d.getValue())));
        }
    }

    private View buildSlotHeader() {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setPadding(dp(2), 0, dp(2), dp(4));
        row.addView(headerCell("PLAYER / AI", 0.24f));
        row.addView(headerCell("FACTION", 0.31f));
        row.addView(headerCell("COLOR", 0.21f));
        row.addView(headerCell("POS", 0.12f));
        row.addView(headerCell("TM", 0.12f));
        return row;
    }

    private TextView headerCell(String text, float weight) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(rgb(cfg.windowBorderColor, 225));
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        tv.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, weight));
        return tv;
    }

    private View buildSlotRow(int slot) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout.LayoutParams rlp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(36));
        rlp.bottomMargin = dp(4);
        row.setLayoutParams(rlp);

        View colorBar = new View(this);
        colorBar.setBackgroundColor(0xFF707880);
        LinearLayout.LayoutParams cbLp = new LinearLayout.LayoutParams(dp(4), dp(30));
        cbLp.rightMargin = dp(3);
        row.addView(colorBar, cbLp);
        slotColorBars[slot] = colorBar;

        if (slot == 0) {
            playerNameEdit = new EditText(this);
            playerNameEdit.setText("Commander");
            playerNameEdit.setTextColor(rgb(cfg.labelColor, 255));
            playerNameEdit.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
            playerNameEdit.setSingleLine(true);
            playerNameEdit.setIncludeFontPadding(false);
            playerNameEdit.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
            playerNameEdit.setBackground(panelBg(235, 3, true));
            playerNameEdit.setPadding(dp(5), 0, dp(5), 0);
            row.addView(playerNameEdit, weightLp(0.24f, dp(32)));
        } else {
            List<String> diffs = new ArrayList<>();
            for (String d : AI_DIFF_LABELS) diffs.add(d);
            Spinner sp = styledSpinner(diffs);
            sp.setSelection(slot == 1 ? 2 : 0); // Slot 1 = Medium AI by default
            diffSpinners[slot] = sp;
            row.addView(sp, weightLp(0.24f, dp(32)));
        }

        List<String> sideNames = new ArrayList<>();
        sideNames.add("Random");
        for (ModShellConfig.SideEntry s : cfg.sides) sideNames.add(s.name);
        Spinner sideSp = factionSpinner(sideNames);
        sideSpinners[slot] = sideSp;
        row.addView(sideSp, weightLp(0.31f, dp(32)));

        List<String> colorNames = new ArrayList<>();
        colorNames.add("Rnd");
        for (ModShellConfig.ColorEntry c : cfg.colors) colorNames.add(c.name);
        Spinner colSp = colorSpinner(colorNames);
        colorSpinners[slot] = colSp;
        row.addView(colSp, weightLp(0.21f, dp(32)));

        List<String> starts = new ArrayList<>();
        starts.add("-");
        for (int i = 1; i <= 8; ++i) starts.add(String.valueOf(i));
        Spinner startSp = styledSpinner(starts, true);
        startSpinners[slot] = startSp;
        row.addView(startSp, weightLp(0.12f, dp(32)));

        List<String> teams = new ArrayList<>();
        for (String t : TEAM_LABELS) teams.add(t);
        Spinner teamSp = styledSpinner(teams, true);
        teamSpinners[slot] = teamSp;
        row.addView(teamSp, weightLp(0.12f, dp(32)));

        AdapterView.OnItemSelectedListener refreshPins = new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> p, View v, int pos, long id) {
                updateSlotColorBar(slot);
                refreshPlacementPreviews();
            }

            @Override
            public void onNothingSelected(AdapterView<?> p) {
            }
        };
        if (diffSpinners[slot] != null) diffSpinners[slot].setOnItemSelectedListener(refreshPins);
        colSp.setOnItemSelectedListener(refreshPins);
        startSp.setOnItemSelectedListener(refreshPins);

        return row;
    }

    private LinearLayout.LayoutParams weightLp(float weight, int height) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, height, weight);
        lp.rightMargin = dp(2);
        return lp;
    }

    private void buildOptionsControls(LinearLayout parent) {
        dynamicChecks.clear();
        dynamicDropdowns.clear();

        List<String> creditLabels = new ArrayList<>();
        for (int c : CREDIT_STEPS) creditLabels.add(String.valueOf(c));
        creditsSpinner = addLabeledSpinner(parent, "Credits", creditLabels, 3); // 10000

        List<String> unitLabels = new ArrayList<>();
        for (int u = 0; u <= 10; ++u) unitLabels.add(String.valueOf(u));
        unitsSpinner = addLabeledSpinner(parent, "Start Units", unitLabels, 0);

        List<String> speeds = new ArrayList<>();
        for (String s : SPEED_LABELS) speeds.add(s);
        speedSpinner = addLabeledSpinner(parent, "Speed", speeds, 1); // Faster

        cbShortGame = addCheck(parent, "Short Game", true);
        cbSuperweapons = addCheck(parent, "Superweapons", true);
        cbMcvRepacks = addCheck(parent, "MCV Repacks", true);
        cbCrates = addCheck(parent, "Crates Appear", false);
        cbBuildOffAlly = addCheck(parent, "Build Off Ally", true);
        cbBases = addCheck(parent, "Start With MCV", true);

        if (!cfg.checkOptions.isEmpty() || !cfg.dropDownOptions.isEmpty()) {
            TextView hdr = new TextView(this);
            hdr.setText("MOD OPTIONS");
            hdr.setTextColor(rgb(cfg.windowBorderColor, 225));
            hdr.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9);
            hdr.setTypeface(Typeface.DEFAULT_BOLD);
            hdr.setPadding(0, dp(6), 0, dp(2));
            parent.addView(hdr);

            for (ModShellConfig.DropDownOption dd : cfg.dropDownOptions) {
                Spinner sp = addLabeledSpinner(parent, dd.label, dd.itemLabels, dd.defaultIndex);
                dynamicDropdowns.put(dd.id, sp);
            }
            for (ModShellConfig.CheckOption co : cfg.checkOptions) {
                CheckBox cb = addCheck(parent, co.text, co.defaultChecked);
                dynamicChecks.put(co.id, cb);
            }
        }
    }

    private Spinner addLabeledSpinner(LinearLayout parent, String label, List<String> items, int defIdx) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout.LayoutParams rlp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(32));
        rlp.bottomMargin = dp(3);
        TextView tv = smallLabel(label);
        tv.setSingleLine(true);
        tv.setEllipsize(TextUtils.TruncateAt.END);
        row.addView(tv, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 0.46f));
        Spinner sp = styledSpinner(items);
        if (defIdx >= 0 && defIdx < items.size()) sp.setSelection(defIdx);
        row.addView(sp, new LinearLayout.LayoutParams(0, dp(30), 0.54f));
        parent.addView(row, rlp);
        return sp;
    }

    private CheckBox addCheck(LinearLayout parent, String text, boolean checked) {
        CheckBox cb = new CheckBox(this);
        cb.setText(text);
        cb.setChecked(checked);
        cb.setTextColor(rgb(cfg.labelColor, 240));
        cb.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
        cb.setSingleLine(true);
        cb.setEllipsize(TextUtils.TruncateAt.END);
        parent.addView(cb, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(26)));
        return cb;
    }

    private void refreshMapList() {
        if (mapListContainer == null) return;
        filteredMaps.clear();
        for (ModShellConfig.MapEntry m : cfg.maps) {
            if (!mapFilter.isEmpty() && !m.name.toLowerCase(Locale.ROOT).contains(mapFilter)) continue;
            boolean modeOk = m.gameModes.isEmpty() || selectedMode.isEmpty()
                    || "All Maps".equalsIgnoreCase(selectedMode);
            if (!modeOk) {
                for (String gm : m.gameModes) {
                    if (gm.equalsIgnoreCase(selectedMode)) {
                        modeOk = true;
                        break;
                    }
                }
            }
            if (modeOk) filteredMaps.add(m);
        }

        if (selectedMap != null && !filteredMaps.contains(selectedMap)) {
            selectedMap = null;
        }

        mapListContainer.removeAllViews();
        int cap = Math.min(filteredMaps.size(), 160);
        for (int i = 0; i < cap; ++i) {
            final ModShellConfig.MapEntry m = filteredMaps.get(i);
            TextView tv = new TextView(this);
            tv.setText("[" + m.maxPlayers + "] " + m.name);
            tv.setSingleLine(true);
            tv.setEllipsize(TextUtils.TruncateAt.END);
            tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
            tv.setPadding(dp(8), dp(6), dp(8), dp(6));
            boolean isSel = (selectedMap == m);
            tv.setTextColor(rgb(isSel ? cfg.windowBorderColor : cfg.labelColor, 255));
            tv.setBackgroundColor(isSel ? rgb(cfg.windowBorderColor, 48) : Color.TRANSPARENT);
            tv.setOnClickListener(v -> selectMap(m));
            mapListContainer.addView(tv, new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        }
        if (selectedMap == null && !filteredMaps.isEmpty()) {
            selectMap(filteredMaps.get(0));
        } else if (filteredMaps.isEmpty()) {
            mapTitleView.setText("No maps found");
            mapMetaView.setText("");
        }
    }

    private void selectMap(ModShellConfig.MapEntry m) {
        selectedMap = m;
        if (mapTitleView != null) mapTitleView.setText(m.name);
        if (mapMetaView != null) {
            String meta = m.maxPlayers + " players";
            if (!m.author.isEmpty()) meta += " \u2022 " + m.author;
            mapMetaView.setText(meta);
        }
        for (int s = 0; s < 8; ++s) {
            if (slotRows[s] != null) {
                slotRows[s].setAlpha(s < m.maxPlayers ? 1.0f : 0.42f);
                slotRows[s].setEnabled(s < m.maxPlayers);
                if (s >= m.maxPlayers && diffSpinners[s] != null) {
                    diffSpinners[s].setSelection(0);
                }
            }
        }
        recyclePreview();
        if (m.previewPng != null) {
            previewBmp = decodeBounded(m.previewPng, 1024);
        }
        refreshPlacementPreviews();
        refreshMapListSelectionColors();
    }

    private void refreshMapListSelectionColors() {
        if (mapListContainer == null) return;
        int n = Math.min(mapListContainer.getChildCount(), filteredMaps.size());
        for (int i = 0; i < n; ++i) {
            View v = mapListContainer.getChildAt(i);
            if (!(v instanceof TextView)) continue;
            TextView tv = (TextView) v;
            boolean isSel = (filteredMaps.get(i) == selectedMap);
            tv.setTextColor(rgb(isSel ? cfg.windowBorderColor : cfg.labelColor, 255));
            tv.setBackgroundColor(isSel ? rgb(cfg.windowBorderColor, 48) : Color.TRANSPARENT);
        }
    }

    private void onLaunchClicked() {
        if (selectedMap == null) {
            Toast.makeText(this, "Select a map first", Toast.LENGTH_SHORT).show();
            return;
        }
        ModShellConfig.LaunchRequest req = new ModShellConfig.LaunchRequest();
        req.mapPath = selectedMap.filePath;
        String pname = playerNameEdit != null ? playerNameEdit.getText().toString().trim() : "Commander";
        req.playerName = pname.isEmpty() ? "Commander" : pname;

        req.playerSide = pickSideIndex(sideSpinners[0]);
        req.playerColor = pickColorIndex(colorSpinners[0]);
        req.playerColorName = pickColorName(colorSpinners[0]);
        req.mpColorCount = cfg.colors.size();
        req.playerStart = pickStart(startSpinners[0]);
        req.playerTeam = pickTeam(teamSpinners[0]);

        for (int s = 1; s < 8; ++s) {
            int dPos = diffSpinners[s] != null ? diffSpinners[s].getSelectedItemPosition() : 0;
            req.aiDiff[s] = (dPos >= 0 && dPos < AI_DIFF_CODES.length) ? AI_DIFF_CODES[dPos] : -1;
            req.aiSide[s] = pickSideIndex(sideSpinners[s]);
            req.aiColor[s] = pickColorIndex(colorSpinners[s]);
            req.aiColorName[s] = pickColorName(colorSpinners[s]);
            req.aiStart[s] = pickStart(startSpinners[s]);
            req.aiTeam[s] = pickTeam(teamSpinners[s]);
        }

        int cPos = creditsSpinner.getSelectedItemPosition();
        req.credits = (cPos >= 0 && cPos < CREDIT_STEPS.length) ? CREDIT_STEPS[cPos] : 10000;
        req.unitCount = Math.max(0, Math.min(10, unitsSpinner.getSelectedItemPosition()));
        req.gameSpeed = Math.max(0, Math.min(6, speedSpinner.getSelectedItemPosition()));
        req.shortGame = cbShortGame.isChecked();
        req.superweapons = cbSuperweapons.isChecked();
        req.mcvRepacks = cbMcvRepacks.isChecked();
        req.crates = cbCrates.isChecked();
        req.buildOffAlly = cbBuildOffAlly.isChecked();
        req.bases = cbBases.isChecked();

        for (Map.Entry<String, CheckBox> e : dynamicChecks.entrySet()) {
            req.modOptions.put(e.getKey(), e.getValue().isChecked() ? "true" : "false");
        }
        for (Map.Entry<String, Spinner> e : dynamicDropdowns.entrySet()) {
            req.modOptions.put(e.getKey(), String.valueOf(Math.max(0, e.getValue().getSelectedItemPosition())));
        }

        File outDir = getExternalFilesDir(null);
        if (outDir == null) outDir = getFilesDir();
        if (!outDir.isDirectory()) outDir.mkdirs();
        File launchFile = new File(outDir, "mod_skirmish_launch.ini");
        saveLobbyPrefs();
        try (FileOutputStream fos = new FileOutputStream(launchFile)) {
            fos.write(ModShellConfig.formatLaunchIni(req).getBytes(StandardCharsets.UTF_8));
        } catch (Exception e) {
            Toast.makeText(this, "Could not write skirmish config: " + e.getMessage(), Toast.LENGTH_LONG).show();
            return;
        }
        playSfxLaunch();
        launchEngine(launchFile.getAbsolutePath(), selectedMode,
                ModShellConfig.formatGameOptionsEnv(req.modOptions), null);
    }

    // ------------------------------------------------------------------
    // View 4: Native Mod-Themed Campaign Browser
    // ------------------------------------------------------------------

    private void showCampaignView() {
        viewMode = ViewMode.CAMPAIGN;
        root.removeAllViews();

        Bitmap bgBmp = campaignBgBmp != null ? campaignBgBmp : lobbyBgBmp;
        if (bgBmp != null) {
            ImageView bg = new ImageView(this);
            bg.setScaleType(ImageView.ScaleType.CENTER_CROP);
            bg.setImageBitmap(bgBmp);
            root.addView(bg, matchParent());
        } else {
            root.setBackgroundColor(rgb(cfg.bgColor, 255));
        }
        View scrim = new View(this);
        scrim.setBackgroundColor(0xAD000000);
        root.addView(scrim, matchParent());

        LinearLayout outer = new LinearLayout(this);
        outer.setOrientation(LinearLayout.VERTICAL);
        outer.setPadding(dp(12), dp(10), dp(12), dp(10));
        root.addView(outer, matchParent());

        TextView header = new TextView(this);
        header.setText(cfg.title + " \u2014 Campaign");
        header.setTextColor(rgb(cfg.windowBorderColor, 255));
        header.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        header.setTypeface(Typeface.DEFAULT_BOLD);
        header.setPadding(0, 0, 0, dp(8));
        outer.addView(header);

        LinearLayout body = new LinearLayout(this);
        body.setOrientation(LinearLayout.HORIZONTAL);
        outer.addView(body, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        // Left pane: grouped mission list
        LinearLayout leftPane = makeOptionPane();
        LinearLayout.LayoutParams lpLeft = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 0.44f);
        lpLeft.rightMargin = dp(8);
        body.addView(leftPane, lpLeft);
        ScrollView listScroll = new ScrollView(this);
        LinearLayout missionList = new LinearLayout(this);
        missionList.setOrientation(LinearLayout.VERTICAL);
        listScroll.addView(missionList);
        leftPane.addView(listScroll, matchParent());

        // Right pane: mission briefing
        LinearLayout rightPane = makeOptionPane();
        body.addView(rightPane, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 0.56f));
        TextView mTitle = new TextView(this);
        mTitle.setTextColor(rgb(cfg.windowBorderColor, 255));
        mTitle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        mTitle.setTypeface(Typeface.DEFAULT_BOLD);
        rightPane.addView(mTitle);

        TextView mMeta = smallLabel("");
        mMeta.setPadding(0, dp(2), 0, dp(6));
        rightPane.addView(mMeta);

        ScrollView briefScroll = new ScrollView(this);
        TextView mBrief = new TextView(this);
        mBrief.setTextColor(rgb(cfg.labelColor, 235));
        mBrief.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        mBrief.setLineSpacing(dp(2), 1.0f);
        briefScroll.addView(mBrief);
        rightPane.addView(briefScroll, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        ModShellConfig.CampaignEntry firstMission = null;
        final List<TextView> itemViews = new ArrayList<>();
        final List<ModShellConfig.CampaignEntry> itemEntries = new ArrayList<>();
        for (ModShellConfig.CampaignEntry entry : cfg.campaigns) {
            if (entry.isHeader) {
                TextView hdr = new TextView(this);
                hdr.setText(entry.title);
                hdr.setTextColor(rgb(cfg.windowBorderColor, 230));
                hdr.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
                hdr.setTypeface(Typeface.DEFAULT_BOLD);
                hdr.setPadding(dp(6), dp(8), dp(6), dp(3));
                missionList.addView(hdr);
                continue;
            }
            if (firstMission == null) firstMission = entry;
            TextView tv = new TextView(this);
            tv.setText(entry.title);
            tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
            tv.setSingleLine(true);
            tv.setEllipsize(TextUtils.TruncateAt.END);
            tv.setPadding(dp(10), dp(6), dp(8), dp(6));
            tv.setTextColor(rgb(cfg.labelColor, 245));
            itemViews.add(tv);
            itemEntries.add(entry);
            tv.setOnClickListener(v -> {
                playSfxDrop();
                for (int i = 0; i < itemViews.size(); ++i) {
                    boolean sel = (itemEntries.get(i) == entry);
                    itemViews.get(i).setTextColor(rgb(sel ? cfg.windowBorderColor : cfg.labelColor, 255));
                    itemViews.get(i).setBackgroundColor(sel ? rgb(cfg.windowBorderColor, 48) : Color.TRANSPARENT);
                }
                mTitle.setText(entry.title);
                String meta = entry.scenario;
                if (!entry.sideName.isEmpty()) meta = entry.sideName + " \u2022 " + meta;
                mMeta.setText(meta);
                mBrief.setText(entry.description.isEmpty() ? "No briefing text provided." : entry.description);
            });
            missionList.addView(tv);
        }
        if (firstMission != null && !itemViews.isEmpty()) {
            itemViews.get(0).performClick();
        }

        LinearLayout bottomBar = new LinearLayout(this);
        bottomBar.setOrientation(LinearLayout.HORIZONTAL);
        bottomBar.setGravity(Gravity.CENTER_VERTICAL);
        bottomBar.setPadding(0, dp(8), 0, 0);
        bottomBar.addView(smallButton("BACK", false, v -> {
            playSfxReturn();
            showMainMenu();
        }), new LinearLayout.LayoutParams(dp(110), dp(42)));
        bottomBar.addView(new View(this), new LinearLayout.LayoutParams(0, 1, 1f));
        bottomBar.addView(smallButton("OPEN IN-GAME CAMPAIGN", true, v -> {
            playSfxLaunch();
            launchEngine(null, null, null, "campaign");
        }), new LinearLayout.LayoutParams(dp(230), dp(42)));
        outer.addView(bottomBar, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    private void launchEngine(String skirmishLaunchPath, String gameMode,
                              String gameOptionsEnv, String menuAction) {
        launchEngine(skirmishLaunchPath, gameMode, gameOptionsEnv, menuAction, -1, null);
    }

    private void launchEngine(String skirmishLaunchPath, String gameMode,
                              String gameOptionsEnv, String menuAction,
                              int lanSpeed, String lanPlayerName) {
        pauseMenuMusic();
        showLaunchOverlay(skirmishLaunchPath != null && selectedMap != null
                ? ("Launching " + selectedMap.name + "\u2026")
                : (menuAction != null ? ("Opening " + menuAction + "\u2026") : "Launching\u2026"));

        Intent intent = new Intent(this, RA2Activity.class);
        intent.putExtra(RA2Activity.EXTRA_ANDROID_GAME, gameArg);
        intent.putExtra(RA2Activity.EXTRA_MOD_SHELL, true);
        if (skirmishLaunchPath != null && !skirmishLaunchPath.isEmpty()) {
            intent.putExtra(RA2Activity.EXTRA_SKIRMISH_LAUNCH, skirmishLaunchPath);
        }
        if (gameMode != null && !gameMode.isEmpty()) {
            intent.putExtra(RA2Activity.EXTRA_GAME_MODE, gameMode);
        }
        if (gameOptionsEnv != null && !gameOptionsEnv.isEmpty()) {
            intent.putExtra(RA2Activity.EXTRA_GAME_OPTIONS, gameOptionsEnv);
        }
        if (menuAction != null && !menuAction.isEmpty()) {
            intent.putExtra(RA2Activity.EXTRA_MENU_ACTION, menuAction);
        }
        if (lanSpeed >= 0 && lanSpeed <= 6) {
            intent.putExtra(RA2Activity.EXTRA_LAN_GAMESPEED, String.valueOf(lanSpeed));
        }
        if (lanPlayerName != null && !lanPlayerName.trim().isEmpty()) {
            intent.putExtra(RA2Activity.EXTRA_LAN_PLAYERNAME, lanPlayerName.trim());
        }
        startActivity(intent);
    }

    // ------------------------------------------------------------------
    // View 5: LAN / Multiplayer Setup Dialog (with settable Game Speed)
    // ------------------------------------------------------------------

    private void showLanDialog() {
        LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setPadding(dp(18), dp(14), dp(18), dp(12));
        panel.setBackground(panelBg(245, 8, true));

        TextView note = smallLabel("Plays over local Wi-Fi, hotspot, or ZeroTier/VPN.\n"
                + "(Original Westwood/WOL online servers are offline.)");
        note.setPadding(0, 0, 0, dp(10));
        panel.addView(note);

        TextView nameLbl = smallLabel("Player Name");
        panel.addView(nameLbl);
        EditText nameEt = new EditText(this);
        String defName = prefs().getString("lan_name", prefs().getString("name", "Commander"));
        nameEt.setText(defName.isEmpty() ? "Commander" : defName);
        nameEt.setTextColor(rgb(cfg.labelColor, 255));
        nameEt.setSingleLine(true);
        nameEt.setBackground(panelBg(235, 4, false));
        nameEt.setPadding(dp(8), dp(6), dp(8), dp(6));
        LinearLayout.LayoutParams nlp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(38));
        nlp.bottomMargin = dp(8);
        panel.addView(nameEt, nlp);

        Spinner spdSp = addLabeledSpinner(panel, "LAN Game Speed", Arrays.asList(SPEED_LABELS),
                clampInt(prefs().getInt("lan_speed", 1), 0, SPEED_LABELS.length - 1));

        final AlertDialog dlg = new AlertDialog.Builder(this)
                .setTitle("LAN / Multiplayer — " + cfg.title)
                .setView(panel)
                .setNegativeButton("Cancel", (d, w) -> playSfxReturn())
                .setPositiveButton("Open LAN Lobby", (d, w) -> {
                    playSfxLaunch();
                    String pname = nameEt.getText().toString().trim();
                    if (pname.isEmpty()) pname = "Commander";
                    int spd = Math.max(0, Math.min(6, spdSp.getSelectedItemPosition()));
                    prefs().edit().putString("lan_name", pname).putInt("lan_speed", spd).apply();
                    launchEngine(null, null, null, "lan", spd, pname);
                })
                .create();
        dlg.show();
    }

    // ------------------------------------------------------------------
    // View 6: Extras & Mod Links Dialog
    // ------------------------------------------------------------------

    private void showExtrasDialog() {
        LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setPadding(dp(16), dp(12), dp(16), dp(10));
        panel.setBackground(panelBg(245, 8, true));

        TextView info = smallLabel(cfg.title + "\n"
                + cfg.maps.size() + " maps \u2022 " + cfg.sides.size() + " factions \u2022 "
                + cfg.colors.size() + " MP colors \u2022 " + cfg.campaigns.size() + " campaign entries");
        info.setPadding(0, 0, 0, dp(10));
        panel.addView(info);

        if (cfg.modLinks.isEmpty()) {
            panel.addView(smallLabel("No external links declared in this mod's ClientDefinitions.ini / MainMenu.ini."));
        } else {
            for (ModShellConfig.ModLinkEntry link : cfg.modLinks) {
                TextView btn = smallButton(link.label.toUpperCase(Locale.ROOT), false, v -> {
                    playSfxButton();
                    try {
                        startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(link.url)));
                    } catch (Throwable t) {
                        Toast.makeText(this, "Cannot open " + link.url, Toast.LENGTH_SHORT).show();
                    }
                });
                LinearLayout.LayoutParams blp = new LinearLayout.LayoutParams(
                        ViewGroup.LayoutParams.MATCH_PARENT, dp(40));
                blp.bottomMargin = dp(6);
                panel.addView(btn, blp);
            }
        }
        new AlertDialog.Builder(this)
                .setTitle("Extras & Mod Info")
                .setView(panel)
                .setPositiveButton("Close", (d, w) -> playSfxReturn())
                .show();
    }

    // ------------------------------------------------------------------
    // Interactive CnCNet-Style Map Placement Preview & Fullscreen Picker
    // ------------------------------------------------------------------

    private void updateSlotColorBar(int slot) {
        if (slot < 0 || slot >= 8 || slotColorBars[slot] == null) return;
        int cpos = colorSpinners[slot] != null ? colorSpinners[slot].getSelectedItemPosition() : 0;
        int sw = (cpos <= 0 || cpos - 1 >= cfg.colors.size())
                ? 0xFF607080 : rgb(cfg.colors.get(cpos - 1).rgb, 255);
        slotColorBars[slot].setBackgroundColor(sw);
    }

    private void refreshPlacementPreviews() {
        if (mapPreviewView != null) mapPreviewView.invalidate();
        if (fullscreenPreviewView != null) fullscreenPreviewView.invalidate();
    }

    private int slotColorRgb(int slot) {
        int cpos = colorSpinners[slot] != null ? colorSpinners[slot].getSelectedItemPosition() : 0;
        if (cpos <= 0 || cpos - 1 >= cfg.colors.size()) return 0xFF3A4A5A;
        return rgb(cfg.colors.get(cpos - 1).rgb, 255);
    }

    private boolean isSlotActive(int slot) {
        if (slot == 0) return true;
        if (selectedMap != null && slot >= selectedMap.maxPlayers) return false;
        return diffSpinners[slot] != null && diffSpinners[slot].getSelectedItemPosition() > 0;
    }

    private int findSlotAtStart(int startIdx) {
        for (int s = 0; s < 8; ++s) {
            if (!isSlotActive(s) || startSpinners[s] == null) continue;
            if (startSpinners[s].getSelectedItemPosition() == startIdx + 1) return s;
        }
        return -1;
    }

    private void assignStartToSlot(int startIdx, int targetSlot) {
        // Clear any other slot using this starting spot so pins stay 1:1.
        for (int s = 0; s < 8; ++s) {
            if (startSpinners[s] != null && startSpinners[s].getSelectedItemPosition() == startIdx + 1) {
                startSpinners[s].setSelection(0);
            }
        }
        if (targetSlot >= 0 && targetSlot < 8 && startSpinners[targetSlot] != null) {
            startSpinners[targetSlot].setSelection(startIdx + 1);
            if (targetSlot > 0 && diffSpinners[targetSlot] != null &&
                    diffSpinners[targetSlot].getSelectedItemPosition() == 0) {
                diffSpinners[targetSlot].setSelection(2); // Activate as Medium AI
            }
        }
        playSfxDrop();
        refreshPlacementPreviews();
    }

    private void showPinMenu(View anchor, int startIdx) {
        PopupMenu pm = new PopupMenu(this, anchor);
        pm.getMenu().add(0, -1, 0, "Spot " + (startIdx + 1) + ": Unassign");
        int maxP = selectedMap != null ? Math.min(8, selectedMap.maxPlayers) : 8;
        pm.getMenu().add(0, 0, 1, "Spot " + (startIdx + 1) + " \u2192 YOU");
        for (int s = 1; s < maxP; ++s) {
            String tag = isSlotActive(s)
                    ? ("AI " + s + " (" + AI_DIFF_LABELS[diffSpinners[s].getSelectedItemPosition()] + ")")
                    : ("AI " + s + " (activate)");
            pm.getMenu().add(0, s, s + 1, "Spot " + (startIdx + 1) + " \u2192 " + tag);
        }
        pm.setOnMenuItemClickListener(item -> {
            assignStartToSlot(startIdx, item.getItemId());
            return true;
        });
        pm.show();
    }

    private void showFullscreenPlacementDialog() {
        if (selectedMap == null) return;
        FrameLayout wrap = new FrameLayout(this);
        wrap.setBackgroundColor(0xFF0A0D12);
        wrap.setPadding(dp(8), dp(8), dp(8), dp(8));
        fullscreenPreviewView = new MapPlacementPreviewView(true);
        wrap.addView(fullscreenPreviewView, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(300)));

        AlertDialog dlg = new AlertDialog.Builder(this)
                .setTitle("Starting Positions — " + selectedMap.name + " (tap any pin)")
                .setView(wrap)
                .setPositiveButton("Done", (d, w) -> playSfxButton())
                .create();
        dlg.setOnDismissListener(d -> fullscreenPreviewView = null);
        dlg.show();
    }

    private final class MapPlacementPreviewView extends View {
        private final boolean fullscreen;
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF dstRect = new RectF();
        private final float[] pinX = new float[8];
        private final float[] pinY = new float[8];
        private final boolean[] pinValid = new boolean[8];

        MapPlacementPreviewView(boolean fullscreen) {
            super(ModShellActivity.this);
            this.fullscreen = fullscreen;
            textPaint.setTypeface(Typeface.DEFAULT_BOLD);
            textPaint.setTextAlign(Paint.Align.CENTER);
        }

        @Override
        protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            int vw = getWidth(), vh = getHeight();
            if (vw <= 0 || vh <= 0) return;

            if (previewBmp != null && !previewBmp.isRecycled()) {
                float bw = previewBmp.getWidth(), bh = previewBmp.getHeight();
                float scale = Math.min(vw / Math.max(1f, bw), vh / Math.max(1f, bh));
                float dw = bw * scale, dh = bh * scale;
                dstRect.set((vw - dw) * 0.5f, (vh - dh) * 0.5f, (vw + dw) * 0.5f, (vh + dh) * 0.5f);
                canvas.drawBitmap(previewBmp, null, dstRect, paint);
            } else {
                dstRect.set(dp(6), dp(6), vw - dp(6), vh - dp(6));
                paint.setStyle(Paint.Style.FILL);
                paint.setColor(0x66161C24);
                canvas.drawRect(dstRect, paint);
                textPaint.setColor(rgb(cfg.labelColor, 180));
                textPaint.setTextSize(dp(11));
                canvas.drawText(selectedMap != null ? "No preview image" : "Select a map",
                        vw * 0.5f, vh * 0.5f, textPaint);
            }

            Arrays.fill(pinValid, false);
            if (selectedMap == null || selectedMap.waypointCount == 0) return;

            float radius = dp(fullscreen ? 16 : 11);
            for (int i = 0; i < 8; ++i) {
                float u = selectedMap.waypointU[i];
                float v = selectedMap.waypointV[i];
                if (Float.isNaN(u) || Float.isNaN(v)) continue;
                float cx = dstRect.left + u * dstRect.width();
                float cy = dstRect.top + v * dstRect.height();
                pinX[i] = cx;
                pinY[i] = cy;
                pinValid[i] = true;

                int assigned = findSlotAtStart(i);
                int fillColor = assigned >= 0 ? slotColorRgb(assigned) : 0xDD10161D;
                paint.setStyle(Paint.Style.FILL);
                paint.setColor(fillColor);
                canvas.drawCircle(cx, cy, radius, paint);

                paint.setStyle(Paint.Style.STROKE);
                paint.setStrokeWidth(dp(assigned >= 0 ? 2 : 1));
                paint.setColor(assigned >= 0 ? 0xFFFFFFFF : rgb(cfg.windowBorderColor, 240));
                canvas.drawCircle(cx, cy, radius, paint);

                double lum = (Color.red(fillColor) * 0.299 + Color.green(fillColor) * 0.587 + Color.blue(fillColor) * 0.114);
                textPaint.setColor(lum > 150 ? 0xFF101418 : 0xFFFFFFFF);
                textPaint.setTextSize(dp(fullscreen ? 12 : 9));
                Paint.FontMetrics fm = textPaint.getFontMetrics();
                String lbl = assigned == 0 ? "P" : (assigned > 0 ? ("A" + assigned) : String.valueOf(i + 1));
                canvas.drawText(lbl, cx, cy - (fm.ascent + fm.descent) * 0.5f, textPaint);
            }
        }

        @Override
        public boolean onTouchEvent(MotionEvent event) {
            if (event.getAction() != MotionEvent.ACTION_UP) return true;
            float x = event.getX(), y = event.getY();
            float hitR = dp(fullscreen ? 26 : 18);
            int best = -1;
            float bestD2 = hitR * hitR;
            for (int i = 0; i < 8; ++i) {
                if (!pinValid[i]) continue;
                float dx = x - pinX[i], dy = y - pinY[i];
                float d2 = dx * dx + dy * dy;
                if (d2 <= bestD2) {
                    bestD2 = d2;
                    best = i;
                }
            }
            if (best >= 0) {
                showPinMenu(this, best);
            } else if (!fullscreen) {
                playSfxButton();
                showFullscreenPlacementDialog();
            }
            return true;
        }
    }

    // ------------------------------------------------------------------
    // View 3: Full Mod-Themed Adaptive Options Screen
    // ------------------------------------------------------------------

    private File modRa2IniFile() {
        File ext = getExternalFilesDir(null);
        if (ext == null) ext = getFilesDir();
        return new File(ext, "Game/YR/Mods/" + cfg.modDir.getName() + "/RA2MD.INI");
    }

    private File launcherSettingsFile() {
        File internal = new File(getFilesDir(), "RA2Native/settings");
        if (Build.VERSION.SDK_INT >= 30 && Environment.isExternalStorageManager()) {
            File dir = new File(Environment.getExternalStorageDirectory(), "Documents/Ra2Native");
            if (dir.isDirectory() || dir.mkdirs()) return new File(dir, "settings");
        }
        File dir = internal.getParentFile();
        if (dir != null && !dir.isDirectory()) dir.mkdirs();
        return internal;
    }

    private Map<String, String> readKeyValues(File file) {
        Map<String, String> out = new LinkedHashMap<>();
        if (file == null || !file.isFile()) return out;
        try (FileInputStream in = new FileInputStream(file)) {
            byte[] buf = new byte[(int) Math.min(file.length(), 1 << 20)];
            int n = in.read(buf);
            for (String line : new String(buf, 0, Math.max(n, 0), StandardCharsets.UTF_8).split("\n")) {
                int eq = line.indexOf('=');
                if (eq > 0) out.put(line.substring(0, eq).trim(), line.substring(eq + 1).trim());
            }
        } catch (Exception ignored) {
        }
        return out;
    }

    private void writeKeyValues(File file, Map<String, String> map) {
        try {
            File dir = file.getParentFile();
            if (dir != null && !dir.isDirectory()) dir.mkdirs();
            StringBuilder sb = new StringBuilder();
            for (Map.Entry<String, String> e : map.entrySet()) {
                sb.append(e.getKey()).append('=').append(e.getValue()).append('\n');
            }
            try (FileOutputStream out = new FileOutputStream(file)) {
                out.write(sb.toString().getBytes(StandardCharsets.UTF_8));
            }
        } catch (Exception ignored) {
        }
    }

    private void showOptionsView() {
        viewMode = ViewMode.OPTIONS;
        root.removeAllViews();

        Bitmap bgBmp = optionsBgBmp != null ? optionsBgBmp : lobbyBgBmp;
        if (bgBmp != null) {
            ImageView bg = new ImageView(this);
            bg.setScaleType(ImageView.ScaleType.CENTER_CROP);
            bg.setImageBitmap(bgBmp);
            root.addView(bg, matchParent());
        } else {
            root.setBackgroundColor(rgb(cfg.bgColor, 255));
        }
        View scrim = new View(this);
        scrim.setBackgroundColor(0xA8000000);
        root.addView(scrim, matchParent());

        File ra2IniFile = modRa2IniFile();
        ModShellConfig.IniDoc ra2Ini = ra2IniFile.isFile() ? ModShellConfig.readIni(ra2IniFile) : new ModShellConfig.IniDoc();
        File settingsFile = launcherSettingsFile();
        Map<String, String> settings = readKeyValues(settingsFile);

        int initScore = parsePercent(ra2Ini.get("Sound", "ScoreVolume", "0.70"), 70);
        int initSfx = parsePercent(ra2Ini.get("Sound", "SoundVolume", "0.80"), 80);
        int initVoice = parsePercent(ra2Ini.get("Sound", "VoiceVolume", "0.90"), 90);
        int initScroll = clampInt(parseIntSafe(ra2Ini.get("Options", "ScrollRate", "3"), 3), 0, 6);
        int initDetail = clampInt(parseIntSafe(ra2Ini.get("Options", "DetailLevel", "2"), 2), 0, 2);
        boolean initTooltips = !"no".equalsIgnoreCase(ra2Ini.get("Options", "ToolTips", "yes"))
                && !"0".equals(ra2Ini.get("Options", "ToolTips", "1"));

        LinearLayout outer = new LinearLayout(this);
        outer.setOrientation(LinearLayout.VERTICAL);
        outer.setPadding(dp(12), dp(10), dp(12), dp(10));
        root.addView(outer, matchParent());

        TextView header = new TextView(this);
        header.setText(cfg.title + " \u2014 Options");
        header.setTextColor(rgb(cfg.windowBorderColor, 255));
        header.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        header.setTypeface(Typeface.DEFAULT_BOLD);
        header.setPadding(0, 0, 0, dp(8));
        outer.addView(header);

        LinearLayout body = new LinearLayout(this);
        body.setOrientation(LinearLayout.HORIZONTAL);
        outer.addView(body, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        // LEFT PANE: Audio & Display
        LinearLayout leftPane = makeOptionPane();
        LinearLayout.LayoutParams lpLeft = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 0.5f);
        lpLeft.rightMargin = dp(8);
        body.addView(leftPane, lpLeft);
        ScrollView leftScroll = new ScrollView(this);
        LinearLayout leftList = new LinearLayout(this);
        leftList.setOrientation(LinearLayout.VERTICAL);
        leftScroll.addView(leftList);
        leftPane.addView(leftScroll, matchParent());

        leftList.addView(sectionHeader("AUDIO & DISPLAY"));
        CheckBox cbMenuMusic = addOptionCheck(leftList, "Mod Menu Music", musicEnabled);
        cbMenuMusic.setOnCheckedChangeListener((b, chk) -> {
            musicEnabled = chk;
            playSfxCheck();
            if (chk) startMenuMusic();
            else pauseMenuMusic();
        });
        CheckBox cbMenuSfx = addOptionCheck(leftList, "UI Click Sounds", sfxEnabled);
        cbMenuSfx.setOnCheckedChangeListener((b, chk) -> {
            sfxEnabled = chk;
            if (chk) playSfxCheck();
        });

        SeekBar sbMusic = addLabeledSeekBar(leftList, "In-Game Music Volume", 100, initScore, "%");
        SeekBar sbSfx = addLabeledSeekBar(leftList, "In-Game SFX Volume", 100, initSfx, "%");
        SeekBar sbVoice = addLabeledSeekBar(leftList, "In-Game Voice Volume", 100, initVoice, "%");
        SeekBar sbScroll = addLabeledSeekBar(leftList, "Scroll Speed", 6, initScroll, "");
        Spinner spDetail = addLabeledSpinner(leftList, "Detail Level", Arrays.asList("Low", "Medium", "High"), initDetail);
        CheckBox cbTooltips = addOptionCheck(leftList, "In-Game Tooltips", initTooltips);
        Spinner spScaling = addLabeledSpinner(leftList, "Display Scaling", Arrays.asList("Sharp", "Smooth"),
                "smooth".equals(settings.get("enh_scaling")) ? 1 : 0);
        CheckBox cbVsync = addOptionCheck(leftList, "VSync", "on".equals(settings.get("enh_vsync")));
        CheckBox cbHdVeh = addOptionCheck(leftList, "HD Vehicles", "on".equals(settings.get("enh_hdvehicles")));

        // RIGHT PANE: Controls & Shell
        LinearLayout rightPane = makeOptionPane();
        body.addView(rightPane, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 0.5f));
        ScrollView rightScroll = new ScrollView(this);
        LinearLayout rightList = new LinearLayout(this);
        rightList.setOrientation(LinearLayout.VERTICAL);
        rightScroll.addView(rightList);
        rightPane.addView(rightScroll, matchParent());

        rightList.addView(sectionHeader("CONTROLS & SHELL"));
        String curCtrl = settings.getOrDefault("enh_controls", "mobile");
        boolean isPc = "classic".equals(curCtrl) || "modern".equals(curCtrl);
        Spinner spProfile = addLabeledSpinner(rightList, "Control Profile",
                Arrays.asList("Mobile (Touch)", "PC (Mouse)"), isPc ? 1 : 0);
        Spinner spModMenu = addLabeledSpinner(rightList, "Mod Menu Mode",
                Arrays.asList("CnCNet Shell", "Classic Menu"),
                "classic".equals(settings.get("enh_modmenu")) ? 1 : 0);
        List<String> camVals = Arrays.asList("50", "100", "150", "200");
        int camIdx = Math.max(0, camVals.indexOf(settings.getOrDefault("enh_camspeed", "100")));
        Spinner spCam = addLabeledSpinner(rightList, "Camera Speed",
                Arrays.asList("50%", "100%", "150%", "200%"), camIdx);
        Spinner spTwo = addLabeledSpinner(rightList, "Two-Finger Tap",
                Arrays.asList("Right Click", "Nothing"),
                "none".equals(settings.get("enh_twofinger")) ? 1 : 0);
        CheckBox cbZoom = addOptionCheck(rightList, "Pinch Zoom", !"off".equals(settings.get("enh_zoomgestures")));
        CheckBox cbEdge = addOptionCheck(rightList, "Edge Scrolling", !"off".equals(settings.get("enh_edgescroll")));
        CheckBox cbTapAgain = addOptionCheck(rightList, "Tap Again to Deploy", !"off".equals(settings.get("enh_tapagain")));
        CheckBox cbDoubleTap = addOptionCheck(rightList, "Double-Tap Type Select", !"off".equals(settings.get("enh_doubletap")));
        CheckBox cbHaptics = addOptionCheck(rightList, "Haptics", "on".equals(settings.get("enh_haptics")));
        CheckBox cbPerf = addOptionCheck(rightList, "Performance Stats", "on".equals(settings.get("enh_perflog")));

        // Bottom Bar
        LinearLayout bottomBar = new LinearLayout(this);
        bottomBar.setOrientation(LinearLayout.HORIZONTAL);
        bottomBar.setGravity(Gravity.CENTER_VERTICAL);
        bottomBar.setPadding(0, dp(8), 0, 0);

        bottomBar.addView(smallButton("BACK", false, v -> {
            playSfxReturn();
            showMainMenu();
        }), new LinearLayout.LayoutParams(dp(110), dp(42)));

        View spacer1 = new View(this);
        bottomBar.addView(spacer1, new LinearLayout.LayoutParams(0, 1, 1f));

        TextView classicBtn = smallButton("CLASSIC OPTIONS", false, v -> {
            playSfxButton();
            launchEngine(null, null, null, "options");
        });
        LinearLayout.LayoutParams cLp = new LinearLayout.LayoutParams(dp(160), dp(42));
        cLp.rightMargin = dp(8);
        bottomBar.addView(classicBtn, cLp);

        bottomBar.addView(smallButton("SAVE & APPLY", true, v -> {
            playSfxButton();
            prefs().edit()
                    .putBoolean("shell_music", cbMenuMusic.isChecked())
                    .putBoolean("shell_sfx", cbMenuSfx.isChecked())
                    .apply();

            Map<String, Map<String, String>> iniPatch = new LinkedHashMap<>();
            Map<String, String> snd = new LinkedHashMap<>();
            snd.put("ScoreVolume", String.format(Locale.US, "%.2f", sbMusic.getProgress() / 100.0f));
            snd.put("SoundVolume", String.format(Locale.US, "%.2f", sbSfx.getProgress() / 100.0f));
            snd.put("VoiceVolume", String.format(Locale.US, "%.2f", sbVoice.getProgress() / 100.0f));
            iniPatch.put("Sound", snd);
            Map<String, String> opts = new LinkedHashMap<>();
            opts.put("ScrollRate", String.valueOf(sbScroll.getProgress()));
            opts.put("DetailLevel", String.valueOf(spDetail.getSelectedItemPosition()));
            opts.put("ToolTips", cbTooltips.isChecked() ? "yes" : "no");
            iniPatch.put("Options", opts);
            ModShellConfig.patchIniSection(ra2IniFile, iniPatch);

            Map<String, String> updated = readKeyValues(settingsFile);
            updated.put("enh_scaling", spScaling.getSelectedItemPosition() == 1 ? "smooth" : "sharp");
            updated.put("enh_vsync", cbVsync.isChecked() ? "on" : "off");
            updated.put("enh_hdvehicles", cbHdVeh.isChecked() ? "on" : "off");
            updated.put("enh_controls", spProfile.getSelectedItemPosition() == 1 ? "classic" : "mobile");
            updated.put("enh_modmenu", spModMenu.getSelectedItemPosition() == 1 ? "classic" : "shell");
            updated.put("enh_camspeed", camVals.get(Math.max(0, Math.min(camVals.size() - 1, spCam.getSelectedItemPosition()))));
            updated.put("enh_twofinger", spTwo.getSelectedItemPosition() == 1 ? "none" : "rightclick");
            updated.put("enh_zoomgestures", cbZoom.isChecked() ? "on" : "off");
            updated.put("enh_edgescroll", cbEdge.isChecked() ? "on" : "off");
            updated.put("enh_tapagain", cbTapAgain.isChecked() ? "on" : "off");
            updated.put("enh_doubletap", cbDoubleTap.isChecked() ? "on" : "off");
            updated.put("enh_haptics", cbHaptics.isChecked() ? "on" : "off");
            updated.put("enh_perflog", cbPerf.isChecked() ? "on" : "off");
            writeKeyValues(settingsFile, updated);

            Toast.makeText(this, "Options saved", Toast.LENGTH_SHORT).show();
            showMainMenu();
        }), new LinearLayout.LayoutParams(dp(160), dp(42)));

        outer.addView(bottomBar, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    private LinearLayout makeOptionPane() {
        LinearLayout pane = new LinearLayout(this);
        pane.setOrientation(LinearLayout.VERTICAL);
        pane.setBackground(panelBg(215, 6, false));
        pane.setPadding(dp(12), dp(10), dp(12), dp(10));
        return pane;
    }

    private TextView sectionHeader(String text) {
        TextView hdr = new TextView(this);
        hdr.setText(text);
        hdr.setTextColor(rgb(cfg.windowBorderColor, 235));
        hdr.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
        hdr.setTypeface(Typeface.DEFAULT_BOLD);
        hdr.setPadding(0, dp(2), 0, dp(6));
        return hdr;
    }

    private CheckBox addOptionCheck(LinearLayout parent, String text, boolean checked) {
        CheckBox cb = new CheckBox(this);
        cb.setText(text);
        cb.setChecked(checked);
        cb.setTextColor(rgb(cfg.labelColor, 245));
        cb.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        cb.setSingleLine(true);
        cb.setEllipsize(TextUtils.TruncateAt.END);
        cb.setOnClickListener(v -> playSfxCheck());
        parent.addView(cb, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(32)));
        return cb;
    }

    private SeekBar addLabeledSeekBar(LinearLayout parent, String label, int max, int value, final String suffix) {
        LinearLayout wrap = new LinearLayout(this);
        wrap.setOrientation(LinearLayout.VERTICAL);
        LinearLayout.LayoutParams wlp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        wlp.bottomMargin = dp(4);
        LinearLayout top = new LinearLayout(this);
        top.setOrientation(LinearLayout.HORIZONTAL);
        TextView lbl = smallLabel(label);
        top.addView(lbl, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        final TextView valTv = smallLabel(value + suffix);
        valTv.setTextColor(rgb(cfg.windowBorderColor, 245));
        top.addView(valTv);
        wrap.addView(top);

        SeekBar sb = new SeekBar(this);
        sb.setMax(max);
        sb.setProgress(clampInt(value, 0, max));
        sb.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) {
                valTv.setText(progress + suffix);
            }

            @Override
            public void onStartTrackingTouch(SeekBar seekBar) {
            }

            @Override
            public void onStopTrackingTouch(SeekBar seekBar) {
            }
        });
        wrap.addView(sb, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        parent.addView(wrap, wlp);
        return sb;
    }

    private void showLaunchOverlay(String message) {
        if (launchOverlay != null && root != null) {
            root.removeView(launchOverlay);
        }
        LinearLayout overlay = new LinearLayout(this);
        overlay.setOrientation(LinearLayout.VERTICAL);
        overlay.setGravity(Gravity.CENTER);
        overlay.setBackgroundColor(0xD8080A0E);
        overlay.setClickable(true);
        overlay.setFocusable(true);
        TextView tv = new TextView(this);
        tv.setText(message);
        tv.setTextColor(rgb(cfg != null ? cfg.labelColor : 0xF5F5EB, 255));
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        overlay.addView(tv);
        launchOverlay = overlay;
        root.addView(overlay, matchParent());
    }

    // ------------------------------------------------------------------
    // Mod Theme Music & UI SFX (best-effort, zero crash on unsupported codecs)
    // ------------------------------------------------------------------

    private void initSoundEffects() {
        try {
            if (soundPool != null) {
                soundPool.release();
                soundPool = null;
            }
            AudioAttributes attrs = new AudioAttributes.Builder()
                    .setUsage(AudioAttributes.USAGE_GAME)
                    .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                    .build();
            soundPool = new SoundPool.Builder().setMaxStreams(4).setAudioAttributes(attrs).build();
            if (cfg.sfxButton != null) sfxBtnId = soundPool.load(cfg.sfxButton.getAbsolutePath(), 1);
            if (cfg.sfxCheckbox != null) sfxChkId = soundPool.load(cfg.sfxCheckbox.getAbsolutePath(), 1);
            if (cfg.sfxReturn != null) sfxRetId = soundPool.load(cfg.sfxReturn.getAbsolutePath(), 1);
            if (cfg.sfxDropdown != null) sfxDropId = soundPool.load(cfg.sfxDropdown.getAbsolutePath(), 1);
            if (cfg.sfxGameCreated != null) sfxLaunchId = soundPool.load(cfg.sfxGameCreated.getAbsolutePath(), 1);
            else if (cfg.sfxJoinGame != null) sfxLaunchId = soundPool.load(cfg.sfxJoinGame.getAbsolutePath(), 1);
        } catch (Throwable ignored) {
            soundPool = null;
        }
    }

    private void playSfx(int id) {
        if (!sfxEnabled || soundPool == null || id == 0) return;
        try {
            soundPool.play(id, 0.7f, 0.7f, 1, 0, 1.0f);
        } catch (Throwable ignored) {
        }
    }

    private void playSfxButton() { playSfx(sfxBtnId); }
    private void playSfxCheck() { playSfx(sfxChkId != 0 ? sfxChkId : sfxBtnId); }
    private void playSfxReturn() { playSfx(sfxRetId != 0 ? sfxRetId : sfxBtnId); }
    private void playSfxDrop() { playSfx(sfxDropId != 0 ? sfxDropId : sfxBtnId); }
    private void playSfxLaunch() { playSfx(sfxLaunchId != 0 ? sfxLaunchId : sfxBtnId); }

    private void startMenuMusic() {
        if (!musicEnabled || cfg == null || cfg.menuMusic == null) return;
        try {
            if (musicPlayer != null) {
                if (!musicPlayer.isPlaying()) musicPlayer.start();
                return;
            }
            MediaPlayer mp = new MediaPlayer();
            mp.setAudioAttributes(new AudioAttributes.Builder()
                    .setUsage(AudioAttributes.USAGE_GAME)
                    .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                    .build());
            mp.setDataSource(cfg.menuMusic.getAbsolutePath());
            mp.setLooping(true);
            mp.setVolume(0.55f, 0.55f);
            mp.setOnPreparedListener(player -> {
                if (musicEnabled && !isFinishing() && !isDestroyed()) {
                    try {
                        player.start();
                    } catch (Throwable ignored) {
                    }
                }
            });
            mp.setOnErrorListener((player, what, extra) -> {
                try {
                    player.release();
                } catch (Throwable ignored) {
                }
                if (musicPlayer == player) musicPlayer = null;
                return true;
            });
            musicPlayer = mp;
            mp.prepareAsync();
        } catch (Throwable ignored) {
            if (musicPlayer != null) {
                try {
                    musicPlayer.release();
                } catch (Throwable ignored2) {
                }
                musicPlayer = null;
            }
        }
    }

    private void pauseMenuMusic() {
        if (musicPlayer == null) return;
        try {
            if (musicPlayer.isPlaying()) musicPlayer.pause();
        } catch (Throwable ignored) {
        }
    }

    private void releaseAudio() {
        if (musicPlayer != null) {
            try {
                musicPlayer.stop();
            } catch (Throwable ignored) {
            }
            try {
                musicPlayer.release();
            } catch (Throwable ignored) {
            }
            musicPlayer = null;
        }
        if (soundPool != null) {
            try {
                soundPool.release();
            } catch (Throwable ignored) {
            }
            soundPool = null;
        }
        sfxBtnId = sfxChkId = sfxRetId = sfxDropId = sfxLaunchId = 0;
    }

    private static int parsePercent(String raw, int fallback) {
        try {
            float v = Float.parseFloat(raw.trim());
            return clampInt(Math.round(v <= 1.0f ? v * 100.0f : v), 0, 100);
        } catch (Exception e) {
            return fallback;
        }
    }

    private static int parseIntSafe(String raw, int fallback) {
        try {
            return Integer.parseInt(raw.trim());
        } catch (Exception e) {
            return fallback;
        }
    }

    private static int clampInt(int v, int lo, int hi) {
        return Math.max(lo, Math.min(hi, v));
    }

    private int pickSideIndex(Spinner sp) {
        if (sp == null) return -2;
        int pos = sp.getSelectedItemPosition();
        return (pos <= 0 || pos - 1 >= cfg.sides.size()) ? -2 : cfg.sides.get(pos - 1).internalIndex;
    }

    private int pickColorIndex(Spinner sp) {
        if (sp == null) return -2;
        int pos = sp.getSelectedItemPosition();
        return (pos <= 0 || pos - 1 >= cfg.colors.size()) ? -2 : cfg.colors.get(pos - 1).gameIndex;
    }

    private String pickColorName(Spinner sp) {
        if (sp == null) return "";
        int pos = sp.getSelectedItemPosition();
        return (pos <= 0 || pos - 1 >= cfg.colors.size()) ? "" : cfg.colors.get(pos - 1).name;
    }

    private int pickStart(Spinner sp) {
        if (sp == null) return -2;
        int pos = sp.getSelectedItemPosition();
        return pos <= 0 ? -2 : (pos - 1);
    }

    private int pickTeam(Spinner sp) {
        if (sp == null) return -1;
        int pos = sp.getSelectedItemPosition();
        return pos <= 0 ? -1 : (pos - 1);
    }

    private TextView smallLabel(String text) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(rgb(cfg.labelColor, 225));
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        return tv;
    }

    private TextView smallButton(String text, boolean primary, View.OnClickListener onClick) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(rgb(primary ? 0xFFFFFF : cfg.labelColor, 255));
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, primary ? 13 : 11);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        tv.setGravity(Gravity.CENTER);
        tv.setBackground(panelBg(primary ? 240 : 195, 6, primary));
        tv.setClickable(true);
        tv.setFocusable(true);
        tv.setOnClickListener(onClick);
        return tv;
    }

    private Spinner factionSpinner(final List<String> sideNames) {
        Spinner sp = new Spinner(this);
        sp.setPadding(0, 0, 0, 0);
        sp.setMinimumHeight(0);
        sp.setMinimumWidth(0);
        ArrayAdapter<String> adapter = new ArrayAdapter<String>(this, 0, sideNames) {
            @Override
            public View getView(int pos, View convert, ViewGroup parent) {
                return buildFactionItemView(sideNames, pos, convert, false);
            }

            @Override
            public View getDropDownView(int pos, View convert, ViewGroup parent) {
                return buildFactionItemView(sideNames, pos, convert, true);
            }
        };
        sp.setAdapter(adapter);
        sp.setBackground(panelBg(230, 3, false));
        return sp;
    }

    private View buildFactionItemView(List<String> sideNames, int pos, View convert, boolean dropdown) {
        LinearLayout row;
        ImageView iv;
        TextView tv;
        if (convert instanceof LinearLayout && ((LinearLayout) convert).getChildCount() == 2
                && ((LinearLayout) convert).getChildAt(0) instanceof ImageView) {
            row = (LinearLayout) convert;
            iv = (ImageView) row.getChildAt(0);
            tv = (TextView) row.getChildAt(1);
        } else {
            row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            row.setGravity(Gravity.CENTER_VERTICAL);
            iv = new ImageView(this);
            iv.setScaleType(ImageView.ScaleType.FIT_CENTER);
            row.addView(iv);
            tv = new TextView(this);
            tv.setSingleLine(true);
            tv.setEllipsize(TextUtils.TruncateAt.END);
            tv.setIncludeFontPadding(false);
            tv.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
            row.addView(tv, new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        }

        row.setLayoutParams(new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                dropdown ? ViewGroup.LayoutParams.WRAP_CONTENT : ViewGroup.LayoutParams.MATCH_PARENT));

        if (dropdown) {
            row.setPadding(dp(10), dp(8), dp(10), dp(8));
            row.setBackgroundColor(rgb(cfg.bgColor, 250));
        } else {
            row.setPadding(dp(4), 0, dp(3), 0);
            row.setBackgroundColor(Color.TRANSPARENT);
        }

        LinearLayout.LayoutParams ivLp = new LinearLayout.LayoutParams(
                dp(dropdown ? 30 : 22), dp(dropdown ? 18 : 14));
        ivLp.rightMargin = dp(dropdown ? 8 : 4);
        iv.setLayoutParams(ivLp);

        Bitmap bmp = null;
        if (pos == 0) {
            bmp = randomFlagBmp;
        } else if (pos - 1 < sideFlagBmps.size()) {
            bmp = sideFlagBmps.get(pos - 1);
        }
        if (bmp != null) {
            iv.setImageBitmap(bmp);
            iv.setVisibility(View.VISIBLE);
        } else {
            iv.setImageDrawable(null);
            iv.setVisibility(View.GONE);
        }

        tv.setText(pos >= 0 && pos < sideNames.size() ? sideNames.get(pos) : "");
        tv.setTextColor(rgb(cfg.labelColor, 255));
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, dropdown ? 12 : 11);
        return row;
    }

    private Spinner colorSpinner(final List<String> colorNames) {
        Spinner sp = new Spinner(this);
        sp.setPadding(0, 0, 0, 0);
        sp.setMinimumHeight(0);
        sp.setMinimumWidth(0);
        ArrayAdapter<String> adapter = new ArrayAdapter<String>(this, 0, colorNames) {
            @Override
            public View getView(int pos, View convert, ViewGroup parent) {
                return buildColorItemView(colorNames, pos, convert, false);
            }

            @Override
            public View getDropDownView(int pos, View convert, ViewGroup parent) {
                return buildColorItemView(colorNames, pos, convert, true);
            }
        };
        sp.setAdapter(adapter);
        sp.setBackground(panelBg(230, 3, false));
        return sp;
    }

    private View buildColorItemView(List<String> colorNames, int pos, View convert, boolean dropdown) {
        LinearLayout row;
        View swatch;
        TextView tv;
        if (convert instanceof LinearLayout && ((LinearLayout) convert).getChildCount() == 2
                && !( ((LinearLayout) convert).getChildAt(0) instanceof ImageView)) {
            row = (LinearLayout) convert;
            swatch = row.getChildAt(0);
            tv = (TextView) row.getChildAt(1);
        } else {
            row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            row.setGravity(Gravity.CENTER_VERTICAL);
            swatch = new View(this);
            row.addView(swatch);
            tv = new TextView(this);
            tv.setSingleLine(true);
            tv.setEllipsize(TextUtils.TruncateAt.END);
            tv.setIncludeFontPadding(false);
            tv.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
            row.addView(tv, new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        }

        row.setLayoutParams(new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                dropdown ? ViewGroup.LayoutParams.WRAP_CONTENT : ViewGroup.LayoutParams.MATCH_PARENT));

        if (dropdown) {
            row.setPadding(dp(10), dp(8), dp(10), dp(8));
            row.setBackgroundColor(rgb(cfg.bgColor, 250));
        } else {
            row.setPadding(dp(4), 0, dp(2), 0);
            row.setBackgroundColor(Color.TRANSPARENT);
        }

        LinearLayout.LayoutParams swLp = new LinearLayout.LayoutParams(
                dp(dropdown ? 14 : 10), dp(dropdown ? 16 : 14));
        swLp.rightMargin = dp(dropdown ? 8 : 4);
        swatch.setLayoutParams(swLp);
        int swColor = (pos <= 0 || pos - 1 >= cfg.colors.size())
                ? 0xFF707880 : rgb(cfg.colors.get(pos - 1).rgb, 255);
        swatch.setBackgroundColor(swColor);

        tv.setText(pos >= 0 && pos < colorNames.size() ? colorNames.get(pos) : "");
        tv.setTextColor(rgb(cfg.labelColor, 255));
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, dropdown ? 12 : 11);
        return row;
    }

    private Spinner styledSpinner(List<String> items) {
        return styledSpinner(items, false);
    }

    private Spinner styledSpinner(final List<String> items, final boolean centered) {
        Spinner sp = new Spinner(this);
        sp.setPadding(0, 0, 0, 0);
        sp.setMinimumHeight(0);
        sp.setMinimumWidth(0);
        ArrayAdapter<String> adapter = new ArrayAdapter<String>(this, 0, items) {
            @Override
            public View getView(int pos, View convert, ViewGroup parent) {
                TextView tv = (convert instanceof TextView) ? (TextView) convert : new TextView(ModShellActivity.this);
                tv.setLayoutParams(new ViewGroup.LayoutParams(
                        ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
                tv.setText(pos >= 0 && pos < items.size() ? items.get(pos) : "");
                tv.setTextColor(rgb(cfg.labelColor, 255));
                tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
                tv.setSingleLine(true);
                tv.setEllipsize(TextUtils.TruncateAt.END);
                tv.setIncludeFontPadding(false);
                tv.setMinHeight(0);
                tv.setMinimumHeight(0);
                tv.setGravity(centered ? Gravity.CENTER : (Gravity.CENTER_VERTICAL | Gravity.START));
                tv.setPadding(dp(centered ? 2 : 5), 0, dp(centered ? 2 : 4), 0);
                tv.setBackgroundColor(Color.TRANSPARENT);
                return tv;
            }

            @Override
            public View getDropDownView(int pos, View convert, ViewGroup parent) {
                TextView tv = (convert instanceof TextView) ? (TextView) convert : new TextView(ModShellActivity.this);
                tv.setLayoutParams(new ViewGroup.LayoutParams(
                        ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
                tv.setText(pos >= 0 && pos < items.size() ? items.get(pos) : "");
                tv.setTextColor(rgb(cfg.labelColor, 255));
                tv.setBackgroundColor(rgb(cfg.bgColor, 250));
                tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
                tv.setSingleLine(true);
                tv.setEllipsize(TextUtils.TruncateAt.END);
                tv.setPadding(dp(12), dp(9), dp(12), dp(9));
                tv.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
                return tv;
            }
        };
        sp.setAdapter(adapter);
        sp.setBackground(panelBg(230, 3, false));
        return sp;
    }

    private void recyclePreview() {
        if (previewBmp != null) {
            previewBmp.recycle();
            previewBmp = null;
        }
        refreshPlacementPreviews();
    }

    private FrameLayout.LayoutParams matchParent() {
        return new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT);
    }

    private static Bitmap decodeBounded(File f, int maxDim) {
        if (f == null || !f.isFile()) return null;
        try {
            BitmapFactory.Options bounds = new BitmapFactory.Options();
            bounds.inJustDecodeBounds = true;
            BitmapFactory.decodeFile(f.getAbsolutePath(), bounds);
            int sample = 1;
            int biggest = Math.max(bounds.outWidth, bounds.outHeight);
            while (biggest / sample > maxDim) sample *= 2;
            BitmapFactory.Options opts = new BitmapFactory.Options();
            opts.inSampleSize = sample;
            opts.inPreferredConfig = Bitmap.Config.ARGB_8888;
            return BitmapFactory.decodeFile(f.getAbsolutePath(), opts);
        } catch (Throwable ignored) {
            return null;
        }
    }
}
