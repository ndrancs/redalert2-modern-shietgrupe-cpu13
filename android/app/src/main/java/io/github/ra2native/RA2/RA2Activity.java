package io.github.ra2native.RA2;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.res.ColorStateList;
import android.database.Cursor;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.provider.DocumentsContract;
import android.provider.Settings;
import android.text.TextUtils;
import android.util.Log;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * SDL's activity plus the folder picker the native game-file setup uses
 * (hostos::pick_import_folder in platform/android).
 *
 * Two ways to use the picked folder, both never modifying it:
 * - read in place when its tree URI maps to a real path the app may read (the system Files
 *   provider; "All files access" on Android 11+, or the app-specific external folder): the
 *   native engine reads the game files where they are, nothing is copied;
 * - otherwise the tree is copied into the app's own staging folder (ImportSource) and the
 *   native import copies the game's data files into GameData.
 *
 * The copy is transactional: it goes into a fresh temporary folder, and only a complete tree
 * replaces the staging folder. A cancelled or failed copy changes nothing, and GameData is only
 * replaced by the native import after the staged files validate.
 */
public class RA2Activity extends SDLActivity {
    static final String EXTRA_ANDROID_GAME = "ra2_android_game";
    static final String EXTRA_SKIRMISH_LAUNCH = "ra2_skirmish_launch";
    static final String EXTRA_CAMPAIGN_LAUNCH = "ra2_campaign_launch";
    static final String EXTRA_GAME_MODE = "ra2_game_mode";
    static final String EXTRA_GAME_OPTIONS = "ra2_game_options";
    static final String EXTRA_MENU_ACTION = "ra2_menu_action";
    static final String EXTRA_MAP_CATALOG = "ra2_map_catalog";
    static final String EXTRA_MOD_SHELL = "ra2_mod_shell";
    static final String EXTRA_LAN_GAMESPEED = "ra2_lan_gamespeed";
    static final String EXTRA_LAN_PLAYERNAME = "ra2_lan_playername";
    static final String EXTRA_LAN_PEERS = "ra2_lan_peers";
    static final String EXTRA_LAN_OPTIONS = "ra2_lan_options";
    static final String EXTRA_LOADING_META = "ra2_loading_meta";
    private static final String TAG = "RA2Import";
    private static final int REQUEST_TREE = 0x5241;   // 'RA'
    private static RA2Activity instance;
    private static String pendingDestination;
    private static boolean picking;        // the tree picker is showing
    private static boolean askedForAccess; // the All-files-access page was opened once

    // Adaptive mod-derived native loading screen overlay state
    private FrameLayout loadingOverlay;
    private ProgressBar loadingBar;
    private TextView loadingStageText;
    private TextView loadingPctText;
    private TextView loadingHintText;
    private int loadingProgressValue = 0;
    private final List<Bitmap> loadingBitmaps = new ArrayList<>();
    private final Handler loadingHandler = new Handler(Looper.getMainLooper());
    private Runnable loadingFailsafe;

    // Implemented in platform/android/host_android.cpp: the folder to use (a real path read in
    // place, or the staging folder of a copy), or "" when the user cancelled or it failed.
    public static native void nativeFolderChosen(String path);

    /** A short vibration for the Enhancements Haptics setting (called from native). */
    public static void vibrate(int milliseconds) {
        RA2Activity activity = instance;
        if (activity == null || milliseconds <= 0) {
            return;
        }
        try {
            android.os.Vibrator vibrator =
                    (android.os.Vibrator) activity.getSystemService(android.content.Context.VIBRATOR_SERVICE);
            if (vibrator == null || !vibrator.hasVibrator()) {
                return;
            }
            if (Build.VERSION.SDK_INT >= 26) {
                vibrator.vibrate(android.os.VibrationEffect.createOneShot(
                        milliseconds, android.os.VibrationEffect.DEFAULT_AMPLITUDE));
            } else {
                vibrator.vibrate(milliseconds);
            }
        } catch (Exception e) {
            Log.w(TAG, "vibrate", e);
        }
    }

    @Override
    protected String[] getLibraries() {
        String[] libraries = super.getLibraries();
        SessionLog.i(this, "native libraries to load: " + java.util.Arrays.toString(libraries));
        return libraries;
    }

    @Override
    protected String[] getArguments() {
        Intent intent = getIntent();
        String game = intent != null ? intent.getStringExtra(EXTRA_ANDROID_GAME) : null;
        if ("ra2".equals(game) || "yr".equals(game)) {
            String[] arguments = new String[] {"--game=" + game};
            SessionLog.i(this, "Android launcher handoff: SDL arguments " + java.util.Arrays.toString(arguments));
            return arguments;
        }
        return super.getArguments();
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        applyModLaunchExtras(getIntent());
        applyTestEnvironment(getIntent());
        super.onCreate(savedInstanceState);
        instance = this;
        setupLoadingOverlay(getIntent());
        SessionLog.i(this, "game activity: onCreate (the native libraries are loaded)");
        // After a crash: offer to export the last session's log and crash records.
        Diagnostics.promptIfCrashed(this);
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        applyModLaunchExtras(intent);
        applyTestEnvironment(intent);
        setupLoadingOverlay(intent);
    }

