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
import android.widget.ProgressBar;
import android.widget.ScrollView;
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
    private static final int REQ_FOLDER = 43;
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
    private TextView importSub;
    private TextView locationSub;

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
        View imp = row("Import game to private storage (fast)", importLabel(), v -> importDialog());
        importSub = (TextView) ((LinearLayout) imp).getChildAt(1);
        l.addView(imp);
        View loc = row("Game location", locationLabel(), v -> toggleLocation());
        locationSub = (TextView) ((LinearLayout) loc).getChildAt(1);
        l.addView(loc);

        l.addView(section("GPU"));
        View drv = row("Custom GPU driver", driverLabel(), v -> driverDialog());
        driverSub = (TextView) ((LinearLayout) drv).getChildAt(1);
        l.addView(drv);
        return panel("OPTIONS", l);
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

    // ---- custom GPU driver (libadrenotools) ----

    private File driversDir() {
        File d = new File(getFilesDir(), "driver");
        d.mkdirs();
        return d;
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
        for (String n : names) items.add("Use: " + n);
        for (String n : names) items.add("Delete: " + n);
        new AlertDialog.Builder(this)
                .setTitle("Custom GPU driver")
                .setItems(items.toArray(new String[0]), (dlg, which) -> {
                    if (which == 0) {
                        prefs.edit().putString("custom_driver", "").putString("custom_driver_lib", "").commit();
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
                        prefs.edit().putString("custom_driver", n).putString("custom_driver_lib", lib).commit();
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
        return p.isEmpty() ? "Default: /storage/emulated/0/ROTTR/rottr.iso" : p;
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
        if (req == REQ_FOLDER && res == RESULT_OK && data != null && data.getData() != null) {
            String path = pathFromTreeUri(data.getData());
            File dir = path == null ? null : new File(path);
            if (dir != null && !GameImport.hasXex(dir)) {
                File[] kids = dir.listFiles();
                if (kids != null) {
                    for (File k : kids) {
                        if (k.isDirectory() && GameImport.hasXex(k)) { dir = k; break; }
                    }
                }
            }
            if (dir == null || !GameImport.hasXex(dir)) {
                new AlertDialog.Builder(this).setTitle("Import game")
                        .setMessage("That folder has no default.xex. Pick the extracted game "
                                + "folder from Internal storage in the Files app.")
                        .setPositiveButton("OK", null).show();
                return;
            }
            prefs.edit().putString("extracted_path", dir.getAbsolutePath()).apply();
            runImport(dir, true);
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
            return pathFromId(DocumentsContract.getDocumentId(uri));
        } catch (Throwable t) {
            return null;
        }
    }

    private static String pathFromTreeUri(Uri uri) {
        try {
            if (!"com.android.externalstorage.documents".equals(uri.getAuthority())) return null;
            return pathFromId(DocumentsContract.getTreeDocumentId(uri));
        } catch (Throwable t) {
            return null;
        }
    }

    private static String pathFromId(String id) {
        try {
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

    // ---- private storage import (PRIVATE_IMPORT_V1) ----

    private String importLabel() {
        GameImport.Installed in = GameImport.installed(this);
        return in == null
                ? "Not imported - tap to copy the game inside the app, off shared storage"
                : "Imported " + GameImport.gb(in.bytes) + " (" + in.mode + ", " + in.files
                        + " files) - tap to re-import or resume";
    }

    private String locationLabel() {
        if (GameImport.installed(this) == null) return "Shared storage (ROTTR folder)";
        return prefs.getBoolean("use_private_game", true)
                ? "Private copy (fast) - tap to use shared storage again"
                : "Shared storage - tap to use the private copy";
    }

    private void refreshImportLabels() {
        if (importSub != null) importSub.setText(importLabel());
        if (locationSub != null) locationSub.setText(locationLabel());
    }

    private void toggleLocation() {
        if (GameImport.installed(this) == null) {
            Toast.makeText(this, "Import the game first.", Toast.LENGTH_LONG).show();
            return;
        }
        prefs.edit().putBoolean("use_private_game",
                !prefs.getBoolean("use_private_game", true)).apply();
        refreshImportLabels();
    }

    private void importDialog() {
        if (!hasAllFiles()) {
            Toast.makeText(this, "Allow \"All files access\" first, so the shared game can be read.",
                    Toast.LENGTH_LONG).show();
            requestAllFiles();
            return;
        }
        File extracted = GameImport.findExtracted(prefs);
        File iso = GameImport.findIso(prefs);
        java.util.List<String> items = new java.util.ArrayList<>();
        if (extracted != null) items.add("Extracted folder: " + extracted.getAbsolutePath());
        if (iso != null) items.add("ISO file: " + iso.getAbsolutePath());
        items.add("Choose extracted folder...");
        new AlertDialog.Builder(this)
                .setTitle("Import game to private storage")
                .setMessage("One real copy inside the app, like the PC port. Saves and shader "
                        + "cache stay where they are, the original is not touched, and an "
                        + "interrupted import resumes. Keep the app open while it copies.")
                .setItems(items.toArray(new String[0]), (dlg, which) -> {
                    String picked = items.get(which);
                    if (picked.startsWith("Extracted")) {
                        runImport(extracted, true);
                    } else if (picked.startsWith("ISO")) {
                        runImport(iso, false);
                    } else {
                        try {
                            startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE),
                                    REQ_FOLDER);
                        } catch (Throwable t) {
                            Toast.makeText(this, "No folder picker available",
                                    Toast.LENGTH_LONG).show();
                        }
                    }
                })
                .setNegativeButton("Close", null)
                .show();
    }

    private void runImport(File source, boolean extracted) {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(20), dp(12), dp(20), dp(4));
        TextView status = label("Starting...", 13, TEXT, false);
        ProgressBar bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setMax(1000);
        box.addView(status);
        box.addView(bar);
        GameImport[] job = new GameImport[1];
        AlertDialog dialog = new AlertDialog.Builder(this)
                .setTitle("Importing game to private storage")
                .setView(box)
                .setCancelable(false)
                .setNegativeButton("Cancel", (d, w) -> {
                    if (job[0] != null) job[0].cancel();
                })
                .create();
        dialog.show();
        job[0] = new GameImport(this, (file, done, total, bps) -> runOnUiThread(() -> {
            if (total <= 0) {
                status.setText(file);
                return;
            }
            bar.setProgress((int) (done * 1000 / total));
            status.setText(String.format(java.util.Locale.US,
                    "%d%%  %s / %s  %.0f MB/s\n%s", done * 100 / total,
                    GameImport.gb(done), GameImport.gb(total), bps / 1e6, file));
        }));
        new Thread(() -> {
            GameImport.Result r = extracted ? job[0].importExtracted(source)
                    : job[0].importIso(source);
            if (r.ok) prefs.edit().putBoolean("use_private_game", true).apply();
            runOnUiThread(() -> {
                dialog.dismiss();
                refreshImportLabels();
                new AlertDialog.Builder(this)
                        .setTitle(r.ok ? "Import done" : "Import not finished")
                        .setMessage(r.message)
                        .setPositiveButton("OK", null)
                        .show();
            });
        }, "rottr-import").start();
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
        if (!iso.isEmpty() && !GameImport.usingPrivate(this, prefs)) {
            File image = new File(iso);
            if (!image.isFile() || !image.canRead()) {
                Toast.makeText(this, "ISO is missing or unreadable: " + iso,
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
