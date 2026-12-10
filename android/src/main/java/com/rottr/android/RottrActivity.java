package com.rottr.android;

import android.app.ActivityManager;
import android.app.ApplicationExitInfo;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.pm.ActivityInfo;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.MediaStore;

import org.libsdl.app.SDLActivity;

import java.io.BufferedReader;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.io.PrintWriter;
import java.io.StringWriter;
import java.util.List;

/**
 * SDLActivity plus crash diagnostics that need no permission and no adb.
 *
 * Every start writes "rottr_crash_log.txt" to the Downloads folder (MediaStore,
 * no permission needed) and to the app's own files dir. It contains: why the
 * previous process died (ApplicationExitInfo, including the native tombstone
 * text for a signal crash), this process's logcat, library load errors and any
 * uncaught Java exception.
 */
public class RottrActivity extends SDLActivity {
    private static final String NAME = "rottr_crash_log.txt";
    private final StringBuilder report = new StringBuilder();

    private void add(String s) {
        synchronized (report) { report.append(s).append('\n'); }
    }

    private void flush() {
        String text;
        synchronized (report) { text = report.toString(); }
        try {
            File dir = getExternalFilesDir(null);
            if (dir == null) dir = getFilesDir();
            try (FileOutputStream out = new FileOutputStream(new File(dir, NAME))) {
                out.write(text.getBytes("UTF-8"));
            }
        } catch (Throwable ignored) {}
        try {
            ContentResolver cr = getContentResolver();
            Uri uri = null;
            if (Build.VERSION.SDK_INT >= 29) {
                Uri coll = MediaStore.Downloads.EXTERNAL_CONTENT_URI;
                try (Cursor c = cr.query(coll, new String[] {MediaStore.MediaColumns._ID},
                        MediaStore.MediaColumns.DISPLAY_NAME + "=?", new String[] {NAME}, null)) {
                    if (c != null && c.moveToFirst()) {
                        uri = android.content.ContentUris.withAppendedId(coll, c.getLong(0));
                    }
                }
                if (uri == null) {
                    ContentValues v = new ContentValues();
                    v.put(MediaStore.MediaColumns.DISPLAY_NAME, NAME);
                    v.put(MediaStore.MediaColumns.MIME_TYPE, "text/plain");
                    v.put(MediaStore.MediaColumns.RELATIVE_PATH, "Download");
                    uri = cr.insert(coll, v);
                }
                if (uri != null) {
                    try (OutputStream o = cr.openOutputStream(uri, "wt")) {
                        o.write(text.getBytes("UTF-8"));
                    }
                }
            }
        } catch (Throwable ignored) {}
    }

    private static String printable(byte[] b) {
        StringBuilder sb = new StringBuilder();
        StringBuilder run = new StringBuilder();
        for (byte x : b) {
            if (x >= 32 && x < 127) {
                run.append((char) x);
            } else {
                if (run.length() >= 4) sb.append(run).append('\n');
                run.setLength(0);
            }
        }
        if (run.length() >= 4) sb.append(run).append('\n');
        return sb.toString();
    }

    private void previousExit() {
        if (Build.VERSION.SDK_INT < 30) return;
        try {
            ActivityManager am = (ActivityManager) getSystemService(ACTIVITY_SERVICE);
            List<ApplicationExitInfo> list = am.getHistoricalProcessExitReasons(getPackageName(), 0, 3);
            add("== previous process exits (newest first) ==");
            for (ApplicationExitInfo e : list) {
                add("time=" + e.getTimestamp() + " reason=" + e.getReason() + " status=" + e.getStatus()
                        + " importance=" + e.getImportance() + " desc=" + e.getDescription());
                try (InputStream in = e.getTraceInputStream()) {
                    if (in != null) {
                        ByteArrayOutputStream bo = new ByteArrayOutputStream();
                        byte[] buf = new byte[8192];
                        int n;
                        while ((n = in.read(buf)) > 0 && bo.size() < (1 << 20)) bo.write(buf, 0, n);
                        add("-- native/ANR trace text --");
                        add(printable(bo.toByteArray()));
                    }
                } catch (Throwable t) { add("trace read failed: " + t); }
            }
        } catch (Throwable t) {
            add("exit info failed: " + t);
        }
    }

    private void logcat() {
        try {
            Process p = new ProcessBuilder("logcat", "-d", "-v", "threadtime", "-t", "3000")
                    .redirectErrorStream(true).start();
            try (BufferedReader r = new BufferedReader(new InputStreamReader(p.getInputStream()))) {
                add("== logcat (own app, last 3000 lines) ==");
                String line;
                while ((line = r.readLine()) != null) add(line);
            }
        } catch (Throwable t) {
            add("logcat failed: " + t);
        }
    }

    /**
     * ShiftGlue APK (com.rottr.android.sg): SDL is inside librexruntime.so,
     * there is no libSDL3.so. ReXGlue APK keeps the SDL3 + main pair.
     */
    @Override
    protected String[] getLibraries() {
        if (getPackageName().endsWith(".sg")) {
            return new String[] {"c++_shared", "rexruntime", "main"};
        }
        return super.getLibraries();
    }