    /** Configures direct skirmish launch extras from ModShellActivity (debug and release). */
    private void applyModLaunchExtras(Intent intent) {
        String catalog = intent == null ? null : intent.getStringExtra(EXTRA_MAP_CATALOG);
        setOrUnsetEnv("RA2_NATIVE_MAP_CATALOG", catalog != null && catalog.matches("maps-[0-9]+\\.tsv")
                ? new File(getCacheDir(), catalog).getAbsolutePath() : null);
        String skirmishPath = intent != null ? intent.getStringExtra(EXTRA_SKIRMISH_LAUNCH) : null;
        if (skirmishPath != null && !skirmishPath.isEmpty()) {
            if (new File(skirmishPath).isFile()) {
                setOrUnsetEnv("RA2_NATIVE_SKIRMISH_LAUNCH", skirmishPath);
            } else {
                setOrUnsetEnv("RA2_NATIVE_SKIRMISH_LAUNCH", null);
            }
            intent.removeExtra(EXTRA_SKIRMISH_LAUNCH);
        } else {
            setOrUnsetEnv("RA2_NATIVE_SKIRMISH_LAUNCH", null);
        }
        String campPath = intent != null ? intent.getStringExtra(EXTRA_CAMPAIGN_LAUNCH) : null;
        if (campPath != null && !campPath.isEmpty()) {
            if (new File(campPath).isFile()) {
                setOrUnsetEnv("RA2_NATIVE_CAMPAIGN_LAUNCH", campPath);
            } else {
                setOrUnsetEnv("RA2_NATIVE_CAMPAIGN_LAUNCH", null);
            }
            intent.removeExtra(EXTRA_CAMPAIGN_LAUNCH);
        } else {
            setOrUnsetEnv("RA2_NATIVE_CAMPAIGN_LAUNCH", null);
        }
        setOrUnsetEnv("RA2_NATIVE_GAME_MODE",
                intent != null ? intent.getStringExtra(EXTRA_GAME_MODE) : null);
        setOrUnsetEnv("RA2_NATIVE_GAME_OPTIONS",
                intent != null ? intent.getStringExtra(EXTRA_GAME_OPTIONS) : null);
        String menuAction = intent != null ? intent.getStringExtra(EXTRA_MENU_ACTION) : null;
        setOrUnsetEnv("RA2_NATIVE_MENU_ACTION", menuAction);
        if (intent != null && menuAction != null) {
            intent.removeExtra(EXTRA_MENU_ACTION);
        }
        boolean modShell = intent != null && intent.getBooleanExtra(EXTRA_MOD_SHELL, false);
        setOrUnsetEnv("RA2_NATIVE_MOD_SHELL", modShell ? "1" : null);
        String lanSpeed = intent != null ? intent.getStringExtra(EXTRA_LAN_GAMESPEED) : null;
        setOrUnsetEnv("RA2_NATIVE_LAN_GAMESPEED", lanSpeed);
        if (intent != null && lanSpeed != null) {
            intent.removeExtra(EXTRA_LAN_GAMESPEED);
        }
        String lanName = intent != null ? intent.getStringExtra(EXTRA_LAN_PLAYERNAME) : null;
        setOrUnsetEnv("RA2_NATIVE_LAN_PLAYERNAME", lanName);
        if (intent != null && lanName != null) {
            intent.removeExtra(EXTRA_LAN_PLAYERNAME);
        }
        String lanPeers = intent != null ? intent.getStringExtra(EXTRA_LAN_PEERS) : null;
        setOrUnsetEnv("RA2_NATIVE_LAN_PEERS", lanPeers);
        if (intent != null && lanPeers != null) {
            intent.removeExtra(EXTRA_LAN_PEERS);
        }
        String lanOpts = intent != null ? intent.getStringExtra(EXTRA_LAN_OPTIONS) : null;
        setOrUnsetEnv("RA2_NATIVE_LAN_OPTIONS", lanOpts);
        if (intent != null && lanOpts != null) {
            intent.removeExtra(EXTRA_LAN_OPTIONS);
        }
        setOrUnsetEnv("RA2_NATIVE_LOG_OPENED", null);
    }

    private static void setOrUnsetEnv(String name, String value) {
        try {
            if (value != null && !value.isEmpty()) {
                android.system.Os.setenv(name, value, true);
            } else {
                android.system.Os.unsetenv(name);
            }
        } catch (Exception e) {
            Log.w(TAG, "env " + name, e);
        }
    }

    /**
     * Test scaffolding, inert in an ordinary launch: adb can pass the native harness's
     * environment (the input script, a step-server replay, a forced scenario end) as one
     * "ra2_env" extra of NAME=VALUE entries, before the native library loads. Only
     * RA2_NATIVE_* names are accepted; entries are separated by '|' (a value may hold ';',
     * as the order harness's own list does). Example:
     * adb shell am start -n io.github.ra2native.RA2/.RA2Activity \
     *     --es ra2_env "RA2_NATIVE_INPUT_SCRIPT=/sdcard/Documents/Ra2Native/test.txt"
     */
    private static void applyTestEnvironment(Intent intent) {
        if (!BuildConfig.DEBUG) return;
        String spec = intent != null ? intent.getStringExtra("ra2_env") : null;
        if (spec == null || spec.isEmpty()) {
            return;
        }
        for (String entry : spec.split("[|\n]")) {
            int eq = entry.indexOf('=');
            if (eq <= 0) {
                continue;
            }
            String name = entry.substring(0, eq).trim();
            String value = entry.substring(eq + 1);
            if (!name.startsWith("RA2_NATIVE_")) {
                Log.w(TAG, "the test environment: " + name + " is not a RA2_NATIVE_ variable: not set");
                continue;
            }
            try {
                android.system.Os.setenv(name, value, true);
                Log.i(TAG, "test environment: " + name + "=" + value);
            } catch (Exception e) {
                Log.w(TAG, "cannot set " + name, e);
            }
        }
    }

    @Override
    protected void onDestroy() {
        SessionLog.i(this, "game activity: onDestroy");
        dismissLoadingOverlayImmediate();
        if (instance == this) {
            instance = null;
        }
        super.onDestroy();
    }

