/* SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL */
package org.kde.kdeconnect

import android.app.Activity
import android.app.Instrumentation
import android.content.Intent
import android.content.res.Configuration
import android.os.Build
import android.os.Bundle
import android.os.LocaleList
import android.os.Handler
import android.os.Looper
import android.widget.Toast
import org.kde.kdeconnect.plugins.hotspot.HotspotNegotiation
import org.kde.kdeconnect.plugins.hotspot.HotspotPlugin
import org.kde.kdeconnect.plugins.hotspot.HotspotWifiReader
import org.kde.kdeconnect.ui.MainActivity
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

/**
 * Row 1016, in a disposable emulator: the hotspot plugin over a real link to a paired computer's kdeconnectd. Mode
 * `start` sends the plugin's own request (what this Android level can say of its Wi-Fi) and acts on the computer's
 * answer as the headset's start does (the network saved the way this level allows); the sentence is shown on screen.
 * Mode `stop` ends the link. Mode `locale` (`-e locale pt-BR`) sets the phone's language as a person does in Android's
 * Settings, so the plugin's sentences and the system's own screens can be seen in each of the ten languages. The person
 * pairs; this never pairs.
 */
class HotspotLinkInstrumentation : Instrumentation() {
    private var mode = "start"
    private var waitSeconds = 120L
    private var holdSeconds = 6L
    private var language = "en-US"

    override fun onCreate(arguments: Bundle?) {
        super.onCreate(arguments)
        mode = arguments?.getString("mode") ?: "start"
        waitSeconds = arguments?.getString("wait")?.toLongOrNull() ?: 120L
        holdSeconds = arguments?.getString("hold")?.toLongOrNull() ?: 6L
        language = arguments?.getString("locale") ?: "en-US"
        start()
    }

    override fun onStart() {
        val result = Bundle()
        try {
            if (mode == "locale") {
                result.putString("stream", "LOCALE ${setPhoneLanguage(language)} on API ${Build.VERSION.SDK_INT}\n")
                finish(Activity.RESULT_OK, result)
                return
            }
            val screen = openApp()
            val plugin = waitForPlugin()
            val report = HotspotWifiReader.read(targetContext)
            val sent = HotspotNegotiation.capability(report)
            if (mode == "stop") {
                plugin.stopLink()
                // the packet leaves on the link's own thread: Android stops the app as soon as this ends
                Thread.sleep(holdSeconds * 1000)
                result.putString("stream", "STOP sent on API ${Build.VERSION.SDK_INT}\n")
                finish(Activity.RESULT_OK, result)
                return
            }
            val answered = CountDownLatch(1)
            var line = ""
            plugin.requestLink({ action, text ->
                line = "answer=${action.javaClass.simpleName} sentence=$text"
                Handler(Looper.getMainLooper()).post {
                    Toast.makeText(targetContext, text, Toast.LENGTH_LONG).show()
                    android.util.Log.i("HotspotLinkInstr", "ANSWERED")
                }
                answered.countDown()
            }, screen)
            check(answered.await(90, TimeUnit.SECONDS)) { "no answer from the computer in 90 s" }
            // the sentence stays on screen while the test captures it: Android stops the app when this ends
            Thread.sleep(holdSeconds * 1000)
            result.putString("stream", "PASS: API ${Build.VERSION.SDK_INT}; the phone said $sent " +
                "(5 GHz flag ${report.band5}, 2.4 GHz flag ${report.band24}, allowed ${report.allowedFrequencies?.size ?: "none"}, " +
                "connected at ${report.connectedFrequency ?: "none"} MHz, ${report.heardFrequencies.size} networks heard); $line\n")
            finish(Activity.RESULT_OK, result)
        } catch (error: Throwable) {
            result.putString("stream", error.stackTraceToString())
            finish(Activity.RESULT_CANCELED, result)
        }
    }

    /**
     * What Android's Settings does when a person picks a language (com.android.internal.app.LocalePicker.updateLocales,
     * frameworks/base): a configuration with the new locale list, marked as the person's own, given to the activity
     * manager. A disposable emulator lets this debug test do it: CHANGE_CONFIGURATION is a development permission granted
     * with `pm grant`, and the hidden-API checks are switched off with `settings put global hidden_api_policy 1`. Returns
     * the first locale the system then reports.
     */
    private fun setPhoneLanguage(tag: String): String {
        val config = Configuration()
        config.setLocales(LocaleList.forLanguageTags(tag))
        Configuration::class.java.getField("userSetLocale").setBoolean(config, true)
        val manager = Class.forName("android.app.ActivityManager").getMethod("getService").invoke(null)
        val face = Class.forName("android.app.IActivityManager")
        if (Build.VERSION.SDK_INT >= 31) {
            face.getMethod("updatePersistentConfigurationWithAttribution", Configuration::class.java, String::class.java, String::class.java)
                .invoke(manager, config, targetContext.opPackageName, null)
        } else {
            face.getMethod("updatePersistentConfiguration", Configuration::class.java).invoke(manager, config)
        }
        val until = System.currentTimeMillis() + 10_000
        var now = ""
        while (System.currentTimeMillis() < until) {
            now = android.content.res.Resources.getSystem().configuration.locales[0].toLanguageTag()
            if (now.equals(tag, ignoreCase = true)) break
            Thread.sleep(250)
        }
        return now
    }

    /**
     * `am instrument` starts the app's process afresh, and this thread runs while the main thread is still creating the
     * application (Instrumentation.onCreate comes first), which starts no link by itself: so wait for the application,
     * then open the app's main screen as a person does, which starts the link service. That screen is the one that
     * asks, as the headset's page is for a person: it opens Android's save dialog.
     */
    private fun openApp(): Activity {
        val until = System.currentTimeMillis() + 30_000
        while (runCatching { KdeConnect.getInstance() }.isFailure) {
            check(System.currentTimeMillis() < until) { "the application was not created in 30 s" }
            Thread.sleep(200)
        }
        // as the launcher opens it (MAIN, LAUNCHER): a task started with a bare component has the same intent as the
        // pairing notification's ACCEPT, which Android then only brings forward, dropping the person's answer
        return startActivitySync(Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER)
            .setClass(targetContext, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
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
