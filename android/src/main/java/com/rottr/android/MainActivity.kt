package com.rottr.android

import android.app.Activity
import android.os.Bundle
import android.util.Log
import android.widget.ScrollView
import android.widget.TextView
import java.io.File

/**
 * Shell for the recompiled runtime.
 *
 * The APK contains no game data. Put a decrypted default.xex in the app's files
 * directory (or pass its absolute path as the String extra "xex") and this
 * activity hands it to the native loader. Everything the native side prints is
 * logged under the "rottr" tag and repeated on screen.
 *
 * What works today: the XEX is parsed and mapped into guest memory. What does
 * not: the guest is never executed, because the 360 kernel, D3D9 and the
 * recompiled code are not implemented yet (see docs/TODO.md).
 */
class MainActivity : Activity() {
    companion object { const val TAG = "rottr" }

    private lateinit var output: TextView

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        output = TextView(this).apply {
            textSize = 12f
            setPadding(32, 32, 32, 32)
        }
        setContentView(ScrollView(this).apply { addView(output) })
        Thread { startSession() }.start()
    }

    private fun log(line: String) {
        Log.i(TAG, line)
        runOnUiThread { output.append("$line\n") }
    }

    private fun startSession() {
        log("Rise of the Tomb Raider - Android recompiler shell")
        try {
            log("native: ${NativeBridge.nativeVersion()}")
        } catch (t: Throwable) {
            log("librottr_android.so failed to load: $t")
            return
        }

        val path = intent?.getStringExtra("xex")
            ?: File(filesDir, "default.xex").absolutePath
        val file = File(path)
        if (!file.isFile) {
            log("no game file at $path")
            log("push one with: adb push decrypted_default.xex $path")
            log("status: no game data, nothing to load")
            return
        }
        log("opening $path (${file.length()} bytes)")
        val handle = try {
            NativeBridge.nativeCreateSession(path)
        } catch (t: Throwable) {
            log("nativeCreateSession failed: $t")
            return
        }
        if (handle == 0L) {
            log("nativeCreateSession returned 0")
            return
        }
        val rc = try {
            NativeBridge.nativeRunSession(handle)
        } catch (t: Throwable) {
            log("nativeRunSession failed: $t")
            -1
        } finally {
            NativeBridge.nativeDestroySession(handle)
        }
        log("nativeRunSession returned $rc (0 = XEX loaded and mapped, 2 = load failed)")
        log("the guest is not executed yet: no kernel, no D3D9, no recompiled code")
    }
}
