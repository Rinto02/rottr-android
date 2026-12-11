package com.rottr.android;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.DocumentsContract;
import android.provider.Settings;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;

/**
 * Start screen: Lara background, START / OPTIONS / ABOUT. Options is a scrollable
 * list (game file, graphics, performance, controls, diagnostics). Settings are
 * saved to SharedPreferences and written to files/rottr.toml on START.
 */
public class RottrLauncher extends Activity {
    private static final int REQ_ISO = 41;
    private static final int REQ_DRIVER = 42;
    private TextView driverSub;
    private static final int GOLD = 0xFFD9B58A;
    private static final int CYAN = 0xFF55DDE8;
    private static final int TEXT = 0xFFF2F5F8;
    private static final int SUB = 0xFFAEB9C4;

    private SharedPreferences prefs;
    private FrameLayout stage;
    private String page = "main";
    private boolean askedPermission;
    private TextView isoSub;

    private int dp(float v) {
        return (int) (v * getResources().getDisplayMetrics().density + 0.5f);
    }

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        BackHandler.install(this, this::handleBack);
        prefs = RottrConfig.prefs(this);
        askedPermission = b != null && b.getBoolean("asked");
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(0xFF0B1420);
        ImageView bg = new ImageView(this);
        bg.setImageResource(getResources().getIdentifier("rottr_bg", "drawable", getPackageName()));
        bg.setScaleType(ImageView.ScaleType.CENTER_CROP);
        root.addView(bg, new FrameLayout.LayoutParams(-1, -1));
        stage = new FrameLayout(this);
        root.addView(stage, new FrameLayout.LayoutParams(-1, -1));
        setContentView(root);
        show("main");
    }

    @Override
    protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        out.putBoolean("asked", askedPermission);
    }

    @Override
    public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus) {
            getWindow().getDecorView().setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                            | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        }
    }

    private long lastBackMs;

    @Override
    public void onBackPressed() {
        handleBack();
    }

    private void handleBack() {
        if (!page.equals("main")) {
            show("main");
            return;
        }
        long now = android.os.SystemClock.elapsedRealtime();
        if (now - lastBackMs > 2000) {
            lastBackMs = now;
            Toast.makeText(this, "Press back again to exit", Toast.LENGTH_SHORT).show();
            return;
        }
        finishAndRemoveTask();
    }

    // ---- pages ----

    private void show(String which) {
        page = which;
        stage.removeAllViews();
        switch (which) {
            case "options": stage.addView(optionsPage()); break;
            case "about": stage.addView(aboutPage()); break;
            default: stage.addView(mainPage()); break;
        }
        TextView foot = label("github.com/rinto02", 12, SUB, false);
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.START);
        lp.setMargins(dp(32), 0, 0, dp(14));
        stage.addView(foot, lp);
    }

    private View mainPage() {
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setGravity(Gravity.CENTER_VERTICAL);
        col.setPadding(dp(32), dp(16), dp(16), dp(36));
        TextView a = label("R I S E   O F   T H E", 14, GOLD, true);
        TextView t = label("TOMB RAIDER", 46, TEXT, true);
        t.setTypeface(font("anton_regular"));
        t.setLetterSpacing(0.03f);
        TextView s = label("ROTTR RECOMPILED  •  UNOFFICIAL ANDROID PORT", 12, GOLD, true);
        col.addView(a);
        col.addView(t);
        col.addView(s);
        LinearLayout.LayoutParams gap = new LinearLayout.LayoutParams(-2, dp(18));
        col.addView(new View(this), gap);
        col.addView(menuButton("START", true, v -> start()), btnLp());
        col.addView(menuButton("OPTIONS", false, v -> show("options")), btnLp());
        col.addView(menuButton("ABOUT", false, v -> show("about")), btnLp());
        return col;
    }

    private LinearLayout.LayoutParams btnLp() {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(dp(250), dp(44));
        lp.topMargin = dp(8);
        return lp;
    }

    private View panel(String title, View body) {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setBackground(glass(0xB3101A26, 0x33FFFFFF, 14));
        box.setPadding(dp(14), dp(10), dp(14), dp(10));
        LinearLayout head = new LinearLayout(this);
        head.setGravity(Gravity.CENTER_VERTICAL);
        TextView back = label("←", 22, TEXT, true);
        back.setPadding(dp(8), dp(2), dp(14), dp(2));
        back.setOnClickListener(v -> show("main"));
        head.addView(back);
        head.addView(label(title, 18, TEXT, true));
        box.addView(head);
        ScrollView sv = new ScrollView(this);
        sv.setVerticalScrollBarEnabled(false);
        sv.addView(body);
        box.addView(sv, new LinearLayout.LayoutParams(-1, 0, 1f));
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(
                Math.min(dp(520), getResources().getDisplayMetrics().widthPixels * 6 / 10), -1,
                Gravity.START);
        lp.setMargins(dp(28), dp(22), 0, dp(40));
        box.setLayoutParams(lp);
        return box;
    }

    private View optionsPage() {
        LinearLayout l = new LinearLayout(this);
        l.setOrientation(LinearLayout.VERTICAL);

        l.addView(section("GAME"));
        isoSub = null;
        View iso = row("Choose ISO file", isoLabel(), v -> pickIso());
        isoSub = (TextView) ((LinearLayout) iso).getChildAt(1);
        l.addView(iso);
        l.addView(row("All files access", hasAllFiles() ? "Granted" : "Not granted - tap to open settings",
                v -> requestAllFiles()));

        l.addView(section("GRAPHICS"));
        ensureBundledDriver();
        View drv = row("Custom GPU driver", driverLabel(), v -> driverDialog());
        driverSub = (TextView) ((LinearLayout) drv).getChildAt(1);
        l.addView(drv);
        l.addView(choice("Render target path", "rt_path", "fbo",
                new String[] {"Framebuffer objects (compatible)", "Fragment shader interlock (needs GPU support)",
                    "Auto (let the engine choose)"},
                new String[] {"fbo", "fsi", "auto"}));
        l.addView(choice("Resolution", "resolution", "1280x720",
                new String[] {"960 x 540 (fastest)", "1280 x 720 (default)", "1920 x 1080 (heavy)"},
                new String[] {"960x540", "1280x720", "1920x1080"}));
        l.addView(choice("Render scale", "res_scale", "1",
                new String[] {"1x (native Xbox 360)", "2x (very heavy)"}, new String[] {"1", "2"}));
        l.addView(choice("Anti-aliasing", "aa", "none",
                new String[] {"Off", "FXAA", "FXAA extreme"}, new String[] {"none", "fxaa", "fxaa_extreme"}));
        l.addView(choice("Anisotropic filtering", "aniso", "3",
                new String[] {"Off", "2x", "4x", "8x"}, new String[] {"0", "2", "3", "4"}));
        l.addView(choice("Frame limit", "frame_limit", "0",
                new String[] {"No limit", "30 FPS", "60 FPS"}, new String[] {"0", "30", "60"}));
        l.addView(toggle("VSync", "Wait for display refresh", "vsync", true));

        l.addView(section("PERFORMANCE"));
        l.addView(toggle("Asynchronous shader compilation",
                "Compile shaders in the background; less stutter, brief glitches", "async_shaders", true));
        l.addView(toggle("Fast mode: skip GPU readbacks",
                "Less CPU/GPU sync; may break effects that read GPU data", "skip_readback", false));
        l.addView(toggle("Host occlusion queries", "Turn off for speed if objects pop wrongly", "occlusion", true));
        l.addView(choice("Memory / texture cache", "tex_cache", "auto",
                new String[] {"Auto (by phone RAM, 12 GB = Max)", "Low (4-6 GB)", "Balanced (6-8 GB)",
                    "High (8-10 GB)", "Max (12 GB+)"},
                new String[] {"auto", "low", "balanced", "high", "max"}));
        l.addView(choice("Pipeline compile threads", "pipeline_threads", "-1",
                new String[] {"Automatic", "2 threads", "4 threads"}, new String[] {"-1", "2", "4"}));
        l.addView(section("COMPATIBILITY (try if the picture is wrong)"));
        l.addView(toggle("Sparse shared memory", "Off is safer on Adreno; turn on only to compare",
                "sparse", false));
        l.addView(choice("Resolve readback", "resolve_readback", "none",
                new String[] {"None (fast, default)", "Fast", "Some", "Full (slow, most compatible)"},
                new String[] {"none", "fast", "some", "full"}));
        l.addView(toggle("Direct host resolve", "Off copies render results through memory (slower)",
                "direct_resolve", true));
        l.addView(toggle("Gamma targets as 16-bit", "Turn off to use sRGB targets instead",
                "gamma_unorm16", true));
        l.addView(toggle("Bypass gamma ramp", "Colour test: turn on if the whole picture is one tint",
                "bypass_gamma", false));
        l.addView(toggle("Dynamic rendering", "Turn off if the picture is flat or garbled",
                "dyn_render", true));
        l.addView(toggle("Performance HUD", "Opens the SDK debug overlay a few seconds after start; "
                + "tap HUD in game to toggle", "hud", false));

        l.addView(section("CONTROLS & AUDIO"));
        l.addView(toggle("On-screen controls", "Touch gamepad (digital sticks). Off if you use a controller",
                "touch", true));
        l.addView(row("Customize on-screen controls", "Move buttons, change size and opacity",
                v -> startActivity(new Intent(this, ControlsEditorActivity.class))));
        l.addView(toggle("Sound", "Game audio", "sound", true));

        l.addView(section("DIAGNOSTICS"));
        l.addView(toggle("Verbose diagnostic log", "Slower. Log to ROTTR/rottr_log.txt; crash report goes to "
                + "Download/rottr_crash_log.txt", "verbose_log", false));
        l.addView(row("Reset all options", "Restore defaults", v -> {
            prefs.edit().clear().apply();
            show("options");
        }));
        return panel("OPTIONS", l);
    }

    private View aboutPage() {
        LinearLayout l = new LinearLayout(this);
        l.setOrientation(LinearLayout.VERTICAL);
        String ver = "";
        try {
            ver = getPackageManager().getPackageInfo(getPackageName(), 0).versionName;
        } catch (Throwable ignored) {}
        l.addView(label("RISE OF THE TOMB RAIDER", 15, GOLD, true));
        l.addView(label("Unofficial Android port - version " + ver, 13, TEXT, false));
        l.addView(label("Developed by @rinto02", 13, TEXT, false));
        l.addView(label("Powered by ReXGlue (Xbox 360 static recompilation)", 13, TEXT, false));
        l.addView(section("WHAT THIS PROJECT IS"));
        l.addView(body("ReXGlue statically recompiles the supplied Xbox 360 game executable into C++ "
                + "ahead of time, then the Android NDK builds native arm64 libraries. "
                + "The game runs through ReXGlue's runtime and Xenos command processor on the "
                + "device's native Android Vulkan path."));
        l.addView(section("STATUS"));
        l.addView(body("Experimental. The recompiled game and the Android app are built automatically on "
                + "GitHub. Booting the game, graphics output and performance are still being worked on, "
                + "so expect crashes. Please send rottr_crash_log.txt (Download folder) and "
                + "ROTTR/rottr_log.txt with any report."));
        l.addView(section("GAME FILES"));
        l.addView(body("No game data is included. You need your own legal copy of the Xbox 360 game as an ISO "
                + "(base game; the title update is not applied yet). Default location: "
                + "/storage/emulated/0/ROTTR/rottr.iso"));
        l.addView(section("CREDITS"));
        l.addView(body("ReXGlue SDK and the Xbox 360 recompilation community; SDL3; "
                + "Rise of the Tomb Raider belongs to Crystal Dynamics / Square Enix. "
                + "This project is not affiliated with them."));
        return panel("ABOUT", l);
    }

    // ---- widgets ----

    /** Bundled fonts (res/font): Montserrat for UI text, Anton for the title. */
    private Typeface font(String name) {
        try {
            int id = getResources().getIdentifier(name, "font", getPackageName());
            Typeface f = id != 0 ? getResources().getFont(id) : null;
            if (f != null) return f;
        } catch (Throwable ignored) {}
        return Typeface.DEFAULT;
    }

    private TextView label(String s, int sp, int color, boolean bold) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(sp);
        t.setTextColor(color);
        t.setTypeface(font(bold ? "montserrat_bold" : "montserrat_medium"));
        if (bold && sp <= 16) t.setLetterSpacing(0.12f);
        return t;
    }

    private View body(String s) {
        TextView t = label(s, 13, SUB, false);
        t.setLineSpacing(0, 1.15f);
        t.setPadding(0, dp(2), 0, dp(2));
        return t;
    }

    private View section(String s) {
        TextView t = label(s, 12, CYAN, true);
        t.setPadding(dp(2), dp(14), 0, dp(6));
        return t;
    }

    private GradientDrawable glass(int fill, int stroke, int radiusDp) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(fill);
        g.setCornerRadius(dp(radiusDp));
        g.setStroke(dp(1), stroke);
        return g;
    }

    private View menuButton(String text, boolean primary, View.OnClickListener l) {
        TextView t = label(text, 15, TEXT, true);
        t.setGravity(Gravity.CENTER_VERTICAL);
        t.setPadding(dp(16), 0, dp(16), 0);
        t.setBackground(primary ? glass(0x6642A9BC, CYAN, 10) : glass(0x66101A26, 0x44FFFFFF, 10));
        t.setOnClickListener(l);
        return t;
    }

    private View row(String title, String sub, View.OnClickListener l) {
        LinearLayout r = new LinearLayout(this);
        r.setOrientation(LinearLayout.VERTICAL);
        r.setBackground(glass(0x55101A26, 0x33FFFFFF, 10));
        r.setPadding(dp(12), dp(8), dp(12), dp(8));
        r.addView(label(title, 14, TEXT, true));
        TextView s = label(sub, 12, SUB, false);
        r.addView(s);
        r.setOnClickListener(l);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
        lp.bottomMargin = dp(6);
        r.setLayoutParams(lp);
        return r;
    }

    private View choice(String title, String key, String def, String[] labels, String[] values) {
        final TextView[] subRef = new TextView[1];
        View r = row(title, labelFor(key, def, labels, values), v -> {
            String cur = prefs.getString(key, def);
            int sel = 0;
            for (int i = 0; i < values.length; i++) if (values[i].equals(cur)) sel = i;
            new AlertDialog.Builder(this, android.R.style.Theme_Material_Dialog_Alert)
                    .setTitle(title)
                    .setSingleChoiceItems(labels, sel, (d, which) -> {
                        prefs.edit().putString(key, values[which]).apply();
                        subRef[0].setText(labels[which]);
                        d.dismiss();
                    })
                    .show();
        });
        subRef[0] = (TextView) ((LinearLayout) r).getChildAt(1);
        return r;
    }

    private String labelFor(String key, String def, String[] labels, String[] values) {
        String cur = prefs.getString(key, def);
        for (int i = 0; i < values.length; i++) if (values[i].equals(cur)) return labels[i];
        return labels[0];
    }

    private View toggle(String title, String sub, String key, boolean def) {
        LinearLayout r = new LinearLayout(this);
        r.setOrientation(LinearLayout.HORIZONTAL);
        r.setGravity(Gravity.CENTER_VERTICAL);
        r.setBackground(glass(0x55101A26, 0x33FFFFFF, 10));
        r.setPadding(dp(12), dp(8), dp(12), dp(8));
        LinearLayout txt = new LinearLayout(this);
        txt.setOrientation(LinearLayout.VERTICAL);
        txt.addView(label(title, 14, TEXT, true));
        txt.addView(label(sub, 12, SUB, false));
        r.addView(txt, new LinearLayout.LayoutParams(0, -2, 1f));
        Switch sw = new Switch(this);
        sw.setChecked(prefs.getBoolean(key, def));
        sw.setOnCheckedChangeListener((b, on) -> prefs.edit().putBoolean(key, on).apply());
        r.addView(sw);
        r.setOnClickListener(v -> sw.toggle());
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
        lp.bottomMargin = dp(6);
        r.setLayoutParams(lp);
        return r;
    }

    // ---- custom GPU driver (libadrenotools) ----

    private File driversDir() {
        File d = new File(getFilesDir(), "driver");
        d.mkdirs();
        return d;
    }

    // Bundled Turnip v27.0.0-R3 / V40 (StevenMXZ Adreno-Tools-Drivers,
    // Mesa/freedesktop, for Adreno 840/830/829/825/810). Extracted once
    // into files/driver so the SDK adrenotools loader can use it, and
    // auto-selected on known Adreno 8xx SoCs until the user picks a
    // driver themselves.
    private static final String BUNDLED_DRIVER = "Turnip_v27.0.0-R3";

    private boolean isAdreno8xxSoc() {
        String soc = "";
        try { soc = android.os.Build.SOC_MODEL; } catch (Throwable t) { }
        if (soc == null) soc = "";
        soc = soc.toUpperCase(java.util.Locale.US);
        return soc.contains("SM8750") || soc.contains("SM8735")
                || soc.contains("SM8850") || soc.contains("SM8845")
                || soc.contains("SM7750") || soc.contains("SM7635");
    }

    private void ensureBundledDriver() {
        try {
            File dest = new File(driversDir(), BUNDLED_DRIVER);
            if (!new File(dest, "libvulkan_freedreno.so").exists()) {
                dest.mkdirs();
                try (java.io.InputStream in = getAssets().open(
                        "drivers/" + BUNDLED_DRIVER + ".zip");
                     java.util.zip.ZipInputStream zip =
                             new java.util.zip.ZipInputStream(in)) {
                    java.util.zip.ZipEntry e;
                    byte[] buf = new byte[65536];
                    while ((e = zip.getNextEntry()) != null) {
                        String name = new File(e.getName()).getName();
                        if (name.isEmpty()) continue;
                        try (java.io.FileOutputStream out =
                                     new java.io.FileOutputStream(new File(dest, name))) {
                            int n;
                            while ((n = zip.read(buf)) > 0) out.write(buf, 0, n);
                        }
                    }
                }
            }
            if (!prefs.getBoolean("driver_chosen", false)
                    && (prefs.getString("custom_driver", "").isEmpty()
                        || prefs.getString("custom_driver", "").equals("Turnip_Gen8_V38"))
                    && isAdreno8xxSoc()
                    && new File(dest, "libvulkan_freedreno.so").exists()) {
                prefs.edit().putString("custom_driver", BUNDLED_DRIVER)
                        .putString("custom_driver_lib", "libvulkan_freedreno.so")
                        .commit();
            }
        } catch (Throwable t) {
            // Bundled driver is best-effort; system driver still works.
        }
    }

    private String driverLabel() {
        String d = prefs.getString("custom_driver", "");
        return d.isEmpty() ? "System driver (tap to install or choose a custom one)"
                : "Custom: " + d;
    }

    private void refreshDriverLabel() {
        if (driverSub != null) driverSub.setText(driverLabel());
    }

    private void driverDialog() {
        java.util.List<String> names = new java.util.ArrayList<>();
        File[] kids = driversDir().listFiles();
        if (kids != null) {
            for (File k : kids) {
                if (k.isDirectory() && !k.getName().equals("tmp")) names.add(k.getName());
            }
        }
        java.util.Collections.sort(names);
        java.util.List<String> items = new java.util.ArrayList<>();
        items.add("Use system driver");
        items.add("Install driver file (.zip or .so)...");
        for (String n : names) items.add("Use: " + n + (n.equals(BUNDLED_DRIVER) ? " (recommended for Adreno 8xx)" : ""));
        for (String n : names) items.add("Delete: " + n);
        new AlertDialog.Builder(this)
                .setTitle("Custom GPU driver")
                .setItems(items.toArray(new String[0]), (dlg, which) -> {
                    if (which == 0) {
                        prefs.edit().putString("custom_driver", "").putString("custom_driver_lib", "").putBoolean("driver_chosen", true).commit();
                        refreshDriverLabel();
                    } else if (which == 1) {
                        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                        i.addCategory(Intent.CATEGORY_OPENABLE);
                        i.setType("*/*");
                        try {
                            startActivityForResult(i, REQ_DRIVER);
                        } catch (Throwable t) {
                            Toast.makeText(this, "No file picker available", Toast.LENGTH_LONG).show();
                        }
                    } else if (which < 2 + names.size()) {
                        String n = names.get(which - 2);
                        String lib = driverLibrary(new File(driversDir(), n));
                        if (lib == null) {
                            Toast.makeText(this, "Driver folder has no .so library", Toast.LENGTH_LONG).show();
                            return;
                        }
                        prefs.edit().putString("custom_driver", n).putString("custom_driver_lib", lib).putBoolean("driver_chosen", true).commit();
                        refreshDriverLabel();
                        Toast.makeText(this, "Selected. If the game fails to start, choose the system driver again.",
                                Toast.LENGTH_LONG).show();
                    } else {
                        String n = names.get(which - 2 - names.size());
                        deleteRecursive(new File(driversDir(), n));
                        if (n.equals(prefs.getString("custom_driver", ""))) {
                            prefs.edit().putString("custom_driver", "").putString("custom_driver_lib", "").commit();
                        }
                        refreshDriverLabel();
                    }
                })
                .setNegativeButton("Close", null)
                .show();
    }

    private static void deleteRecursive(File f) {
        File[] kids = f.listFiles();
        if (kids != null) for (File k : kids) deleteRecursive(k);
        f.delete();
    }

    /** Library file name for an installed driver: meta.json libraryName, else the only .so. */
    private static String driverLibrary(File dir) {
        try {
            File meta = new File(dir, "meta.json");
            if (meta.isFile()) {
                byte[] b = new byte[(int) meta.length()];
                try (java.io.FileInputStream in = new java.io.FileInputStream(meta)) {
                    int off = 0;
                    while (off < b.length) {
                        int n = in.read(b, off, b.length - off);
                        if (n < 0) break;
                        off += n;
                    }
                }
                String lib = new org.json.JSONObject(new String(b, "UTF-8")).optString("libraryName", "");
                if (!lib.isEmpty() && new File(dir, lib).isFile()) return lib;
            }
        } catch (Throwable ignored) {}
        File[] kids = dir.listFiles();
        if (kids != null) {
            for (File k : kids) {
                if (k.isFile() && k.getName().endsWith(".so")) return k.getName();
            }
        }
        return null;
    }

    private void installDriver(Uri uri) {
        try {
            String name = "driver";
            try (android.database.Cursor c = getContentResolver().query(uri, null, null, null, null)) {
                if (c != null && c.moveToFirst()) {
                    int i = c.getColumnIndex(android.provider.OpenableColumns.DISPLAY_NAME);
                    if (i >= 0) name = c.getString(i);
                }
            }
            String id = name.replaceAll("\\.(zip|so)$", "").replaceAll("[^A-Za-z0-9._-]", "_");
            if (id.isEmpty()) id = "driver";
            File dest = new File(driversDir(), id);
            deleteRecursive(dest);
            dest.mkdirs();
            try (java.io.InputStream in = getContentResolver().openInputStream(uri)) {
                if (name.toLowerCase(java.util.Locale.ROOT).endsWith(".zip")) {
                    try (java.util.zip.ZipInputStream z = new java.util.zip.ZipInputStream(in)) {
                        java.util.zip.ZipEntry e;
                        while ((e = z.getNextEntry()) != null) {
                            if (e.isDirectory()) continue;
                            String leaf = new File(e.getName()).getName();
                            copy(z, new File(dest, leaf));
                        }
                    }
                } else {
                    copy(in, new File(dest, name));
                }
            }
            String lib = driverLibrary(dest);
            if (lib == null) {
                deleteRecursive(dest);
                Toast.makeText(this, "No driver library (.so) found in that file", Toast.LENGTH_LONG).show();
                return;
            }
            prefs.edit().putString("custom_driver", id).putString("custom_driver_lib", lib).commit();
            refreshDriverLabel();
            Toast.makeText(this, "Installed and selected: " + id, Toast.LENGTH_LONG).show();
        } catch (Throwable t) {
            Toast.makeText(this, "Driver install failed: " + t, Toast.LENGTH_LONG).show();
        }
    }

    private static void copy(java.io.InputStream in, File out) throws java.io.IOException {
        try (java.io.FileOutputStream o = new java.io.FileOutputStream(out)) {
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) > 0) o.write(buf, 0, n);
        }
    }

    // ---- game file / permission ----

    private String isoLabel() {
        String p = prefs.getString("iso_path", "");
        if (!p.isEmpty()) return p;
        // ShiftGlue needs the extracted game folder (default.xex inside),
        // not an ISO image.
        return getPackageName().endsWith(".sg")
                ? "Default: extracted game folder in /storage/emulated/0/ROTTR"
                : "Default: /storage/emulated/0/ROTTR/rottr.iso";
    }

    private void pickIso() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        try {
            startActivityForResult(i, REQ_ISO);
        } catch (Throwable t) {
            Toast.makeText(this, "No file picker available", Toast.LENGTH_LONG).show();
        }
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req == REQ_DRIVER && res == RESULT_OK && data != null && data.getData() != null) {
            installDriver(data.getData());
            return;
        }
        if (req != REQ_ISO || res != RESULT_OK || data == null || data.getData() == null) return;
        String path = pathFromUri(data.getData());
        if (path == null) {
            Toast.makeText(this, "Pick the ISO from Internal storage or the SD card in the Files app "
                    + "(not from Recent/Downloads shortcuts).", Toast.LENGTH_LONG).show();
            return;
        }
        prefs.edit().putString("iso_path", path).apply();
        if (isoSub != null) isoSub.setText(path);
    }

    private static String pathFromUri(Uri uri) {
        try {
            if (!"com.android.externalstorage.documents".equals(uri.getAuthority())) return null;
            String id = DocumentsContract.getDocumentId(uri);
            int c = id.indexOf(':');
            if (c < 0) return null;
            String vol = id.substring(0, c);
            String rel = id.substring(c + 1);
            if (vol.equals("primary")) return "/storage/emulated/0/" + rel;
            return "/storage/" + vol + "/" + rel;
        } catch (Throwable t) {
            return null;
        }
    }

    private boolean hasAllFiles() {
        return Build.VERSION.SDK_INT < 30 || Environment.isExternalStorageManager();
    }

    private void requestAllFiles() {
        if (Build.VERSION.SDK_INT < 30) {
            requestPermissions(new String[] {android.Manifest.permission.READ_EXTERNAL_STORAGE,
                    android.Manifest.permission.WRITE_EXTERNAL_STORAGE}, 1);
            return;
        }
        try {
            startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                    Uri.parse("package:" + getPackageName())));
        } catch (Throwable t) {
            try {
                startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
            } catch (Throwable ignored) {
                Toast.makeText(this, "Open Settings > Apps > ROTTR Recompiled > Permissions", Toast.LENGTH_LONG).show();
            }
        }
    }

    private void start() {
        if (!hasAllFiles() && !askedPermission) {
            askedPermission = true;
            Toast.makeText(this, "Allow \"All files access\", press back, then tap START again.",
                    Toast.LENGTH_LONG).show();
            requestAllFiles();
            return;
        }
        String iso = prefs.getString("iso_path", "");
        if (!iso.isEmpty()) {
            File image = new File(iso);
            // ShiftGlue: selection may be the extracted folder, its
            // default.xex, or an ISO whose folder holds the extracted game.
            boolean ok = getPackageName().endsWith(".sg")
                    ? image.canRead() && (image.isFile() || image.isDirectory())
                    : image.isFile() && image.canRead();
            if (!ok) {
                Toast.makeText(this, "Game selection is missing or unreadable: " + iso,
                        Toast.LENGTH_LONG).show();
                return;
            }
        }
        if (!RottrConfig.write(this)) {
            Toast.makeText(this, "Could not write game configuration. Check app storage.",
                    Toast.LENGTH_LONG).show();
            return;
        }
        prefs.edit().commit();
        startActivity(new Intent(this, RottrActivity.class));
    }
}
