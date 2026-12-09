package com.rottr.android;

import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.graphics.Color;
import android.graphics.Typeface;
import android.os.BatteryManager;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.Gravity;
import android.widget.TextView;

import java.io.BufferedReader;
import java.io.FileReader;

/** Real performance HUD: game FPS, CPU, GPU, battery level and temperature. */
final class HudView extends TextView {
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final int cores = Math.max(1, Runtime.getRuntime().availableProcessors());
    private long lastCpuTicks = -1;
    private long lastWall;
    private boolean running;
    private final Runnable tick = new Runnable() {
        @Override
        public void run() {
            if (!running) return;
            update();
            handler.postDelayed(this, 1000);
        }
    };

    HudView(Context c) {
        super(c);
        setTextColor(Color.WHITE);
        setTextSize(12);
        setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        setBackgroundColor(0x99000000);
        setPadding(14, 8, 14, 8);
        setGravity(Gravity.START);
        setShadowLayer(2, 1, 1, Color.BLACK);
        setText("HUD starting...");
    }

    @Override
    protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        running = true;
        handler.post(tick);
    }

    @Override
    protected void onDetachedFromWindow() {
        running = false;
        super.onDetachedFromWindow();
    }

    private static String readLine(String path) {
        try (BufferedReader r = new BufferedReader(new FileReader(path))) {
            return r.readLine();
        } catch (Throwable t) {
            return null;
        }
    }

    private String cpu() {
        try {
            String line = readLine("/proc/self/stat");
            if (line == null) return "n/a";
            // fields after the ")" of the process name: state is the first; utime/stime are 12th/13th after it
            String[] f = line.substring(line.lastIndexOf(')') + 2).split(" ");
            long ticks = Long.parseLong(f[11]) + Long.parseLong(f[12]);
            long now = SystemClock.elapsedRealtime();
            String out = "...";
            if (lastCpuTicks >= 0 && now > lastWall) {
                // clock ticks are 100 Hz on Android
                double cpuSec = (ticks - lastCpuTicks) / 100.0;
                double wallSec = (now - lastWall) / 1000.0;
                out = Math.round(100.0 * cpuSec / wallSec / cores) + "%";
            }
            lastCpuTicks = ticks;
            lastWall = now;
            return out;
        } catch (Throwable t) {
            return "n/a";
        }
    }

    private String gpu() {
        String[] paths = {
            "/sys/class/kgsl/kgsl-3d0/gpu_busy_percentage",
            "/sys/class/kgsl/kgsl-3d0/devfreq/gpu_load",
        };
        for (String p : paths) {
            String v = readLine(p);
            if (v != null) {
                String digits = v.replaceAll("[^0-9]", "");
                if (!digits.isEmpty()) return digits + "%";
            }
        }
        return "n/a";
    }

    private void update() {
        float fps = -1;
        try {
            fps = RottrActivity.guestFps();
        } catch (Throwable ignored) {}
        String bat = "n/a";
        try {
            Intent i = getContext().registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
            if (i != null) {
                int level = i.getIntExtra(BatteryManager.EXTRA_LEVEL, -1);
                int scale = i.getIntExtra(BatteryManager.EXTRA_SCALE, 100);
                int temp = i.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, -1);
                int status = i.getIntExtra(BatteryManager.EXTRA_STATUS, -1);
                boolean chg = status == BatteryManager.BATTERY_STATUS_CHARGING
                        || status == BatteryManager.BATTERY_STATUS_FULL;
                bat = (level * 100 / Math.max(1, scale)) + "%" + (chg ? "+" : "")
                        + " " + String.format(java.util.Locale.US, "%.1f", temp / 10.0) + "C";
            }
        } catch (Throwable ignored) {}
        setText("FPS " + (fps < 0 ? "-" : String.format(java.util.Locale.US, "%.0f", fps))
                + "  CPU " + cpu() + "  GPU " + gpu() + "\nBAT " + bat);
    }
}
