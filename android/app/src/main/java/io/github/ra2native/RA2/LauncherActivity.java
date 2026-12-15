package io.github.ra2native.RA2;

import android.app.Activity;
import android.content.Intent;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.util.TypedValue;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Spinner;
import android.widget.Switch;
import android.widget.TextView;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.util.LinkedHashMap;
import java.util.Map;

/**
 * The launcher shown before the game: the Play button and the Controls section
 * (the same settings the native engine reads from the one settings file in
 * Documents/Ra2Native, so the two never disagree).
 *
 * The look follows the AntiSlopUI contract adapted to native views: one brand hue
 * (deep teal, white text at 5.5:1), flat colours, a small type scale, a radius scale
 * (buttons 10dp, cards 14dp), no emoji or gradient, and every control labelled.
 */
public class LauncherActivity extends Activity {
    // key, label, values, names, help
    private static final String[][] CHOICES = {
        {"game", "Game", "ra2|yr", "Red Alert 2|Yuri's Revenge", "Which game starts (both are in this app; the in-game menu can switch too)."},
        {"controls", "Control scheme", "classic|modern|mobile|hybrid", "Classic|Modern|Mobile|Hybrid",
         "Classic is the original mouse. Modern: left selects, right orders. Mobile and Hybrid are for touch."},
        {"twofinger", "Two-finger tap", "rightclick|none", "Right click|Nothing",
         "Two fingers tapped together: a right click (cancel, deselect) or nothing."},
        {"holdms", "Long-press time", "450|350|600", "450 ms|350 ms|600 ms",
         "How long a still finger takes to be a held tap or start a selection box."},
        {"doubletapms", "Double-tap time", "500|300|700", "500 ms|300 ms|700 ms",
         "The longest gap between two taps still taken as a double tap."},
        {"touchslop", "Gesture sensitivity", "10|6|16", "Normal|High|Low",
         "How far a finger moves before it is a swipe or drag; High is more sensitive."},
        {"camspeed", "Camera speed", "100|50|150|200", "100%|50%|150%|200%",
         "How far the map moves with the finger."},
    };
    private static final String[][] SWITCHES = {
        {"tapagain", "Tap again to deploy", "A second tap on a selected unit deploys or undeploys it."},
        {"doubletap", "Double-tap type select", "A double tap selects your units of that type (never in Mobile)."},
        {"zoomgestures", "Pinch zoom", "Two fingers pinching over the map zoom it in play."},
        {"edgescroll", "Edge scrolling", "The map scrolls when the pointer stays at the picture's edge."},
        {"haptics", "Haptics", "A short vibration when a held tap fires or two fingers tap."},
    };
    private static final Map<String, String> DEFAULTS = new LinkedHashMap<>();
    static {
        DEFAULTS.put("game", "ra2");
        DEFAULTS.put("controls", "hybrid");
        DEFAULTS.put("tapagain", "on");
        DEFAULTS.put("doubletap", "on");
        DEFAULTS.put("zoomgestures", "on");
        DEFAULTS.put("edgescroll", "on");
        DEFAULTS.put("haptics", "off");
        DEFAULTS.put("twofinger", "rightclick");
        DEFAULTS.put("holdms", "450");
        DEFAULTS.put("doubletapms", "500");
        DEFAULTS.put("touchslop", "10");
        DEFAULTS.put("camspeed", "100");
    }

    // One brand hue and one neutral ramp; every pair is checked against the background
    // (the deep teal is the domain table's default and white on it is 5.5:1).
    private static final int BG = 0xFF0B1114;
    private static final int CARD = 0xFF121A1E;
    private static final int BORDER = 0xFF22313A;
    private static final int TEXT = 0xFFE8EDEF;
    private static final int MUTED = 0xFF93A6AD;
    private static final int ACCENT = 0xFF0F766E;

    private final Map<String, String> values = new LinkedHashMap<>();
    private final Map<String, Spinner> spinners = new LinkedHashMap<>();
    private final Map<String, Switch> checks = new LinkedHashMap<>();
    private TextView status;

