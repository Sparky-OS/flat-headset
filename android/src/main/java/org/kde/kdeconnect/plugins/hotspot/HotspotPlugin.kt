/* SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL */
package org.kde.kdeconnect.plugins.hotspot

import android.Manifest
import android.app.Activity
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.widget.Toast
import android.preference.PreferenceManager
import org.json.JSONArray
import org.json.JSONObject
import org.kde.kdeconnect.NetworkPacket
import org.kde.kdeconnect.plugins.Plugin
import org.kde.kdeconnect.plugins.remotedesktop.headset.HeadsetWifi
import org.kde.kdeconnect_tp.R
import org.kde.kdeconnect.plugins.PluginFactory.LoadablePlugin
import org.kde.kdeconnect.ui.PluginSettingsFragment
import java.lang.ref.WeakReference

/**
 * Asks the paired computer for a link before a stream (row 1016): this phone's Wi-Fi capability and its current
 * link go with the request; the computer keeps the network both are on, or starts its hotspot on a channel this
 * phone named and answers with its name and password, or says that no Wi-Fi both can use exists (the USB cable).
 * The answer comes only over the paired link; this plugin never pairs.
 */
@LoadablePlugin
class HotspotPlugin : Plugin() {
    override val displayName: String get() = context.getString(R.string.hotspot_plugin_name)
    override val description: String get() = context.getString(R.string.hotspot_plugin_description)
    override val supportedPacketTypes: Array<String> = arrayOf(HotspotNegotiation.ANSWER)
    override val outgoingPacketTypes: Array<String> = arrayOf(HotspotNegotiation.REQUEST)
    override val optionalPermissions: Array<String>
        get() = if (Build.VERSION.SDK_INT >= 33) arrayOf(Manifest.permission.NEARBY_WIFI_DEVICES) else arrayOf(Manifest.permission.ACCESS_FINE_LOCATION)

    private val joiner by lazy { HotspotWifiJoiner(context) }

    /** The person's choice of path ("automatic", "shared", "hotspot", "usb") and, on Android 10, the immediate join, set
     * on this plugin's settings page (the app's own preferences, the same for every computer) */
    private val choices get() = PreferenceManager.getDefaultSharedPreferences(context)

    override fun hasSettings(): Boolean = true

    override fun getSettingsFragment(activity: Activity): PluginSettingsFragment =
        PluginSettingsFragment.newInstance(pluginKey, R.xml.hotspotplugin_preferences)

    /** The screen that asked (the headset's start), told each answer with the sentence it shows; none: a toast */
    internal fun interface LinkListener { fun onLink(action: HotspotNegotiation.Action, text: String) }
    @Volatile private var listener: LinkListener? = null
    /** The screen that asked: it opens Android's save dialog for a result (HotspotWifiJoiner.save) */
    @Volatile private var screen: WeakReference<Activity>? = null

    internal fun requestLink(listener: LinkListener?, screen: Activity) {
        this.listener = listener
        this.screen = WeakReference(screen)
        requestLink()
    }

    private fun requestLink() {
        val np = NetworkPacket(HotspotNegotiation.REQUEST)
        np["action"] = "start"
        np["path"] = choices.getString(PATH_PREFERENCE, "automatic") ?: "automatic"
        val capability = HotspotNegotiation.capability(HotspotWifiReader.read(context))
        (capability["channels"] as? List<*>)?.let { np["channels"] = JSONArray(it) }
        (capability["bands"] as? List<*>)?.let { np["bands"] = JSONArray(it) }
        val link = JSONObject()
        HeadsetWifi.read(context)?.let { sample ->
            link.put("sharedNetwork", true)
            link.put("wifi", JSONObject().put("standard", sample.standard).put("frequency", sample.frequency)
                .put("rxMbps", sample.rxMbps).put("txMbps", sample.txMbps).put("rssi", sample.rssi))
        } ?: link.put("sharedNetwork", false)
        np["link"] = link
        device.sendPacket(np)
    }

    /** The end of the casting */
    fun stopLink() {
        listener = null
        screen = null
        joiner.release()
        val np = NetworkPacket(HotspotNegotiation.REQUEST)
        np["action"] = "stop"
        device.sendPacket(np)
    }

    override fun onPacketReceived(np: NetworkPacket): Boolean {
        if (np.type != HotspotNegotiation.ANSWER) return false
        val answer = mutableMapOf<String, Any?>()
        for (key in listOf("state", "path", "ssid", "security", "password", "message")) np.getStringOrNull(key)?.let { answer[key] = it }
        for (key in listOf("address", "interface")) np.getStringOrNull(key)?.let { answer[key] = it }
        np.getIntOrNull("channel")?.let { answer["channel"] = it }
        val action = HotspotNegotiation.onAnswer(answer, Build.VERSION.SDK_INT, choices.getBoolean(JOIN_NOW_PREFERENCE, false))
        val text = when (action) {
            is HotspotNegotiation.Action.Save -> { joiner.save(action.ssid, action.password, screen?.get()); context.getString(R.string.hotspot_saving, action.channel) }
            is HotspotNegotiation.Action.Suggest -> if (HotspotNegotiation.suggestionTaken(joiner.suggest(action.ssid, action.password)))
                context.getString(R.string.hotspot_suggested, action.channel) else context.getString(R.string.hotspot_suggest_refused, action.channel, context.getString(R.string.remote_desktop_start))
            is HotspotNegotiation.Action.JoinNow -> { joiner.joinNow(action.ssid, action.password, {}, {}); context.getString(R.string.hotspot_joining_now, action.channel) }
            is HotspotNegotiation.Action.AddLegacy -> if (joiner.addLegacy(action.ssid, action.password)) context.getString(R.string.hotspot_added, action.channel)
                else context.getString(R.string.hotspot_add_refused, action.channel, context.getString(R.string.remote_desktop_start))
            HotspotNegotiation.Action.StayShared -> context.getString(R.string.hotspot_shared)
            is HotspotNegotiation.Action.Cable -> context.getString(R.string.hotspot_cable, action.computerSays)
            is HotspotNegotiation.Action.CableUp -> context.getString(R.string.hotspot_cable_up)
            is HotspotNegotiation.Action.CableAbsent -> context.getString(R.string.hotspot_cable_absent, action.computerSays)
            is HotspotNegotiation.Action.NoPath -> context.getString(R.string.hotspot_no_path, action.computerSays)
            is HotspotNegotiation.Action.Failed -> context.getString(R.string.hotspot_failed, action.computerSays)
            HotspotNegotiation.Action.Stopped -> context.getString(R.string.hotspot_stopped)
        }
        val screen = listener
        Handler(Looper.getMainLooper()).post {
            if (screen != null) screen.onLink(action, text) else Toast.makeText(context, text, Toast.LENGTH_LONG).show()
        }
        return true
    }

    companion object {
        const val PATH_PREFERENCE = "hotspot_path"
        const val JOIN_NOW_PREFERENCE = "hotspot_join_now"
    }
}
