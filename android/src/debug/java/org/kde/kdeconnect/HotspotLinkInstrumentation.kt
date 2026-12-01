/* SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL */
package org.kde.kdeconnect

import android.app.Activity
import android.app.Instrumentation
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.widget.Toast
import org.kde.kdeconnect.plugins.hotspot.HotspotNegotiation
import org.kde.kdeconnect.plugins.hotspot.HotspotPlugin
import org.kde.kdeconnect.plugins.hotspot.HotspotWifiReader
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

/**
 * Row 1016, in a disposable emulator: the hotspot plugin over a real link to a paired computer's kdeconnectd. Mode
 * `start` sends the plugin's own request (what this Android level can say of its Wi-Fi) and acts on the computer's
 * answer as the headset's start does (the network saved the way this level allows); the sentence is shown on screen.
 * Mode `stop` ends the link. The person pairs; this never pairs.
 */
class HotspotLinkInstrumentation : Instrumentation() {
    private var mode = "start"
    private var waitSeconds = 120L

    override fun onCreate(arguments: Bundle?) {
        super.onCreate(arguments)
        mode = arguments?.getString("mode") ?: "start"
        waitSeconds = arguments?.getString("wait")?.toLongOrNull() ?: 120L
        start()
    }

    override fun onStart() {
        val result = Bundle()
        try {
            val plugin = waitForPlugin()
            val report = HotspotWifiReader.read(targetContext)
            val sent = HotspotNegotiation.capability(report)
            if (mode == "stop") {
                plugin.stopLink()
                result.putString("stream", "STOP sent on API ${Build.VERSION.SDK_INT}\n")
                finish(Activity.RESULT_OK, result)
                return
            }
            val answered = CountDownLatch(1)
            var line = ""
            plugin.requestLink { action, text ->
                line = "answer=${action.javaClass.simpleName} sentence=$text"
                Toast.makeText(targetContext, text, Toast.LENGTH_LONG).show()
                answered.countDown()
            }
            check(answered.await(90, TimeUnit.SECONDS)) { "no answer from the computer in 90 s" }
            result.putString("stream", "PASS: API ${Build.VERSION.SDK_INT}; the phone said $sent " +
                "(5 GHz flag ${report.band5}, 2.4 GHz flag ${report.band24}, allowed ${report.allowedFrequencies?.size ?: "none"}); $line\n")
            finish(Activity.RESULT_OK, result)
        } catch (error: Throwable) {
            result.putString("stream", error.stackTraceToString())
            finish(Activity.RESULT_CANCELED, result)
        }
    }

    private fun waitForPlugin(): HotspotPlugin {
        val until = System.currentTimeMillis() + waitSeconds * 1000
        while (System.currentTimeMillis() < until) {
            KdeConnect.getInstance().devices.values.firstOrNull { it.isPaired && it.isReachable }
                ?.getPlugin(HotspotPlugin::class.java)?.let { return it }
            Thread.sleep(1000)
        }
        error("no paired, reachable computer with the hotspot plugin in $waitSeconds s")
    }
}