    /** Called via JNI from platform/android/host_android.cpp as engine loading advances. */
    public static void onNativeLoadingProgress(final int percent, final String stage) {
        final RA2Activity activity = instance;
        if (activity == null) {
            return;
        }
        activity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (activity.loadingOverlay == null) {
                    return;
                }
                int clamped = Math.max(0, Math.min(100, percent));
                if (clamped > activity.loadingProgressValue) {
                    activity.loadingProgressValue = clamped;
                }
                if (activity.loadingBar != null) {
                    activity.loadingBar.setProgress(activity.loadingProgressValue);
                }
                if (activity.loadingPctText != null) {
                    activity.loadingPctText.setText(activity.loadingProgressValue + "%");
                }
                if (activity.loadingStageText != null && stage != null && !stage.isEmpty()) {
                    activity.loadingStageText.setText(stage);
                }
                if (clamped >= 100) {
                    activity.fadeOutLoadingOverlay();
                }
            }
        });
    }

    private int dp(float v) {
        return Math.round(TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()));
    }

    private static int argb(int rgb, int alpha) {
        return ((alpha & 0xFF) << 24) | (rgb & 0xFFFFFF);
    }

    private Bitmap decodeSampledBitmap(String path, int maxDim) {
        if (path == null || path.isEmpty()) {
            return null;
        }
        try {
            File f = new File(path);
            if (!f.isFile()) {
                return null;
            }
            BitmapFactory.Options bounds = new BitmapFactory.Options();
            bounds.inJustDecodeBounds = true;
            BitmapFactory.decodeFile(path, bounds);
            if (bounds.outWidth <= 0 || bounds.outHeight <= 0) {
                return null;
            }
            int sample = 1;
            int largest = Math.max(bounds.outWidth, bounds.outHeight);
            while (largest / sample > maxDim) {
                sample *= 2;
            }
            BitmapFactory.Options opts = new BitmapFactory.Options();
            opts.inSampleSize = sample;
            opts.inPreferredConfig = Bitmap.Config.ARGB_8888;
            Bitmap bmp = BitmapFactory.decodeFile(path, opts);
            if (bmp != null) {
                loadingBitmaps.add(bmp);
            }
            return bmp;
        } catch (Throwable t) {
            Log.w(TAG, "loading bitmap decode: " + path, t);
            return null;
        }
    }

    private GradientDrawable roundedCard(int fillArgb, int strokeArgb, int strokePx, float radiusDp) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(fillArgb);
        d.setCornerRadius(dp(radiusDp));
        if (strokePx > 0) {
            d.setStroke(strokePx, strokeArgb);
        }
        return d;
    }

    private TextView makePill(String text, int bgArgb, int strokeArgb, int textArgb, float textSp) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(textArgb);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, textSp);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        tv.setIncludeFontPadding(false);
        tv.setSingleLine(true);
        tv.setPadding(dp(8), dp(3), dp(8), dp(3));
        tv.setBackground(roundedCard(bgArgb, strokeArgb, dp(1), 4));
        return tv;
    }

    private void setupLoadingOverlay(Intent intent) {
        dismissLoadingOverlayImmediate();
        if (intent == null) {
            return;
        }
        String meta = intent.getStringExtra(EXTRA_LOADING_META);
        if (meta == null || meta.isEmpty()) {
            return;
        }
        intent.removeExtra(EXTRA_LOADING_META);

        final ModShellConfig.LoadingPayload p = ModShellConfig.LoadingPayload.decode(meta);
        final int bgRgb = p.bgColor & 0xFFFFFF;
        final int accentRgb = p.accentColor & 0xFFFFFF;
        final int labelRgb = p.labelColor & 0xFFFFFF;
        final int accentFull = argb(accentRgb, 0xFF);
        final int labelFull = argb(labelRgb, 0xFF);

        FrameLayout overlay = new FrameLayout(this);
        overlay.setClickable(true);
        overlay.setFocusable(true);
        overlay.setBackgroundColor(argb(bgRgb, 0xFF));

        // 1) Mod-derived loading background art
        Bitmap bgBmp = decodeSampledBitmap(p.bgImagePath, 1280);
        if (bgBmp != null) {
            ImageView bgView = new ImageView(this);
            bgView.setScaleType(ImageView.ScaleType.CENTER_CROP);
            bgView.setImageBitmap(bgBmp);
            overlay.addView(bgView, new FrameLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        }

        // 2) Tinted dark scrim for high readability
        View scrim = new View(this);
        scrim.setBackgroundColor(argb(bgRgb, bgBmp != null ? 0xB8 : 0xFF));
        overlay.addView(scrim, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        // 3) Main vertical layout
        LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(dp(18), dp(12), dp(18), dp(12));
        overlay.addView(content, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        // Top header bar
        LinearLayout header = new LinearLayout(this);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        header.setPadding(dp(12), dp(8), dp(12), dp(8));
        header.setBackground(roundedCard(argb(bgRgb, 0xCC), argb(accentRgb, 0x99), dp(1), 6));

        ImageView logoView = new ImageView(this);
        logoView.setScaleType(ImageView.ScaleType.FIT_CENTER);
        Bitmap logoBmp = decodeSampledBitmap(p.logoImagePath, 192);
        if (logoBmp != null) {
            logoView.setImageBitmap(logoBmp);
        } else {
            Bitmap fallbackIcon = ModIconFactory.menuIcon(
                    "campaign".equals(p.mode) ? "campaign" : ("lan".equals(p.mode) ? "lan" : "skirmish"),
                    dp(32), accentRgb, labelRgb);
            loadingBitmaps.add(fallbackIcon);
            logoView.setImageBitmap(fallbackIcon);
        }
        LinearLayout.LayoutParams logoLp = new LinearLayout.LayoutParams(dp(36), dp(36));
        logoLp.rightMargin = dp(10);
        header.addView(logoView, logoLp);

        LinearLayout titleCol = new LinearLayout(this);
        titleCol.setOrientation(LinearLayout.VERTICAL);
        TextView modTitleTv = new TextView(this);
        modTitleTv.setText(p.modTitle != null && !p.modTitle.isEmpty() ? p.modTitle : "Command & Conquer");
        modTitleTv.setTextColor(labelFull);
        modTitleTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        modTitleTv.setTypeface(Typeface.DEFAULT_BOLD);
        modTitleTv.setSingleLine(true);
        modTitleTv.setEllipsize(TextUtils.TruncateAt.END);
        titleCol.addView(modTitleTv);

        String modeLabel = "LOADING";
        if ("skirmish".equalsIgnoreCase(p.mode)) modeLabel = "SKIRMISH";
        else if ("lan".equalsIgnoreCase(p.mode)) modeLabel = "LAN MULTIPLAYER";
        else if ("campaign".equalsIgnoreCase(p.mode)) modeLabel = "CAMPAIGN";
        else if (p.mode != null && !p.mode.isEmpty() && !"menu".equalsIgnoreCase(p.mode)) {
            modeLabel = p.mode.toUpperCase(Locale.ROOT);
        }
        TextView subtitleTv = new TextView(this);
        subtitleTv.setText(modeLabel + (p.gameMode != null && !p.gameMode.isEmpty() ? ("  •  " + p.gameMode) : ""));
        subtitleTv.setTextColor(accentFull);
        subtitleTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        subtitleTv.setTypeface(Typeface.DEFAULT_BOLD);
        subtitleTv.setSingleLine(true);
        titleCol.addView(subtitleTv);
        header.addView(titleCol, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        if (p.gameSpeed != null && !p.gameSpeed.isEmpty()) {
            TextView spdPill = makePill(p.gameSpeed.toUpperCase(Locale.ROOT),
                    argb(accentRgb, 0x33), argb(accentRgb, 0xAA), labelFull, 10);
            header.addView(spdPill, new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        }
        LinearLayout.LayoutParams headerLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        headerLp.bottomMargin = dp(10);
        content.addView(header, headerLp);

        // Middle adaptive body
        boolean isMatch = ("skirmish".equalsIgnoreCase(p.mode) || "lan".equalsIgnoreCase(p.mode))
                && p.mapName != null && !p.mapName.isEmpty();
        boolean isCampaign = "campaign".equalsIgnoreCase(p.mode)
                && p.missionTitle != null && !p.missionTitle.isEmpty();

        LinearLayout.LayoutParams bodyLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f);
        bodyLp.bottomMargin = dp(10);

        if (isMatch) {
            content.addView(buildMatchLoadingBody(p, bgRgb, accentRgb, labelRgb), bodyLp);
        } else if (isCampaign) {
            content.addView(buildCampaignLoadingBody(p, bgRgb, accentRgb, labelRgb), bodyLp);
        } else {
            content.addView(buildGenericLoadingBody(p, bgRgb, accentRgb, labelRgb), bodyLp);
        }

        // Bottom live progress footer
        LinearLayout footer = new LinearLayout(this);
        footer.setOrientation(LinearLayout.VERTICAL);
        footer.setPadding(dp(12), dp(8), dp(12), dp(8));
        footer.setBackground(roundedCard(argb(bgRgb, 0xD4), argb(accentRgb, 0x80), dp(1), 6));

        LinearLayout stageRow = new LinearLayout(this);
        stageRow.setOrientation(LinearLayout.HORIZONTAL);
        stageRow.setGravity(Gravity.CENTER_VERTICAL);

        TextView stageTv = new TextView(this);
        stageTv.setText("Initializing engine\u2026");
        stageTv.setTextColor(labelFull);
        stageTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        stageTv.setTypeface(Typeface.DEFAULT_BOLD);
        stageTv.setSingleLine(true);
        stageTv.setEllipsize(TextUtils.TruncateAt.END);
        stageRow.addView(stageTv, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        TextView hintTv = new TextView(this);
        hintTv.setText("Tap to continue");
        hintTv.setTextColor(argb(accentRgb, 0xDD));
        hintTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        hintTv.setVisibility(View.GONE);
        LinearLayout.LayoutParams hintLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        hintLp.rightMargin = dp(12);
        stageRow.addView(hintTv, hintLp);

        TextView pctTv = new TextView(this);
        pctTv.setText("5%");
        pctTv.setTextColor(accentFull);
        pctTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        pctTv.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        stageRow.addView(pctTv, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        footer.addView(stageRow, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        ProgressBar pb = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        pb.setMax(100);
        pb.setProgress(5);
        pb.setIndeterminate(false);
        pb.setProgressTintList(ColorStateList.valueOf(accentFull));
        pb.setProgressBackgroundTintList(ColorStateList.valueOf(argb(labelRgb, 0x33)));
        LinearLayout.LayoutParams pbLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(8));
        pbLp.topMargin = dp(6);
        footer.addView(pb, pbLp);

        content.addView(footer, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        loadingOverlay = overlay;
        loadingBar = pb;
        loadingStageText = stageTv;
        loadingPctText = pctTv;
        loadingHintText = hintTv;
        loadingProgressValue = 5;

        addContentView(overlay, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        // Safety failsafe: allow tap-to-dismiss after 25s if an unusual mod flow stalls before play.
        loadingFailsafe = new Runnable() {
            @Override
            public void run() {
                if (loadingOverlay == null) {
                    return;
                }
                if (loadingHintText != null) {
                    loadingHintText.setVisibility(View.VISIBLE);
                }
                loadingOverlay.setOnClickListener(new View.OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        fadeOutLoadingOverlay();
                    }
                });
            }
        };
        loadingHandler.postDelayed(loadingFailsafe, 25000L);
    }

    private View buildMatchLoadingBody(ModShellConfig.LoadingPayload p,
                                       int bgRgb, int accentRgb, int labelRgb) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);

        // Left column: Selected Map preview + numbered colored start-position pins + metadata
        LinearLayout mapCard = new LinearLayout(this);
        mapCard.setOrientation(LinearLayout.VERTICAL);
        mapCard.setPadding(dp(8), dp(8), dp(8), dp(8));
        mapCard.setBackground(roundedCard(argb(bgRgb, 0xCC), argb(accentRgb, 0x88), dp(1), 6));

        FrameLayout previewBox = new FrameLayout(this);
        previewBox.setBackgroundColor(argb(0x05070A, 0xEE));
        Bitmap previewBmp = decodeSampledBitmap(p.mapPreviewPath, 960);
        if (previewBmp != null) {
            ImageView pv = new ImageView(this);
            pv.setScaleType(ImageView.ScaleType.FIT_CENTER);
            pv.setImageBitmap(previewBmp);
            previewBox.addView(pv, new FrameLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            MapPinOverlayView pins = new MapPinOverlayView(this, p, previewBmp.getWidth(), previewBmp.getHeight());
            previewBox.addView(pins, new FrameLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        } else {
            TextView noPv = new TextView(this);
            noPv.setText(p.mapName);
            noPv.setTextColor(argb(labelRgb, 0xAA));
            noPv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
            noPv.setGravity(Gravity.CENTER);
            previewBox.addView(noPv, new FrameLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        }
        mapCard.addView(previewBox, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        LinearLayout mapMeta = new LinearLayout(this);
        mapMeta.setOrientation(LinearLayout.HORIZONTAL);
        mapMeta.setGravity(Gravity.CENTER_VERTICAL);
        mapMeta.setPadding(dp(4), dp(7), dp(4), dp(2));

        LinearLayout mapTextCol = new LinearLayout(this);
        mapTextCol.setOrientation(LinearLayout.VERTICAL);
        TextView mapNameTv = new TextView(this);
        mapNameTv.setText(p.mapName);
        mapNameTv.setTextColor(argb(labelRgb, 0xFF));
        mapNameTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        mapNameTv.setTypeface(Typeface.DEFAULT_BOLD);
        mapNameTv.setSingleLine(true);
        mapNameTv.setEllipsize(TextUtils.TruncateAt.END);
        mapTextCol.addView(mapNameTv);
        if (p.mapAuthor != null && !p.mapAuthor.isEmpty()) {
            TextView authTv = new TextView(this);
            authTv.setText("by " + p.mapAuthor);
            authTv.setTextColor(argb(labelRgb, 0xAA));
            authTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
            authTv.setSingleLine(true);
            mapTextCol.addView(authTv);
        }
        mapMeta.addView(mapTextCol, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        if (p.maxPlayers > 0) {
            mapMeta.addView(makePill(p.maxPlayers + "P",
                    argb(accentRgb, 0x33), argb(accentRgb, 0xAA), argb(labelRgb, 0xFF), 10));
        }
        mapCard.addView(mapMeta, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        LinearLayout.LayoutParams leftLp = new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.MATCH_PARENT, 1.08f);
        leftLp.rightMargin = dp(10);
        row.addView(mapCard, leftLp);

        // Right column: Battle Roster
        LinearLayout rosterCard = new LinearLayout(this);
        rosterCard.setOrientation(LinearLayout.VERTICAL);
        rosterCard.setPadding(dp(10), dp(8), dp(10), dp(8));
        rosterCard.setBackground(roundedCard(argb(bgRgb, 0xCC), argb(accentRgb, 0x88), dp(1), 6));

        TextView rosterHeader = new TextView(this);
        rosterHeader.setText("BATTLE ROSTER  (" + p.roster.size() + ")");
        rosterHeader.setTextColor(argb(accentRgb, 0xFF));
        rosterHeader.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        rosterHeader.setTypeface(Typeface.DEFAULT_BOLD);
        rosterHeader.setPadding(dp(2), 0, dp(2), dp(6));
        rosterCard.addView(rosterHeader);

        ScrollView scroll = new ScrollView(this);
        LinearLayout list = new LinearLayout(this);
        list.setOrientation(LinearLayout.VERTICAL);
        for (int i = 0; i < p.roster.size(); ++i) {
            ModShellConfig.RosterSlot slot = p.roster.get(i);
            LinearLayout item = new LinearLayout(this);
            item.setOrientation(LinearLayout.HORIZONTAL);
            item.setGravity(Gravity.CENTER_VERTICAL);
            item.setPadding(dp(6), dp(5), dp(8), dp(5));
            item.setBackground(roundedCard(argb(0x0B0F14, 0xD0), argb(slot.colorRgb, 0x88), dp(1), 4));

            View swatch = new View(this);
            swatch.setBackgroundColor(argb(slot.colorRgb, 0xFF));
            LinearLayout.LayoutParams swLp = new LinearLayout.LayoutParams(dp(5), dp(26));
            swLp.rightMargin = dp(8);
            item.addView(swatch, swLp);

            Bitmap iconBmp = decodeSampledBitmap(slot.sideIconPath, 64);
            if (iconBmp != null) {
                ImageView iv = new ImageView(this);
                iv.setScaleType(ImageView.ScaleType.FIT_CENTER);
                iv.setImageBitmap(iconBmp);
                LinearLayout.LayoutParams ivLp = new LinearLayout.LayoutParams(dp(28), dp(22));
                ivLp.rightMargin = dp(8);
                item.addView(iv, ivLp);
            } else {
                String abbr = slot.sideName != null && !slot.sideName.isEmpty()
                        ? slot.sideName.substring(0, Math.min(2, slot.sideName.length())).toUpperCase(Locale.ROOT)
                        : "?";
                TextView badge = makePill(abbr, argb(slot.colorRgb, 0x44), argb(slot.colorRgb, 0xCC),
                        argb(labelRgb, 0xFF), 10);
                LinearLayout.LayoutParams bLp = new LinearLayout.LayoutParams(
                        ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
                bLp.rightMargin = dp(8);
                item.addView(badge, bLp);
            }

            LinearLayout nameCol = new LinearLayout(this);
            nameCol.setOrientation(LinearLayout.VERTICAL);
            TextView pName = new TextView(this);
            pName.setText(slot.name != null && !slot.name.isEmpty() ? slot.name : ("Slot " + (i + 1)));
            pName.setTextColor(argb(labelRgb, 0xFF));
            pName.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
            pName.setTypeface(Typeface.DEFAULT_BOLD);
            pName.setSingleLine(true);
            pName.setEllipsize(TextUtils.TruncateAt.END);
            nameCol.addView(pName);
            TextView pSide = new TextView(this);
            pSide.setText((slot.sideName != null && !slot.sideName.isEmpty() ? slot.sideName : "Random")
                    + (slot.isAi ? "  •  AI" : "  •  Player"));
            pSide.setTextColor(argb(labelRgb, 0xB8));
            pSide.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
            pSide.setSingleLine(true);
            nameCol.addView(pSide);
            item.addView(nameCol, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

            if (slot.team >= 0 && slot.team < 4) {
                char teamChar = (char) ('A' + slot.team);
                TextView tTag = makePill("T" + teamChar, argb(accentRgb, 0x26), argb(accentRgb, 0x80),
                        argb(labelRgb, 0xEE), 9);
                LinearLayout.LayoutParams tLp = new LinearLayout.LayoutParams(
                        ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
                tLp.rightMargin = dp(5);
                item.addView(tTag, tLp);
            }
            if (slot.startPos >= 0 && slot.startPos < 8) {
                TextView sTag = makePill("#" + (slot.startPos + 1), argb(slot.colorRgb, 0x44),
                        argb(slot.colorRgb, 0xCC), Color.WHITE, 9);
                item.addView(sTag, new LinearLayout.LayoutParams(
                        ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
            }

            LinearLayout.LayoutParams itemLp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            itemLp.bottomMargin = dp(5);
            list.addView(item, itemLp);
        }
        scroll.addView(list, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        rosterCard.addView(scroll, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        row.addView(rosterCard, new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.MATCH_PARENT, 0.92f));
        return row;
    }

    private View buildCampaignLoadingBody(ModShellConfig.LoadingPayload p,
                                          int bgRgb, int accentRgb, int labelRgb) {
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setPadding(dp(18), dp(14), dp(18), dp(14));
        card.setBackground(roundedCard(argb(bgRgb, 0xD2), argb(accentRgb, 0x99), dp(1), 6));

        LinearLayout top = new LinearLayout(this);
        top.setOrientation(LinearLayout.HORIZONTAL);
        top.setGravity(Gravity.CENTER_VERTICAL);
        Bitmap sideBmp = decodeSampledBitmap(p.missionSideIconPath, 96);
        if (sideBmp != null) {
            ImageView sv = new ImageView(this);
            sv.setScaleType(ImageView.ScaleType.FIT_CENTER);
            sv.setImageBitmap(sideBmp);
            LinearLayout.LayoutParams svLp = new LinearLayout.LayoutParams(dp(42), dp(30));
            svLp.rightMargin = dp(10);
            top.addView(sv, svLp);
        }
        LinearLayout tCol = new LinearLayout(this);
        tCol.setOrientation(LinearLayout.VERTICAL);
        TextView mTitle = new TextView(this);
        mTitle.setText(p.missionTitle);
        mTitle.setTextColor(argb(labelRgb, 0xFF));
        mTitle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
        mTitle.setTypeface(Typeface.DEFAULT_BOLD);
        tCol.addView(mTitle);
        if (p.missionSideName != null && !p.missionSideName.isEmpty()) {
            TextView sName = new TextView(this);
            sName.setText(p.missionSideName);
            sName.setTextColor(argb(accentRgb, 0xFF));
            sName.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
            sName.setTypeface(Typeface.DEFAULT_BOLD);
            tCol.addView(sName);
        }
        top.addView(tCol, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        if (p.difficulty != null && !p.difficulty.isEmpty()) {
            top.addView(makePill(p.difficulty.toUpperCase(Locale.ROOT),
                    argb(accentRgb, 0x33), argb(accentRgb, 0xCC), argb(labelRgb, 0xFF), 10));
        }
        LinearLayout.LayoutParams topLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        topLp.bottomMargin = dp(10);
        card.addView(top, topLp);

        ScrollView sc = new ScrollView(this);
        TextView brief = new TextView(this);
        brief.setText(p.missionBrief != null && !p.missionBrief.isEmpty()
                ? p.missionBrief : "Deploying mission forces\u2026");
        brief.setTextColor(argb(labelRgb, 0xEE));
        brief.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        brief.setLineSpacing(dp(3), 1.0f);
        sc.addView(brief);
        card.addView(sc, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));
        return card;
    }

    private View buildGenericLoadingBody(ModShellConfig.LoadingPayload p,
                                         int bgRgb, int accentRgb, int labelRgb) {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setGravity(Gravity.CENTER);
        box.setBackground(roundedCard(argb(bgRgb, 0xAA), argb(accentRgb, 0x66), dp(1), 6));
        TextView tv = new TextView(this);
        tv.setText(p.modTitle != null && !p.modTitle.isEmpty() ? p.modTitle : "Loading\u2026");
        tv.setTextColor(argb(labelRgb, 0xFF));
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        tv.setGravity(Gravity.CENTER);
        box.addView(tv);
        return box;
    }

    private void fadeOutLoadingOverlay() {
        final FrameLayout ov = loadingOverlay;
        if (ov == null) {
            return;
        }
        if (loadingFailsafe != null) {
            loadingHandler.removeCallbacks(loadingFailsafe);
            loadingFailsafe = null;
        }
        loadingOverlay = null;
        loadingBar = null;
        loadingStageText = null;
        loadingPctText = null;
        loadingHintText = null;
        ov.animate().alpha(0f).setDuration(260L).withEndAction(new Runnable() {
            @Override
            public void run() {
                ViewGroup parent = (ViewGroup) ov.getParent();
                if (parent != null) {
                    parent.removeView(ov);
                }
                recycleLoadingBitmaps();
            }
        }).start();
    }

    private void dismissLoadingOverlayImmediate() {
        if (loadingFailsafe != null) {
            loadingHandler.removeCallbacks(loadingFailsafe);
            loadingFailsafe = null;
        }
        if (loadingOverlay != null) {
            ViewGroup parent = (ViewGroup) loadingOverlay.getParent();
            if (parent != null) {
                parent.removeView(loadingOverlay);
            }
            loadingOverlay = null;
        }
        loadingBar = null;
        loadingStageText = null;
        loadingPctText = null;
        loadingHintText = null;
        recycleLoadingBitmaps();
    }

    private void recycleLoadingBitmaps() {
        for (Bitmap bmp : loadingBitmaps) {
            try {
                if (bmp != null && !bmp.isRecycled()) {
                    bmp.recycle();
                }
            } catch (Throwable ignored) {
            }
        }
        loadingBitmaps.clear();
    }

    /** Draws numbered colored start-position pins aligned onto a FIT_CENTER map preview. */
    private final class MapPinOverlayView extends View {
        private final ModShellConfig.LoadingPayload payload;
        private final int bmpW;
        private final int bmpH;
        private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint ringPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);

        MapPinOverlayView(RA2Activity ctx, ModShellConfig.LoadingPayload payload, int bmpW, int bmpH) {
            super(ctx);
            this.payload = payload;
            this.bmpW = Math.max(1, bmpW);
            this.bmpH = Math.max(1, bmpH);
            ringPaint.setStyle(Paint.Style.STROKE);
            ringPaint.setStrokeWidth(dp(1.5f));
            ringPaint.setColor(Color.WHITE);
            textPaint.setColor(Color.WHITE);
            textPaint.setTextAlign(Paint.Align.CENTER);
            textPaint.setTypeface(Typeface.DEFAULT_BOLD);
            textPaint.setTextSize(dp(10));
        }

        @Override
        protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            int vw = getWidth();
            int vh = getHeight();
            if (vw <= 0 || vh <= 0) {
                return;
            }
            float scale = Math.min((float) vw / bmpW, (float) vh / bmpH);
            float drawW = bmpW * scale;
            float drawH = bmpH * scale;
            float offX = (vw - drawW) * 0.5f;
            float offY = (vh - drawH) * 0.5f;
            float r = dp(10);
            Paint.FontMetrics fm = textPaint.getFontMetrics();
            float textOff = -(fm.ascent + fm.descent) * 0.5f;

            for (int i = 0; i < 8; ++i) {
                float u = payload.waypointU[i];
                float v = payload.waypointV[i];
                if (Float.isNaN(u) || Float.isNaN(v)) {
                    continue;
                }
                int pinColor = 0xFFDAB546; // neutral gold for open start position
                for (ModShellConfig.RosterSlot slot : payload.roster) {
                    if (slot.startPos == i) {
                        pinColor = 0xFF000000 | (slot.colorRgb & 0xFFFFFF);
                        break;
                    }
                }
                float cx = offX + u * drawW;
                float cy = offY + v * drawH;
                fillPaint.setColor(0xB0000000);
                canvas.drawCircle(cx, cy + dp(1), r + dp(1), fillPaint);
                fillPaint.setColor(pinColor);
                canvas.drawCircle(cx, cy, r, fillPaint);
                canvas.drawCircle(cx, cy, r, ringPaint);
                canvas.drawText(String.valueOf(i + 1), cx, cy + textOff, textPaint);
            }
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        SessionLog.i(this, "game activity: onResume (access=" + hasFileAccess(this)
                + ", pending=" + pendingDestination + ", picking=" + picking + ")");
        // Back from the All-files-access page: go on with the pick (the system picker works
        // without the access too; the folder is then copied instead of read in place).
        if (askedForAccess && pendingDestination != null && !picking) {
            askedForAccess = false;
            openTreePicker(this);
        }
    }

    @Override
    protected void onPause() {
        SessionLog.i(this, "game activity: onPause");
        super.onPause();
    }

    /**
     * Opens the system folder picker. Returns false when the activity does not exist yet.
     * destination is where a copy is staged when the folder cannot be read in place.
     */
    public static boolean pickFolder(final String destination) {
        final RA2Activity activity = instance;
        if (activity == null) {
            return false;
        }
        pendingDestination = destination;
        SessionLog.i(activity, "pickFolder: destination=" + destination
                + ", access=" + hasFileAccess(activity) + ", asked=" + askedForAccess);
        activity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (!hasFileAccess(activity) && !askedForAccess) {
                    askedForAccess = true;
                    SessionLog.i(activity, "pickFolder: opening the All-files-access page");
                    requestFileAccess(activity);
                } else {
                    openTreePicker(activity);
                }
            }
        });
        return true;
    }

    private static void openTreePicker(Activity activity) {
        SessionLog.i(activity, "pickFolder: opening the folder picker");
        picking = true;
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
                | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
        activity.startActivityForResult(intent, REQUEST_TREE);
    }

    private static boolean hasFileAccess(Activity activity) {
        if (Build.VERSION.SDK_INT >= 30) {
            return Environment.isExternalStorageManager();
        }
        return activity.checkSelfPermission(Manifest.permission.READ_EXTERNAL_STORAGE)
                == PackageManager.PERMISSION_GRANTED;
    }

    private static void requestFileAccess(Activity activity) {
        try {
            if (Build.VERSION.SDK_INT >= 30) {
                activity.startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        Uri.parse("package:" + activity.getPackageName())));
            } else {
                activity.requestPermissions(new String[]{Manifest.permission.READ_EXTERNAL_STORAGE}, REQUEST_TREE);
            }
        } catch (Exception e) {
            Log.w(TAG, "no file-access page: picking without it", e);
            askedForAccess = false;
            openTreePicker(activity);
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] results) {
        if (requestCode == REQUEST_TREE) {
            openTreePicker(this);
            return;
        }
        super.onRequestPermissionsResult(requestCode, permissions, results);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode != REQUEST_TREE) {
            super.onActivityResult(requestCode, resultCode, data);
            return;
        }
        picking = false;
        final Uri tree = resultCode == RESULT_OK && data != null ? data.getData() : null;
        final String destination = pendingDestination;
        pendingDestination = null;
        final Activity activity = this;
        SessionLog.i(this, "picker result: tree=" + tree + ", destination=" + destination);
        // The work runs off the UI thread; the native side waits for the callback.
        new Thread(new Runnable() {
            @Override
            public void run() {
                String path = "";
                if (tree != null && destination != null) {
                    String inPlace = realPath(tree);
                    if (inPlace != null) {
                        SessionLog.i(activity, "reading in place: " + inPlace);
                        path = inPlace;
                    } else {
                        path = copyTransactional(activity, tree, destination);
                    }
                }
                SessionLog.i(activity, "calling nativeFolderChosen(\"" + path + "\")");
                nativeFolderChosen(path);
            }
        }, "RA2-import").start();
    }

    /**
     * Shows an actionable import/validation error dialog from native setup_imported().
     * Blocks the calling native thread until the user chooses:
     * returns 0 to choose another folder, 1 to go back to the launcher.
     */
    public static int showImportError(final String title, final String message) {
        final RA2Activity activity = instance;
        if (activity == null) {
            return 1;
        }
        final int[] result = new int[]{1};
        final java.util.concurrent.CountDownLatch latch = new java.util.concurrent.CountDownLatch(1);
        activity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    String body = (message != null && !message.isEmpty() ? message + "\n\n" : "")
                            + "Tip: Grant 'All files access' in Android Settings or select the folder containing "
                            + "ra2.mix / ra2md.mix, BINKW32.DLL, and game.exe / gamemd.exe.";
                    new android.app.AlertDialog.Builder(activity)
                            .setTitle(title != null && !title.isEmpty() ? title : "Game Files Not Found")
                            .setMessage(body)
                            .setCancelable(false)
                            .setPositiveButton("Choose Another Folder", (d, w) -> {
                                result[0] = 0;
                                latch.countDown();
                            })
                            .setNegativeButton("Back to Launcher", (d, w) -> {
                                result[0] = 1;
                                latch.countDown();
                            })
                            .show();
                } catch (Throwable t) {
                    Log.w(TAG, "showImportError", t);
                    latch.countDown();
                }
            }
        });
        try {
            latch.await();
        } catch (InterruptedException ignored) {
            Thread.currentThread().interrupt();
        }
        return result[0];
    }

    private static boolean hasGameMix(File dir) {
        File[] files = dir == null ? null : dir.listFiles();
        if (files == null) {
            return false;
        }
        for (File f : files) {
            if (f.isFile()) {
                String n = f.getName().toLowerCase(Locale.ROOT);
                if (n.equals("ra2.mix") || n.equals("ra2md.mix")) {
                    return true;
                }
            }
        }
        return false;
    }

    private static boolean isWantedGameFile(String name) {
        if (name == null || name.isEmpty()) {
            return false;
        }
        String lower = name.toLowerCase(Locale.ROOT);
        if (lower.startsWith("._")) {
            return false;
        }
        if (lower.equals("game.exe") || lower.equals("gamemd.exe") || lower.equals("binkw32.dll")) {
            return true;
        }
        return lower.endsWith(".mix") || lower.endsWith(".ini") || lower.endsWith(".csf")
                || lower.endsWith(".pkt") || lower.endsWith(".mmx") || lower.endsWith(".map")
                || lower.endsWith(".mpr") || lower.endsWith(".yrm") || lower.endsWith(".yro");
    }

    /**
     * The filesystem path behind a tree URI of the system Files provider, when the app can read
     * it (in-place mode); null otherwise (the tree is then copied).
     */
    private static String realPath(Uri tree) {
        try {
            if (tree == null) {
                return null;
            }
            if ("file".equalsIgnoreCase(tree.getScheme()) && tree.getPath() != null) {
                File dir = new File(tree.getPath());
                return dir.isDirectory() && dir.list() != null && readProbe(dir, 0)
                        ? resolveChildWithMix(dir).getAbsolutePath() : null;
            }
            if (!"com.android.externalstorage.documents".equals(tree.getAuthority())) {
                return null;
            }
            String[] parts = DocumentsContract.getTreeDocumentId(tree).split(":", 2);
            String vol = parts[0];
            String rel = parts.length > 1 ? parts[1] : "";
            String path;
            if ("primary".equalsIgnoreCase(vol)) {
                String root = Environment.getExternalStorageDirectory().getAbsolutePath();
                path = rel.isEmpty() ? root : root + "/" + rel;
            } else if ("home".equalsIgnoreCase(vol)) {
                // Samsung Android 13 Files/My Files uses "home:" for /storage/emulated/0/Documents.
                String root = new File(Environment.getExternalStorageDirectory(), "Documents").getAbsolutePath();
                path = rel.isEmpty() ? root : root + "/" + rel;
            } else if ("raw".equalsIgnoreCase(vol)) {
                path = rel;
            } else {
                String root = "/storage/" + vol;
                path = rel.isEmpty() ? root : root + "/" + rel;
            }
            if (path == null || path.isEmpty()) {
                return null;
            }
            File dir = new File(path);
            // Listing is not enough: scoped storage can hide the files' contents from a
            // path read while the directory is visible. One file is opened as a probe.
            if (!dir.isDirectory() || dir.list() == null || !readProbe(dir, 0)) {
                return null;
            }
            File resolved = resolveChildWithMix(dir);
            return resolved.getAbsolutePath();
        } catch (Exception e) {
            Log.w(TAG, "no path behind " + tree, e);
            return null;
        }
    }

    private static File resolveChildWithMix(File dir) {
        if (hasGameMix(dir)) {
            return dir;
        }
        File[] children = dir.listFiles();
        if (children != null) {
            for (File child : children) {
                if (child.isDirectory() && hasGameMix(child) && readProbe(child, 0)) {
                    return child;
                }
            }
        }
        return dir;
    }

    /** Whether at least one ordinary file (a few folders deep) can be opened by path. */
    private static boolean readProbe(File dir, int depth) {
        File[] children = dir.listFiles();
        if (children == null) {
            return false;
        }
        int tried = 0;
        for (File child : children) {
            try {
                if (child.isDirectory()) {
                    if (depth < 3 && readProbe(child, depth + 1)) {
                        return true;
                    }
                } else if (child.isFile() && tried < 5) {
                    ++tried;
                    try (InputStream in = new java.io.FileInputStream(child)) {
                        if (child.length() == 0 || in.read() >= 0) {
                            return true;
                        }
                    }
                }
            } catch (Exception e) {
                Log.w(TAG, "cannot read " + child, e);
            }
        }
        return false;
    }

    /**
     * Copies the picked tree into a fresh temporary folder and swaps it in as the staging folder
     * only when every file was copied and at least one arrived. Returns the staging folder, or
     * "" (the previous staging folder, if any, is untouched).
     */
    private static String copyTransactional(Activity activity, Uri tree, String destination) {
        final File target = new File(destination);
        final File temporary = new File(destination + ".tmp");
        deleteTree(temporary);
        if (!temporary.mkdirs() && !temporary.isDirectory()) {
            SessionLog.w(activity, "cannot create " + temporary, new java.io.IOException("mkdirs failed"));
            return "";
        }
        try {
            int[] counter = new int[]{0};
            boolean[] foundMix = new boolean[]{false};
            copyTree(activity, tree, DocumentsContract.getTreeDocumentId(tree), temporary, 0, counter, foundMix);
            int files = countFiles(temporary);
            if (files == 0) {
                SessionLog.w(activity, "the picked folder has no matching game files", new java.io.IOException("empty tree"));
                return "";
            }
            if (!replaceDirectory(temporary, target)) {
                SessionLog.w(activity, "cannot put " + temporary + " in place of " + target,
                        new java.io.IOException("rename failed"));
                return "";
            }
            SessionLog.i(activity, "staged " + files + " file(s) in " + target);
            return target.getAbsolutePath();
        } catch (Exception e) {
            SessionLog.w(activity, "the copy failed", e);
            return "";
        } finally {
            deleteTree(temporary);
        }
    }

    /** target becomes source; the old target is kept until the rename succeeded. */
    private static boolean replaceDirectory(File source, File target) {
        File backup = new File(target.getPath() + ".old");
        deleteTree(backup);
        boolean hadOld = target.exists();
        if (hadOld && !target.renameTo(backup)) {
            return false;
        }
        if (source.renameTo(target)) {
            deleteTree(backup);
            return true;
        }
        if (hadOld) {
            backup.renameTo(target);
        }
        return false;
    }

    private static int countFiles(File dir) {
        int count = 0;
        File[] children = dir.listFiles();
        if (children == null) {
            return 0;
        }
        for (File child : children) {
            count += child.isDirectory() ? countFiles(child) : 1;
        }
        return count;
    }

    private static void deleteTree(File file) {
        if (file == null || !file.exists()) {
            return;
        }
        File[] children = file.listFiles();
        if (children != null) {
            for (File child : children) {
                deleteTree(child);
            }
        }
        //noinspection ResultOfMethodCallIgnored
        file.delete();
    }

    private static void copyTree(Activity activity, Uri tree, String documentId, File out,
                                 int depth, int[] counter, boolean[] foundMix) throws Exception {
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, documentId);
        List<String[]> subdirs = new ArrayList<>();
        try (Cursor c = activity.getContentResolver().query(children, new String[]{
                DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE}, null, null, null)) {
            if (c == null) {
                throw new IllegalStateException("the folder listing is unavailable");
            }
            while (c.moveToNext()) {
                String id = c.getString(0);
                String name = c.getString(1);
                String mime = c.getString(2);
                if (name == null || name.equals(".") || name.equals("..") || name.indexOf('/') >= 0) {
                    continue;   // never escape the temporary folder
                }
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    if (depth == 0) {
                        subdirs.add(new String[]{id, name});
                    }
                    continue;
                }
                if (!isWantedGameFile(name)) {
                    continue;
                }
                String lower = name.toLowerCase(Locale.ROOT);
                if (lower.equals("ra2.mix") || lower.equals("ra2md.mix")) {
                    foundMix[0] = true;
                }
                File target = new File(out, lower);
                Uri doc = DocumentsContract.buildDocumentUriUsingTree(tree, id);
                try (InputStream in = activity.getContentResolver().openInputStream(doc);
                     OutputStream os = new FileOutputStream(target)) {
                    if (in == null) {
                        Log.w(TAG, "skipping unreadable file " + name);
                        continue;
                    }
                    byte[] buf = new byte[1 << 16];
                    int n;
                    while ((n = in.read(buf)) > 0) {
                        os.write(buf, 0, n);
                    }
                    counter[0]++;
                    if (counter[0] == 1 || counter[0] % 5 == 0) {
                        onNativeLoadingProgress(Math.min(90, 5 + counter[0] * 2),
                                "Copying game files\u2026 " + counter[0] + " file(s)");
                    }
                } catch (Exception e) {
                    Log.w(TAG, "failed copying " + name + ", skipping", e);
                    //noinspection ResultOfMethodCallIgnored
                    target.delete();
                }
            }
        }
        // Only recurse 1 level deep if the picked folder itself had no ra2.mix / ra2md.mix.
        if (depth == 0 && !foundMix[0]) {
            for (String[] sub : subdirs) {
                File subOut = new File(out, sub[1]);
                if (subOut.mkdirs() || subOut.isDirectory()) {
                    copyTree(activity, tree, sub[0], subOut, 1, counter, foundMix);
                }
            }
        }
    }
}