    private int dp(float value) {
        return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, value, getResources().getDisplayMetrics());
    }

    private GradientDrawable shape(int fill, float radiusDp, int stroke) {
        GradientDrawable shape = new GradientDrawable();
        shape.setColor(fill);
        shape.setCornerRadius(dp(radiusDp));
        if (stroke != 0) shape.setStroke(dp(1), stroke);
        return shape;
    }

    private TextView label(String text, float size, int color, boolean bold) {
        TextView view = new TextView(this);
        view.setText(text);
        view.setTextSize(TypedValue.COMPLEX_UNIT_SP, size);
        view.setTextColor(color);
        if (bold) view.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        return view;
    }

    private TextView section(String text) {
        TextView view = label(text.toUpperCase(), 12, MUTED, true);
        view.setLetterSpacing(0.12f);
        view.setPadding(0, dp(28), 0, dp(8));
        return view;
    }

    private LinearLayout card() {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setBackground(shape(CARD, 14, BORDER));
        box.setPadding(dp(18), dp(6), dp(18), dp(6));
        return box;
    }

    private void divider(LinearLayout parent) {
        View line = new View(this);
        line.setBackgroundColor(BORDER);
        parent.addView(line, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(1)));
    }

    private Button primary(String text) {
        Button button = new Button(this);
        button.setText(text);
        button.setAllCaps(false);
        button.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        button.setTextColor(0xFFFFFFFF);
        button.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        button.setBackground(shape(ACCENT, 10, 0));
        button.setPadding(dp(20), dp(14), dp(20), dp(14));
        return button;
    }

    private TextView quietButton(String text) {
        TextView button = label(text, 14, MUTED, false);
        button.setPadding(0, dp(18), 0, dp(8));
        button.setBackground(shape(0, 8, 0));
        return button;
    }

    // The settings file: the native app's own choice of folder (shared storage with
    // All-files access, else the app's private one).
    private File settingsFile() {
        File internal = new File(getFilesDir(), "RA2Native/settings");
        if (Build.VERSION.SDK_INT >= 30 && Environment.isExternalStorageManager()) {
            File dir = new File(Environment.getExternalStorageDirectory(), "Documents/Ra2Native");
            if (dir.isDirectory() || dir.mkdirs()) return new File(dir, "settings");
        }
        File dir = internal.getParentFile();
        if (dir != null) dir.mkdirs();
        return internal;
    }

    private void load() {
        values.putAll(DEFAULTS);
        try (FileInputStream in = new FileInputStream(settingsFile())) {
            byte[] buffer = new byte[(int) Math.min(settingsFile().length(), 1 << 20)];
            int n = in.read(buffer);
            for (String line : new String(buffer, 0, Math.max(n, 0), "UTF-8").split("\n")) {
                int eq = line.indexOf('=');
                if (eq <= 0) continue;
                String key = line.substring(0, eq).trim();
                if (key.startsWith("enh_")) values.put(key.substring(4), line.substring(eq + 1).trim());
                else if (key.equals("game")) values.put(key, line.substring(eq + 1).trim());
            }
        } catch (Exception e) {
            // no file yet: the defaults
            SessionLog.i(this, "settings: nothing read from " + settingsFile() + " (" + e + "), the defaults");
        }
        SessionLog.i(this, "settings read from " + settingsFile() + ": " + values);
    }

    private void save() {
        File file = settingsFile();
        Map<String, String> lines = new LinkedHashMap<>();
        try (FileInputStream in = new FileInputStream(file)) {
            byte[] buffer = new byte[(int) Math.min(file.length(), 1 << 20)];
            int n = in.read(buffer);
            for (String line : new String(buffer, 0, Math.max(n, 0), "UTF-8").split("\n")) {
                int eq = line.indexOf('=');
                if (eq > 0) lines.put(line.substring(0, eq).trim(), line.substring(eq + 1).trim());
            }
        } catch (Exception ignored) {
        }
        for (Map.Entry<String, String> e : values.entrySet())
            lines.put(e.getKey().equals("game") ? "game" : "enh_" + e.getKey(), e.getValue());
        StringBuilder text = new StringBuilder();
        for (Map.Entry<String, String> e : lines.entrySet()) text.append(e.getKey()).append('=').append(e.getValue()).append('\n');
        try (FileOutputStream out = new FileOutputStream(file)) {
            out.write(text.toString().getBytes("UTF-8"));
        } catch (Exception e) {
            status.setText("The settings could not be saved: " + e.getMessage());
            SessionLog.w(this, "the settings could not be saved to " + file, e);
            return;
        }
        SessionLog.i(this, "settings written to " + file + ": " + values);
    }

    private void choice(String key, String label, String[] values, String[] names, String help, LinearLayout parent) {
        parent.addView(label(label, 15, TEXT, false));
        Spinner spinner = new Spinner(this);
        ArrayAdapter<String> adapter = new ArrayAdapter<String>(this, android.R.layout.simple_spinner_dropdown_item, names) {
            @Override
            public View getView(int position, View convertView, ViewGroup parent) {
                TextView view = (TextView) super.getView(position, convertView, parent);
                view.setTextColor(TEXT);
                view.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
                return view;
            }

            @Override
            public View getDropDownView(int position, View convertView, ViewGroup parent) {
                TextView view = (TextView) super.getDropDownView(position, convertView, parent);
                view.setTextColor(TEXT);
                view.setBackgroundColor(CARD);
                view.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
                return view;
            }
        };
        spinner.setAdapter(adapter);
        spinner.setPopupBackgroundDrawable(shape(CARD, 8, BORDER));
        String value = this.values.get(key);
        for (int i = 0; i < values.length; ++i) if (values[i].equals(value)) spinner.setSelection(i);
        parent.addView(spinner, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT));
        parent.addView(label(help, 12, MUTED, false));
        spinners.put(key, spinner);
    }

    private void switchRow(String key, String label, String help, LinearLayout parent) {
        Switch toggle = new Switch(this);
        toggle.setText(label);
        toggle.setTextColor(TEXT);
        toggle.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        toggle.setChecked("on".equals(values.get(key)));
        ColorStateList accent = ColorStateList.valueOf(ACCENT);
        toggle.setThumbTintList(accent);
        toggle.setTrackTintList(ColorStateList.valueOf(BORDER));
        parent.addView(toggle);
        parent.addView(label(help, 12, MUTED, false));
        checks.put(key, toggle);
    }

    private LinearLayout content;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        SessionLog.i(this, "launcher: onCreate");
        load();

        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(BG);
        scroll.setFillViewport(true);
        content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(dp(24), dp(28), dp(24), dp(32));
        scroll.addView(content);

        content.addView(label("RA2 Native", 26, TEXT, true));
        content.addView(label("Red Alert 2 and Yuri's Revenge", 14, MUTED, false));
        status = label("Game folder: " + gameFolder(), 12, MUTED, false);
        status.setPadding(0, dp(6), 0, dp(20));
        content.addView(status);

        Button play = primary("Play");
        play.setOnClickListener(v -> startGame());
        content.addView(play, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT));

        content.addView(section("Controls"));
        LinearLayout controls = card();
        String[][] all = CHOICES;
        for (int i = 0; i < all.length; ++i) {
            String[] c = all[i];
            choice(c[0], c[1], c[2].split("\\|"), c[3].split("\\|"), c[4], controls);
            divider(controls);
        }
        for (int i = 0; i < SWITCHES.length; ++i) {
            String[] s = SWITCHES[i];
            switchRow(s[0], s[1], s[2], controls);
            if (i + 1 < SWITCHES.length) divider(controls);
        }
        content.addView(controls);

        TextView reset = quietButton("Reset controls");
        reset.setOnClickListener(v -> {
            values.putAll(DEFAULTS);
            save();
            recreate();
        });
        content.addView(reset);

        Button playAgain = primary("Play");
        playAgain.setOnClickListener(v -> startGame());
        LinearLayout.LayoutParams again = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT);
        again.topMargin = dp(8);
        content.addView(playAgain, again);

        setContentView(scroll);
    }

    private void startGame()
    {
        collect();
        save();
        SessionLog.i(this, "Play: starting " + values.get("game") + " with the "
                + values.get("controls") + " controls");
        startActivity(new Intent(this, RA2Activity.class));
    }

    private String gameFolder() {
        for (File file : new File[]{new File(getFilesDir(), "RA2Native/in_place"),
                                    new File(Environment.getExternalStorageDirectory(), "Documents/Ra2Native/in_place")}) {
            try (FileInputStream in = new FileInputStream(file)) {
                byte[] buffer = new byte[1024];
                int n = in.read(buffer);
                if (n > 0) return new String(buffer, 0, n, "UTF-8").trim();
            } catch (Exception ignored) {
            }
        }
        return "not chosen yet (the game asks on its first start)";
    }

    // The widgets into the map (Play and Reset save it; onPause keeps it in step).
    private void collect()
    {
        for (Map.Entry<String, Spinner> e : spinners.entrySet()) {
            for (String[] c : CHOICES) {
                if (c[0].equals(e.getKey())) values.put(e.getKey(), c[2].split("\\|")[e.getValue().getSelectedItemPosition()]);
            }
        }
        for (Map.Entry<String, Switch> e : checks.entrySet()) values.put(e.getKey(), e.getValue().isChecked() ? "on" : "off");
    }

    @Override
    protected void onPause()
    {
        super.onPause();
        SessionLog.i(this, "launcher: onPause");
        collect();
    }
}
