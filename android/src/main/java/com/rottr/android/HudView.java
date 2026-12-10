package com.rottr.android;

import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.os.BatteryManager;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.MotionEvent;
import android.view.View;

import java.io.BufferedReader;
import java.io.FileReader;

/**
 * Performance HUD: game FPS, CPU, GPU load and clock, battery level and temperature.
 * Drag it anywhere; the position is remembered.
 */
final class HudView extends View {
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final int cores = Math.max(1, Runtime.getRuntime().availableProcessors());
    private final android.content.SharedPreferences prefs;
    private final float d;
    private final Paint bg = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint edge = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint label = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint value = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint big = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint bar = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF box = new RectF();

    private long lastCpuTicks = -1;
    private long lastWall;
    private boolean running;
    private float fps = -1;
    private int cpuPct = -1;
    private int gpuPct = -1;
    private int gpuMhz = -1;
    private int batPct = -1;
    private float batTemp = Float.NaN;
    private boolean charging;
    private long lastGpuBusy = -1, lastGpuTotal = -1;
    private float downX, downY, startX, startY;
    private boolean positioned;

    private final Runnable tick = new Runnable() {
        @Override
        public void run() {
            if (!running) return;
            update();
            invalidate();
            handler.postDelayed(this, 1000);
        }
    };

    HudView(Context c) {
        super(c);
        prefs = RottrConfig.prefs(c);
        d = c.getResources().getDisplayMetrics().density;
        bg.setColor(0xD0101822);
        edge.setStyle(Paint.Style.STROKE);
        edge.setStrokeWidth(1.5f * d);
        edge.setColor(0x66FFFFFF);
        label.setColor(0xFF8FA3B8);
        label.setTextSize(10 * d);
        label.setTypeface(Typeface.DEFAULT_BOLD);
        value.setColor(0xFFFFFFFF);
        value.setTextSize(13 * d);
        value.setTypeface(Typeface.MONOSPACE);
        value.setFakeBoldText(true);
        big.setTextSize(26 * d);
        big.setTypeface(Typeface.DEFAULT_BOLD);
        bar.setStyle(Paint.Style.FILL);
    }

    @Override
    protected void onMeasure(int w, int h) {
        setMeasuredDimension((int) (232 * d), (int) (92 * d));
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

    @Override
    protected void onLayout(boolean changed, int l, int t, int r, int b) {
        super.onLayout(changed, l, t, r, b);
        if (!positioned && getParent() instanceof View) {
            View p = (View) getParent();
            float fx = prefs.getFloat("hud_x", 0.012f);
            float fy = prefs.getFloat("hud_y", 0.03f);
            setX(Math.max(0, Math.min(p.getWidth() - getWidth(), fx * p.getWidth())));
            setY(Math.max(0, Math.min(p.getHeight() - getHeight(), fy * p.getHeight())));
            positioned = p.getWidth() > 0;
        }
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        View p = getParent() instanceof View ? (View) getParent() : null;
        if (p == null) return false;
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                downX = e.getRawX();
                downY = e.getRawY();
                startX = getX();
                startY = getY();
                return true;
            case MotionEvent.ACTION_MOVE:
                setX(Math.max(0, Math.min(p.getWidth() - getWidth(), startX + e.getRawX() - downX)));
                setY(Math.max(0, Math.min(p.getHeight() - getHeight(), startY + e.getRawY() - downY)));
                return true;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                if (p.getWidth() > 0 && p.getHeight() > 0) {
                    prefs.edit().putFloat("hud_x", getX() / p.getWidth())
                            .putFloat("hud_y", getY() / p.getHeight()).apply();
                }
                return true;
            default:
                return true;
        }
    }

    // ---- sampling ----

    private static String readLine(String path) {
        try (BufferedReader r = new BufferedReader(new FileReader(path))) {
            return r.readLine();
        } catch (Throwable t) {
            return null;
        }
    }

    private static long num(String s) {
        if (s == null) return -1;
        String digits = s.trim().split("[^0-9]")[0];
        try {
            return digits.isEmpty() ? -1 : Long.parseLong(digits);
        } catch (Throwable t) {
            return -1;
        }
    }

    private int cpu() {
        try {
            String line = readLine("/proc/self/stat");
            if (line == null) return -1;
            String[] f = line.substring(line.lastIndexOf(')') + 2).split(" ");
            long ticks = Long.parseLong(f[11]) + Long.parseLong(f[12]);
            long now = SystemClock.elapsedRealtime();
            int out = -1;
            if (lastCpuTicks >= 0 && now > lastWall) {
                double cpuSec = (ticks - lastCpuTicks) / 100.0;
                double wallSec = (now - lastWall) / 1000.0;
                out = (int) Math.min(100, Math.round(100.0 * cpuSec / wallSec / cores));
            }
            lastCpuTicks = ticks;
            lastWall = now;
            return out;
        } catch (Throwable t) {
            return -1;
        }
    }

