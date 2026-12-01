/* SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL */
package org.kde.kdeconnect.plugins.hotspot

import android.Manifest
import android.annotation.SuppressLint
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.net.wifi.WifiAvailableChannel
import android.net.wifi.WifiManager
import android.net.wifi.WifiNetworkSpecifier
import android.net.wifi.WifiNetworkSuggestion
import android.os.Build
import android.provider.Settings
import android.util.Log

/** Reads what this phone's Wi-Fi can use, as the platform allows on this Android version (see HotspotNegotiation). */
internal object HotspotWifiReader {
    private const val TAG = "Hotspot"
    private const val WIFI_BAND_UNSPECIFIED = 0 // WifiScanner.WIFI_BAND_UNSPECIFIED: every band the radio has

    @SuppressLint("MissingPermission") // each read checks its permission first
    fun read(context: Context): PhoneWifiReport {
        val wifi = context.applicationContext.getSystemService(Context.WIFI_SERVICE) as? WifiManager
            ?: return PhoneWifiReport(Build.VERSION.SDK_INT)
        val granted = { permission: String -> context.checkSelfPermission(permission) == PackageManager.PERMISSION_GRANTED }
        var allowed: List<Int>? = null
        if (Build.VERSION.SDK_INT >= 34 && granted(Manifest.permission.NEARBY_WIFI_DEVICES)) {
            allowed = try {
                wifi.getAllowedChannels(WIFI_BAND_UNSPECIFIED, WifiAvailableChannel.OP_MODE_STA).map { it.frequencyMhz }
            } catch (error: RuntimeException) {
                Log.w(TAG, "getAllowedChannels unavailable: ${error.javaClass.simpleName}")
                null
            }
        }
        val heard = if (granted(Manifest.permission.ACCESS_FINE_LOCATION)) {
            try { wifi.scanResults.map { it.frequency } } catch (error: SecurityException) { emptyList() }
        } else emptyList()
        return PhoneWifiReport(
            sdk = Build.VERSION.SDK_INT,
            allowedFrequencies = allowed,
            band5 = wifi.is5GHzBandSupported,
            band24 = if (Build.VERSION.SDK_INT >= 31) wifi.is24GHzBandSupported else null,
            heardFrequencies = heard,
        )
    }
}

/** Saves, suggests or joins the computer's hotspot, as the answer says (Android's own ways, nothing typed by the person) */
internal class HotspotWifiJoiner(private val context: Context) {
    private var request: ConnectivityManager.NetworkCallback? = null

    private fun suggestion(ssid: String, password: String?): WifiNetworkSuggestion =
        WifiNetworkSuggestion.Builder().setSsid(ssid).apply { if (password != null) setWpa2Passphrase(password) }.build()

    /** Android 11 and later: Settings.ACTION_WIFI_ADD_NETWORKS; the person approves once, the platform saves and joins */
    fun save(ssid: String, password: String?) {
        if (Build.VERSION.SDK_INT < 30) return
        val intent = Intent(Settings.ACTION_WIFI_ADD_NETWORKS)
            .putParcelableArrayListExtra(Settings.EXTRA_WIFI_NETWORK_LIST, arrayListOf(suggestion(ssid, password)))
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        context.startActivity(intent)
    }

    /** Android 10, the default: one suggestion (Android asks the person once); the platform decides when it joins */
    @SuppressLint("MissingPermission")
    fun suggest(ssid: String, password: String?): Int {
        val wifi = context.applicationContext.getSystemService(Context.WIFI_SERVICE) as WifiManager
        return wifi.addNetworkSuggestions(listOf(suggestion(ssid, password)))
    }

    /** Android 10, the person's option: joins at once through WifiNetworkSpecifier; the phone has no internet on it */
    fun joinNow(ssid: String, password: String?, joined: (Network) -> Unit, failed: () -> Unit) {
        val specifier = WifiNetworkSpecifier.Builder().setSsid(ssid).apply { if (password != null) setWpa2Passphrase(password) }.build()
        val req = NetworkRequest.Builder()
            .addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
            .removeCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
            .setNetworkSpecifier(specifier)
            .build()
        val callback = object : ConnectivityManager.NetworkCallback() {
            override fun onAvailable(network: Network) = joined(network)
            override fun onUnavailable() = failed()
        }
        request = callback
        (context.getSystemService(Context.CONNECTIVITY_SERVICE) as ConnectivityManager).requestNetwork(req, callback)
    }

    /** Android 7 to 9: the network added and enabled through WifiManager, the platform's own way on those levels (the
     * suggestion and the specifier came with Android 10); the platform joins it */
    @Suppress("DEPRECATION")
    @SuppressLint("MissingPermission")
    fun addLegacy(ssid: String, password: String?): Boolean {
        val wifi = context.applicationContext.getSystemService(Context.WIFI_SERVICE) as WifiManager
        val config = android.net.wifi.WifiConfiguration().apply {
            SSID = "\"" + ssid + "\""
            if (password != null) preSharedKey = "\"" + password + "\"" else allowedKeyManagement.set(android.net.wifi.WifiConfiguration.KeyMgmt.NONE)
        }
        val id = wifi.addNetwork(config)
        return id != -1 && wifi.enableNetwork(id, true)
    }

    /** The end of the casting: an immediate join is released; a saved or suggested network stays, and the phone goes
     * back to its own network by itself once the hotspot is off (Daniel, 2026-11-29: "achivable by simply disabling
     * the hotspot") */
    fun release() {
        request?.let { (context.getSystemService(Context.CONNECTIVITY_SERVICE) as ConnectivityManager).unregisterNetworkCallback(it) }
        request = null
    }
}
