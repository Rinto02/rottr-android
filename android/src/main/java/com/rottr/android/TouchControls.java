package com.rottr.android;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.util.SparseIntArray;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;

import org.libsdl.app.SDLActivity;

import java.util.HashMap;
import java.util.Map;

/**
 * On-screen gamepad. It injects keyboard keys into SDL; the generated config
 * turns on hid.mnk_mode, so ReXGlue maps those keys to Xbox 360 pad inputs using
 * its default key binds (WASD = left stick, arrows = right stick, Space = A,
 * Backspace = B, L = X, P = Y, Q/E = triggers, 1/3 = shoulders, Enter = Start,
 * Tab = Back, F3 = debug overlay). Sticks are digital (8 directions).
 */
final class TouchControls extends View {
    static Runnable onHud;
    private static final int NONE = -1;
    private static final int STICK = 100;
    private static final int LOOK = 101;

    private static final class Btn {
        final String label;
        final int key;
        final RectF r = new RectF();
        final boolean round;
        boolean down;
        float cx, cy;  // centre in pixels
        float bw, bh;  // unscaled size in pixels

        Btn(String label, int key, boolean round) {
            this.label = label;
            this.key = key;
            this.round = round;
        }
    }

    private final Btn[] btns = {
        new Btn("A", KeyEvent.KEYCODE_SPACE, true),
        new Btn("B", KeyEvent.KEYCODE_DEL, true),
        new Btn("X", KeyEvent.KEYCODE_L, true),
        new Btn("Y", KeyEvent.KEYCODE_P, true),
        new Btn("LT", KeyEvent.KEYCODE_Q, false),
        new Btn("LB", KeyEvent.KEYCODE_1, false),
        new Btn("RT", KeyEvent.KEYCODE_E, false),
        new Btn("RB", KeyEvent.KEYCODE_3, false),
        new Btn("START", KeyEvent.KEYCODE_ENTER, false),
        new Btn("BACK", KeyEvent.KEYCODE_TAB, false),
        new Btn("HUD", KeyEvent.KEYCODE_F3, false),
        new Btn("L3", KeyEvent.KEYCODE_F, true),
        new Btn("R3", KeyEvent.KEYCODE_K, true),
    };

    private final boolean edit;
    private final android.content.SharedPreferences prefs;
    private float scale = 1f;
    private float alpha = 1f;
    private int dragging = NONE;
    private int lastW, lastH;

