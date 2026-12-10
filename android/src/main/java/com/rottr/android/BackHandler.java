package com.rottr.android;

import android.app.Activity;
import android.os.Build;
import android.window.OnBackInvokedDispatcher;

/**
 * With targetSdk 36 the system no longer calls onBackPressed(); the back gesture goes to a
 * registered OnBackInvokedCallback instead. Without one the activity just closes on a single
 * back. Register the callback so the double-back confirmation works for gesture and button.
 */
final class BackHandler {
    private BackHandler() {}

    static void install(Activity a, Runnable handler) {
        if (Build.VERSION.SDK_INT >= 33) {
            try {
                a.getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                        OnBackInvokedDispatcher.PRIORITY_DEFAULT, handler::run);
            } catch (Throwable ignored) {}
        }
    }
}
