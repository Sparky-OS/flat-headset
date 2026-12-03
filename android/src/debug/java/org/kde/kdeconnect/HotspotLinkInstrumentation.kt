/* SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL */
package org.kde.kdeconnect

import android.app.Activity
import android.app.Instrumentation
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
    private var language = "en-US"

    override fun onCreate(arguments: Bundle?) {
        super.onCreate(arguments)
        mode = arguments?.getString("mode") ?: "start"
        waitSeconds = arguments?.getString("wait")?.toLongOrNull() ?: 120L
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
