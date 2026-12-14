package io.github.ra2native.RA2;

import android.app.Activity;
import android.content.Intent;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.ArrayAdapter;
import android.widget.TextView;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * The launcher shown before the game: the Play button and the Controls section
 * (the same settings the native engine reads from the one settings file in
 * Documents/Ra2Native, so the two never disagree).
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

    private final Map<String, String> values = new LinkedHashMap<>();
    private final Map<String, Spinner> spinners = new LinkedHashMap<>();
    private final Map<String, CheckBox> checks = new LinkedHashMap<>();
    private TextView status;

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

    private TextView label(String text, int size, boolean bold) {
        TextView view = new TextView(this);
        view.setText(text);
        view.setTextSize(TypedValue.COMPLEX_UNIT_SP, size);
        view.setTextColor(bold ? 0xFF7FD4C6 : 0xFFB8C6CC);
        if (bold) view.setTypeface(view.getTypeface(), android.graphics.Typeface.BOLD);
        return view;
    }

    private Spinner choice(String key, String label, String[] values, String[] names, String help) {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(0, 16, 0, 16);
        box.addView(label(label, 16, true));
        Spinner spinner = new Spinner(this);
        spinner.setAdapter(new ArrayAdapter<>(this, android.R.layout.simple_spinner_dropdown_item, names));
        String value = this.values.get(key);
        for (int i = 0; i < values.length; ++i) if (values[i].equals(value)) spinner.setSelection(i);
        box.addView(spinner);
        box.addView(label(help, 12, false));
        spinners.put(key, spinner);
        ((LinearLayout) content).addView(box);
        return spinner;
    }

    private void switchRow(String key, String label, String help) {
        CheckBox check = new CheckBox(this);
        check.setText(label);
        check.setTextColor(0xFFE8EDEE);
        check.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        check.setChecked("on".equals(values.get(key)));
        check.setPadding(0, 8, 0, 0);
        ((LinearLayout) content).addView(check);
        ((LinearLayout) content).addView(label(help, 12, false));
        checks.put(key, check);
    }

    private LinearLayout content;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        SessionLog.i(this, "launcher: onCreate");
        load();
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(0xFF0B1114);
        content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(64, 40, 64, 64);
        scroll.addView(content);

        content.addView(label("RA2 Native", 26, true));
        status = label("Game folder: " + gameFolder(), 13, false);
        content.addView(status);
        Button play = new Button(this);
        play.setText("Play");
        play.setOnClickListener(v -> startGame());
        content.addView(play);

        View divider = new View(this);
        divider.setBackgroundColor(0xFF2A3A40);
        divider.setLayoutParams(new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 2));
        content.addView(divider);
        content.addView(label("Controls", 20, true));
        content.addView(label("The same settings as the game's Enhancements page; saved when you press Play.", 12, false));
        for (String[] c : CHOICES) choice(c[0], c[1], c[2].split("\\|"), c[3].split("\\|"), c[4]);
        for (String[] s : SWITCHES) switchRow(s[0], s[1], s[2]);
        Button reset = new Button(this);
        reset.setText("Reset controls");
        reset.setOnClickListener(v -> {
            values.putAll(DEFAULTS);
            save();
            recreate();
        });
        content.addView(reset);
        Button playAgain = new Button(this);
        playAgain.setText("Play");
        playAgain.setOnClickListener(v -> startGame());
        content.addView(playAgain);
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
        for (Map.Entry<String, CheckBox> e : checks.entrySet()) values.put(e.getKey(), e.getValue().isChecked() ? "on" : "off");
    }

    @Override
    protected void onPause()
    {
        super.onPause();
        SessionLog.i(this, "launcher: onPause");
        collect();
    }
}