    /** Adreno load/clock from the kgsl and devfreq nodes; each path is tried, the first that reads wins. */
    private void gpu() {
        gpuPct = -1;
        gpuMhz = -1;
        String[] loadFiles = {
            "/sys/class/kgsl/kgsl-3d0/gpu_busy_percentage",
            "/sys/class/kgsl/kgsl-3d0/devfreq/gpu_load",
            "/sys/kernel/gpu/gpu_busy",
            "/sys/class/devfreq/3d00000.qcom,kgsl-3d0/gpu_load",
        };
        for (String p : loadFiles) {
            long v = num(readLine(p));
            if (v >= 0 && v <= 100) {
                gpuPct = (int) v;
                break;
            }
        }
        if (gpuPct < 0) {
            // "gpubusy" holds two counters: busy time and total time since the last read.
            String gb = readLine("/sys/class/kgsl/kgsl-3d0/gpubusy");
            if (gb != null) {
                String[] t = gb.trim().split("\\s+");
                if (t.length >= 2) {
                    long busy = num(t[0]);
                    long total = num(t[1]);
                    if (total > 0) gpuPct = (int) Math.min(100, busy * 100 / total);
                }
            }
        }
        String[] clkFiles = {
            "/sys/class/kgsl/kgsl-3d0/gpuclk",
            "/sys/class/kgsl/kgsl-3d0/devfreq/cur_freq",
            "/sys/class/devfreq/3d00000.qcom,kgsl-3d0/cur_freq",
            "/sys/kernel/gpu/gpu_clock",
        };
        for (String p : clkFiles) {
            long v = num(readLine(p));
            if (v > 0) {
                gpuMhz = (int) (v > 100000 ? v / 1000000 : v);
                break;
            }
        }
    }

    private void update() {
        try {
            fps = RottrActivity.guestFps();
        } catch (Throwable ignored) {
            fps = -1;
        }
        cpuPct = cpu();
        gpu();
        try {
            Intent i = getContext().registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
            if (i != null) {
                int level = i.getIntExtra(BatteryManager.EXTRA_LEVEL, -1);
                int scale = i.getIntExtra(BatteryManager.EXTRA_SCALE, 100);
                int temp = i.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, Integer.MIN_VALUE);
                int status = i.getIntExtra(BatteryManager.EXTRA_STATUS, -1);
                batPct = level < 0 ? -1 : level * 100 / Math.max(1, scale);
                batTemp = temp == Integer.MIN_VALUE ? Float.NaN : temp / 10f;
                charging = status == BatteryManager.BATTERY_STATUS_CHARGING
                        || status == BatteryManager.BATTERY_STATUS_FULL;
            }
        } catch (Throwable ignored) {}
    }

    // ---- drawing ----

    private static int loadColor(int pct) {
        return pct < 60 ? 0xFF4CD964 : pct < 85 ? 0xFFFFB300 : 0xFFFF5252;
    }

    private void meter(Canvas c, String name, int pct, String extra, float x, float y, float w) {
        c.drawText(name, x, y, label);
        String v = pct < 0 ? (extra != null ? extra : "n/a") : pct + "%" + (extra != null ? " " + extra : "");
        float vw = value.measureText(v);
        c.drawText(v, x + w - vw, y, value);
        float by = y + 5 * d;
        bar.setColor(0x33FFFFFF);
        c.drawRoundRect(x, by, x + w, by + 4 * d, 2 * d, 2 * d, bar);
        if (pct >= 0) {
            bar.setColor(loadColor(pct));
            c.drawRoundRect(x, by, x + w * pct / 100f, by + 4 * d, 2 * d, 2 * d, bar);
        }
    }

    @Override
    protected void onDraw(Canvas c) {
        float w = getWidth(), h = getHeight();
        box.set(1.5f * d, 1.5f * d, w - 1.5f * d, h - 1.5f * d);
        c.drawRoundRect(box, 12 * d, 12 * d, bg);
        c.drawRoundRect(box, 12 * d, 12 * d, edge);

        // FPS, colour coded
        big.setColor(fps < 0 ? 0xFFFFFFFF : fps >= 25 ? 0xFF4CD964 : fps >= 15 ? 0xFFFFB300 : 0xFFFF5252);
        String f = fps < 0 ? "--" : String.valueOf(Math.round(fps));
        c.drawText(f, 14 * d, 40 * d, big);
        c.drawText("FPS", 14 * d, 56 * d, label);

        float x = 76 * d, bw = w - x - 14 * d;
        meter(c, "CPU", cpuPct, null, x, 22 * d, bw);
        meter(c, "GPU", gpuPct, gpuMhz > 0 ? gpuMhz + "MHz" : null, x, 48 * d, bw);

        String bat = (batPct < 0 ? "--" : batPct + "%") + (charging ? "+" : "")
                + "  " + (Float.isNaN(batTemp) ? "--" : String.format(java.util.Locale.US, "%.1f", batTemp))
                + "°C";
        c.drawText("BAT", 14 * d, 80 * d, label);
        float bwid = value.measureText(bat);
        c.drawText(bat, w - 14 * d - bwid, 80 * d, value);
    }
}
