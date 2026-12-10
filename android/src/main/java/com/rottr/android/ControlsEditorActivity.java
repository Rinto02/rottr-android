package com.rottr.android;

import android.app.Activity;
import android.content.pm.ActivityInfo;
import android.graphics.Color;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.TextView;

/** Drag the on-screen buttons where you want them; size and opacity sliders; saved on the spot. */
public class ControlsEditorActivity extends Activity {
    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        final android.content.SharedPreferences prefs = RottrConfig.prefs(this);

        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(0xFF0B1420);
        final TouchControls controls = new TouchControls(this, true);
        root.addView(controls, new FrameLayout.LayoutParams(-1, -1));

        LinearLayout bar = new LinearLayout(this);
        bar.setOrientation(LinearLayout.HORIZONTAL);
        bar.setGravity(Gravity.CENTER_VERTICAL);
        bar.setBackgroundColor(0xCC000000);
        bar.setPadding(24, 12, 24, 12);

        bar.addView(label("Size"));
        bar.addView(slider(prefs, "ctl_scale", 60, 150, 100, controls));
        bar.addView(label("Opacity"));
        bar.addView(slider(prefs, "ctl_alpha", 20, 100, 100, controls));

        Button reset = new Button(this);
        reset.setText("Reset");
        reset.setOnClickListener(v -> {
            controls.resetLayout();
            recreate();
        });
        bar.addView(reset);
        Button done = new Button(this);
        done.setText("Done");
        done.setOnClickListener(v -> finish());
        bar.addView(done);

        TextView hint = new TextView(this);
        hint.setText("Drag any button to move it");
        hint.setTextColor(Color.WHITE);
        hint.setPadding(24, 0, 24, 0);
        bar.addView(hint, 0);

        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(-1, -2);
        lp.gravity = Gravity.BOTTOM;
        root.addView(bar, lp);
        setContentView(root);
    }

    private TextView label(String t) {
        TextView v = new TextView(this);
        v.setText(t);
        v.setTextColor(Color.WHITE);
        v.setPadding(16, 0, 8, 0);
        return v;
    }

    private SeekBar slider(final android.content.SharedPreferences prefs, final String key,
                           final int min, final int max, int def, final TouchControls controls) {
        SeekBar s = new SeekBar(this);
        s.setMax(max - min);
        s.setProgress(prefs.getInt(key, def) - min);
        s.setLayoutParams(new LinearLayout.LayoutParams(0, -2, 1f));
        s.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar sb, int p, boolean user) {
                if (!user) return;
                prefs.edit().putInt(key, p + min).commit();
                controls.reload();
            }

            @Override
            public void onStartTrackingTouch(SeekBar sb) {}

            @Override
            public void onStopTrackingTouch(SeekBar sb) {}
        });
        return s;
    }
}