    /** Called reflectively by ShiftGlue's settings UI to import a GPU driver. */
    public void importGpuDriver() {
        runOnUiThread(() -> {
            android.widget.Toast.makeText(this,
                    "Install or choose the GPU driver in the launcher options",
                    android.widget.Toast.LENGTH_LONG).show();
            startActivity(new android.content.Intent(this, RottrLauncher.class)
                    .addFlags(android.content.Intent.FLAG_ACTIVITY_REORDER_TO_FRONT));
        });
    }

    /** Guest FPS from native presented-frame counting (ShiftGlue) / overlay (ReXGlue). */
    private static native float nativeGuestFps();

    private static native int nativeGpuBusyPercent();

    static int gpuBusyPercent() {
        try {
            return nativeGpuBusyPercent();
        } catch (Throwable t) {
            return -1;
        }
    }

    static float guestFps() {
        try {
            return nativeGuestFps();
        } catch (Throwable t) {
            return -1f;
        }
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        // The game runs in its own process (":game"); the native runtime cannot be restarted
        // in-process, so end it cleanly. This also avoids the shutdown mutex abort.
        if (isFinishing()) {
            android.os.Process.killProcess(android.os.Process.myPid());
        }
    }

    private long lastBackMs;

    @Override
    public void onBackPressed() {
        handleBack();
    }

    private void handleBack() {
        long now = android.os.SystemClock.elapsedRealtime();
        if (now - lastBackMs > 2000) {
            lastBackMs = now;
            android.widget.Toast.makeText(this, "Press back again to exit the game",
                    android.widget.Toast.LENGTH_SHORT).show();
            return;
        }
        startActivity(new android.content.Intent(this, RottrLauncher.class)
                .addFlags(android.content.Intent.FLAG_ACTIVITY_REORDER_TO_FRONT));
        finish();
    }

    /** Keep the game in landscape even if SDL's native orientation hint requests portrait. */
    @Override
    public void setOrientationBis(int width, int height, boolean resizable, String hint) {
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        add("rottr diag: sdk=" + Build.VERSION.SDK_INT + " device=" + Build.MANUFACTURER + " "
                + Build.MODEL + " abis=" + java.util.Arrays.toString(Build.SUPPORTED_ABIS));
        add("nativeLibraryDir=" + getApplicationInfo().nativeLibraryDir);
        try {
            String[] files = new File(getApplicationInfo().nativeLibraryDir).list();
            add("libs: " + (files == null ? "none" : java.util.Arrays.toString(files)));
        } catch (Throwable ignored) {}
        try {
            File toml = new File(getFilesDir(), "rottr.toml");
            if (toml.exists()) {
                add("== files/rottr.toml (" + toml.length() + " bytes) ==");
                try (BufferedReader r = new BufferedReader(new java.io.FileReader(toml))) {
                    String l;
                    while ((l = r.readLine()) != null) add(l);
                }
            } else {
                add("files/rottr.toml does NOT exist: START did not write the launcher options");
            }
        } catch (Throwable t) {
            add("toml dump failed: " + t);
        }
        previousExit();
        logcat();
        flush();

        final Thread.UncaughtExceptionHandler old = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler((t, e) -> {
            StringWriter sw = new StringWriter();
            e.printStackTrace(new PrintWriter(sw));
            add("== uncaught java exception in " + t.getName() + " ==\n" + sw);
            flush();
            if (old != null) old.uncaughtException(t, e);
        });
        super.onCreate(savedInstanceState);
        BackHandler.install(this, this::handleBack);
        try {
            android.content.SharedPreferences p = RottrConfig.prefs(this);
            if (p.getBoolean("touch", true)) {
                addContentView(new TouchControls(this),
                        new android.view.ViewGroup.LayoutParams(-1, -1));
            }
            final HudView hud = new HudView(this);
            addContentView(hud, new android.view.ViewGroup.LayoutParams(-2, -2));
            hud.setVisibility(p.getBoolean("hud", false) ? android.view.View.VISIBLE : android.view.View.GONE);
            TouchControls.onHud = () -> hud.setVisibility(
                    hud.getVisibility() == android.view.View.VISIBLE ? android.view.View.GONE
                                                                     : android.view.View.VISIBLE);
            // ReXGlue only: turns on the SDK overlay once; it draws nothing but
            // feeds the guest FPS to the HUD. ShiftGlue counts presented guest
            // frames natively, so no overlay toggle is needed (or wanted).
            if (!getPackageName().endsWith(".sg")) {
                new android.os.Handler(android.os.Looper.getMainLooper()).postDelayed(() -> {
                    SDLActivity.onNativeKeyDown(android.view.KeyEvent.KEYCODE_F3);
                    SDLActivity.onNativeKeyUp(android.view.KeyEvent.KEYCODE_F3);
                }, 8000);
            }
        } catch (Throwable t) {
            add("overlay setup failed: " + t);
            flush();
        }
    }

    @Override
    public void loadLibraries() {
        for (String lib : getLibraries()) {
            try {
                add("loading lib" + lib + ".so");
                flush();
                // System.loadLibrary directly: ShiftGlue's SDL makes
                // SDL.loadLibrary package-private (CI run #2 javac error);
                // the bundled SDL only adds an optional ReLinker path.
                System.loadLibrary(lib);
                add("loaded lib" + lib + ".so");
            } catch (Throwable t) {
                add("LOAD FAILED lib" + lib + ".so: " + t);
                flush();
                throw t;
            }
        }
        flush();
    }
}
