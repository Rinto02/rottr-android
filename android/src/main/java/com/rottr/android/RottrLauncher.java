package com.rottr.android;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;

/**
 * Launcher: asks for "All files access" (needed to read /storage/emulated/0/ROTTR
 * and write rottr_log.txt), then starts the game activity. The settings page is
 * shown once per start; if the user returns without granting, the game still starts.
 */
public class RottrLauncher extends Activity {
    private boolean asked;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        asked = b != null && b.getBoolean("asked");
    }

    @Override
    protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        out.putBoolean("asked", asked);
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (Build.VERSION.SDK_INT >= 30 && !Environment.isExternalStorageManager() && !asked) {
            asked = true;
            try {
                startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        Uri.parse("package:" + getPackageName())));
                return;
            } catch (Throwable t) {
                try {
                    startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
                    return;
                } catch (Throwable ignored) {}
            }
        }
        startActivity(new Intent(this, RottrActivity.class));
        finish();
    }
}