    private final int[] stickKeys = {
        KeyEvent.KEYCODE_W, KeyEvent.KEYCODE_A, KeyEvent.KEYCODE_S, KeyEvent.KEYCODE_D};
    private final int[] lookKeys = {
        KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_DPAD_LEFT,
        KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_DPAD_RIGHT};
    private final boolean[] stickHeld = new boolean[4];
    private final boolean[] lookHeld = new boolean[4];
    private final Map<Integer, Integer> refs = new HashMap<>();
    private final SparseIntArray roles = new SparseIntArray();

    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint line = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);

    private float stickBaseX, stickBaseY, stickX, stickY;
    private float lookBaseX, lookBaseY, lookX, lookY;
    private boolean stickActive, lookActive;
    private final float dead;
    private float stickRadius;

    TouchControls(Context c) {
        this(c, false);
    }

    TouchControls(Context c, boolean edit) {
        super(c);
        this.edit = edit;
        this.prefs = RottrConfig.prefs(c);
        scale = prefs.getInt("ctl_scale", 100) / 100f;
        alpha = prefs.getInt("ctl_alpha", 100) / 100f;
        float d = c.getResources().getDisplayMetrics().density;
        dead = 14 * d;
        stickRadius = 56 * d;
        line.setStyle(Paint.Style.STROKE);
        line.setStrokeWidth(2 * d);
        text.setTextAlign(Paint.Align.CENTER);
        text.setColor(0xFFFFFFFF);
        text.setFakeBoldText(true);
        setBackgroundColor(0x00000000);
    }

    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) {
        lastW = w;
        lastH = h;
        layoutButtons();
    }

    /** Re-reads size/opacity and positions every button (defaults unless the user moved it). */
    void reload() {
        scale = prefs.getInt("ctl_scale", 100) / 100f;
        alpha = prefs.getInt("ctl_alpha", 100) / 100f;
        layoutButtons();
        invalidate();
    }

    /** Forget saved positions, size and opacity. */
    void resetLayout() {
        android.content.SharedPreferences.Editor ed = prefs.edit();
        for (Btn b : btns) ed.remove("ctl_" + b.label + "_x").remove("ctl_" + b.label + "_y");
        ed.putInt("ctl_scale", 100).putInt("ctl_alpha", 100).commit();
        reload();
    }

    private void put(Btn b, float cx, float cy, float bw, float bh) {
        b.bw = bw;
        b.bh = bh;
        b.cx = cx;
        b.cy = cy;
    }

    private void layoutButtons() {
        int w = lastW, h = lastH;
        if (w == 0 || h == 0) return;
        float u = h;
        float rr = u * 0.075f;
        float d = u * 0.125f;
        float cx = w - u * 0.30f;
        float cy = u * 0.66f;
        put(btns[0], cx, cy + d, rr * 2, rr * 2);
        put(btns[1], cx + d, cy, rr * 2, rr * 2);
        put(btns[2], cx - d, cy, rr * 2, rr * 2);
        put(btns[3], cx, cy - d, rr * 2, rr * 2);
        float sw = w * 0.11f;
        float sh = u * 0.10f;
        float m = w * 0.03f;
        put(btns[4], m + sw / 2, u * 0.06f + sh / 2, sw, sh);
        put(btns[5], m + sw / 2, u * 0.19f + sh / 2, sw, sh);
        put(btns[6], w - m - sw / 2, u * 0.06f + sh / 2, sw, sh);
        put(btns[7], w - m - sw / 2, u * 0.19f + sh / 2, sw, sh);
        float cw = w * 0.08f;
        put(btns[9], w * 0.5f - cw * 1.1f, u * 0.04f + sh * 0.45f, cw, sh * 0.9f);
        put(btns[10], w * 0.5f, u * 0.04f + sh * 0.45f, cw, sh * 0.9f);
        put(btns[8], w * 0.5f + cw * 1.1f, u * 0.04f + sh * 0.45f, cw, sh * 0.9f);
        // L3 / R3 sit under the shoulder buttons.
        put(btns[11], m + sw / 2, u * 0.34f, rr * 1.6f, rr * 1.6f);
        put(btns[12], w - m - sw / 2, u * 0.34f, rr * 1.6f, rr * 1.6f);
        for (Btn b : btns) {
            float px = prefs.getFloat("ctl_" + b.label + "_x", -1f);
            float py = prefs.getFloat("ctl_" + b.label + "_y", -1f);
            if (px >= 0 && py >= 0) {
                b.cx = px * w;
                b.cy = py * h;
            }
            float hw = b.bw * scale / 2, hh = b.bh * scale / 2;
            b.r.set(b.cx - hw, b.cy - hh, b.cx + hw, b.cy + hh);
        }
        stickRadius = 56 * getResources().getDisplayMetrics().density * scale;
    }

    private static void circle(Btn b, float cx, float cy, float r) {
        b.r.set(cx - r, cy - r, cx + r, cy + r);
    }

    private void setKey(int key, boolean down) {
        if (key == KeyEvent.KEYCODE_F3) {
            if (down && onHud != null) onHud.run();
            return;
        }
        Integer n = refs.get(key);
        int c = n == null ? 0 : n;
        if (down) {
            if (c == 0) SDLActivity.onNativeKeyDown(key);
            refs.put(key, c + 1);
        } else if (c > 0) {
            if (c == 1) SDLActivity.onNativeKeyUp(key);
            refs.put(key, c - 1);
        }
    }

    private void setHeld(int[] keys, boolean[] held, int i, boolean want) {
        if (held[i] != want) {
            held[i] = want;
            setKey(keys[i], want);
        }
    }

    private void applyDir(int[] keys, boolean[] held, float dx, float dy) {
        setHeld(keys, held, 0, dy < -dead);
        setHeld(keys, held, 1, dx < -dead);
        setHeld(keys, held, 2, dy > dead);
        setHeld(keys, held, 3, dx > dead);
    }

    private int hit(float x, float y) {
        for (int i = 0; i < btns.length; i++) {
            RectF r = btns[i].r;
            float p = 8 * getResources().getDisplayMetrics().density;
            if (x >= r.left - p && x <= r.right + p && y >= r.top - p && y <= r.bottom + p) return i;
        }
        return NONE;
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        if (edit) return editTouch(e);
        int a = e.getActionMasked();
        int idx = e.getActionIndex();
        switch (a) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                int id = e.getPointerId(idx);
                float x = e.getX(idx), y = e.getY(idx);
                int role = hit(x, y);
                if (role == NONE) {
                    if (x < getWidth() * 0.5f) {
                        role = STICK;
                        stickActive = true;
                        stickBaseX = stickX = x;
                        stickBaseY = stickY = y;
                    } else {
                        role = LOOK;
                        lookActive = true;
                        lookBaseX = lookX = x;
                        lookBaseY = lookY = y;
                    }
                } else {
                    btns[role].down = true;
                    setKey(btns[role].key, true);
                }
                roles.put(id, role);
                break;
            }
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < e.getPointerCount(); i++) {
                    int role = roles.get(e.getPointerId(i), NONE);
                    float x = e.getX(i), y = e.getY(i);
                    if (role == STICK) {
                        float dx = x - stickBaseX, dy = y - stickBaseY;
                        float len = (float) Math.hypot(dx, dy);
                        if (len > stickRadius) {
                            dx *= stickRadius / len;
                            dy *= stickRadius / len;
                        }
                        stickX = stickBaseX + dx;
                        stickY = stickBaseY + dy;
                        applyDir(stickKeys, stickHeld, x - stickBaseX, y - stickBaseY);
                    } else if (role == LOOK) {
                        lookX = x;
                        lookY = y;
                        applyDir(lookKeys, lookHeld, x - lookBaseX, y - lookBaseY);
                    }
                }
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
            case MotionEvent.ACTION_CANCEL: {
                if (a == MotionEvent.ACTION_CANCEL) {
                    releaseAll();
                    break;
                }
                int id = e.getPointerId(idx);
                release(roles.get(id, NONE));
                roles.delete(id);
                break;
            }
            default:
                break;
        }
        invalidate();
        return true;
    }

    private boolean editTouch(MotionEvent e) {
        float x = e.getX(), y = e.getY();
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                dragging = hit(x, y);
                break;
            case MotionEvent.ACTION_MOVE:
                if (dragging != NONE) {
                    Btn b = btns[dragging];
                    b.cx = Math.max(0, Math.min(getWidth(), x));
                    b.cy = Math.max(0, Math.min(getHeight(), y));
                    float hw = b.bw * scale / 2, hh = b.bh * scale / 2;
                    b.r.set(b.cx - hw, b.cy - hh, b.cx + hw, b.cy + hh);
                }
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                if (dragging != NONE && getWidth() > 0 && getHeight() > 0) {
                    Btn b = btns[dragging];
                    prefs.edit().putFloat("ctl_" + b.label + "_x", b.cx / getWidth())
                            .putFloat("ctl_" + b.label + "_y", b.cy / getHeight()).commit();
                }
                dragging = NONE;
                break;
            default:
                break;
        }
        invalidate();
        return true;
    }

    private void release(int role) {
        if (role == STICK) {
            stickActive = false;
            for (int i = 0; i < 4; i++) setHeld(stickKeys, stickHeld, i, false);
        } else if (role == LOOK) {
            lookActive = false;
            for (int i = 0; i < 4; i++) setHeld(lookKeys, lookHeld, i, false);
        } else if (role >= 0 && role < btns.length) {
            btns[role].down = false;
            setKey(btns[role].key, false);
        }
    }

    private void releaseAll() {
        for (int i = 0; i < roles.size(); i++) release(roles.valueAt(i));
        roles.clear();
    }

    @Override
    protected void onDetachedFromWindow() {
        releaseAll();
        super.onDetachedFromWindow();
    }

    @Override
    protected void onDraw(Canvas c) {
        float h = getHeight();
        int layer = c.saveLayerAlpha(0, 0, getWidth(), getHeight(), (int) (alpha * 255));
        // Stick (left) and look pad (right): hints when idle, live when touched.
        if (edit) { stickActive = false; lookActive = false; }
        float sx = stickActive ? stickBaseX : h * 0.30f;
        float sy = stickActive ? stickBaseY : h * 0.68f;
        ring(c, sx, sy, stickRadius, stickActive ? 0x44FFFFFF : 0x22FFFFFF);
        if (stickActive) knob(c, stickX, stickY);
        else knob(c, sx, sy);
        if (lookActive) {
            ring(c, lookBaseX, lookBaseY, stickRadius, 0x44FFFFFF);
            knob(c, lookX, lookY);
        }
        for (Btn b : btns) {
            fill.setColor(b.down ? 0x88FFFFFF : 0x33000000);
            line.setColor(b.down ? 0xFFFFFFFF : 0x88FFFFFF);
            if (b.round) {
                c.drawOval(b.r, fill);
                c.drawOval(b.r, line);
            } else {
                float rad = b.r.height() * 0.3f;
                c.drawRoundRect(b.r, rad, rad, fill);
                c.drawRoundRect(b.r, rad, rad, line);
            }
            text.setTextSize((b.round ? h * 0.05f : h * 0.034f) * scale * (b.bw < h * 0.13f ? 0.8f : 1f));
            float ty = b.r.centerY() - (text.descent() + text.ascent()) / 2f;
            c.drawText(b.label, b.r.centerX(), ty, text);
            if (edit && dragging >= 0 && btns[dragging] == b) {
                line.setColor(0xFFFFD54F);
                c.drawRect(b.r, line);
            }
        }
        c.restoreToCount(layer);
    }

    private void ring(Canvas c, float x, float y, float r, int color) {
        fill.setColor(0x14FFFFFF);
        c.drawCircle(x, y, r, fill);
        line.setColor(color);
        c.drawCircle(x, y, r, line);
    }

    private void knob(Canvas c, float x, float y) {
        fill.setColor(0x66FFFFFF);
        c.drawCircle(x, y, stickRadius * 0.42f, fill);
    }
}
