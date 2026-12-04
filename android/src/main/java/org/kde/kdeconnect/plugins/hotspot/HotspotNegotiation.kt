/* SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL */
package org.kde.kdeconnect.plugins.hotspot

/**
 * The phone's half of the link negotiation with Sparky Stereo OS (row 1016), free of Android classes so it is tested
 * on the JVM. Daniel, 2026-12-01: "the channel deppends on the phone as well, so, our programs negotiate, not the
 * link"; "the pc also might have different harware"; "no compatible wifi, please connect usb cable".
 *
 * What the phone can say of its Wi-Fi depends on the Android version (WifiManager reference):
 *  - API 34 and later: getAllowedChannels(band, OP_MODE_STA), the channels it may use as a station here;
 *  - API 21 and later: is5GHzBandSupported(); API 31 and later: is24GHzBandSupported(); API 30: isWifiStandardSupported;
 *  - before API 31 there is no 2.4 GHz flag: a 2.4 GHz network the phone is connected to (WifiInfo.getFrequency) or
 *    heard in its last scan (getScanResults, with the location permission) shows its radio receives that band; without
 *    one, 2.4 GHz is not claimed. Android 9 keeps the list apps read empty until a scan is asked for (a phone just
 *    started, its Wi-Fi settings not opened yet), so a phone on a 2.4 GHz network said nothing there before.
 * Nothing is guessed: what the phone cannot read is left out, and when it can name neither channels nor a band the
 * request says so (the computer then starts nothing and offers the USB cable).
 */
internal data class PhoneWifiReport(
    val sdk: Int,
    val allowedFrequencies: List<Int>? = null,
    val band5: Boolean? = null,
    val band24: Boolean? = null,
    val heardFrequencies: List<Int> = emptyList(),
    val connectedFrequency: Int? = null,
)

internal object HotspotNegotiation {
    const val REQUEST = "kdeconnect.hotspot.request"
    const val ANSWER = "kdeconnect.hotspot"

    /** 2.4 and 5 GHz channel numbers; 0 for anything else (6 and 60 GHz are not a hotspot of the computer here) */
    fun channelOf(frequency: Int): Int = when (frequency) {
        2484 -> 14
        in 2412..2472 -> (frequency - 2407) / 5
        in 5000..5925 -> (frequency - 5000) / 5
        else -> 0
    }

    /** The channel part of the request: "channels", else "bands", else nothing (the phone could not say) */
    fun capability(report: PhoneWifiReport): Map<String, Any> {
        report.allowedFrequencies?.let { list ->
            val channels = list.map(::channelOf).filter { it > 0 }.distinct().sorted()
            if (channels.isNotEmpty()) return mapOf("channels" to channels)
        }
        val bands = mutableListOf<String>()
        val heard24 = (report.heardFrequencies + listOfNotNull(report.connectedFrequency)).any { it in 2400..2500 }
        if (report.band24 == true || (report.band24 == null && heard24)) bands += "2.4"
        if (report.band5 == true) bands += "5"
        return if (bands.isEmpty()) emptyMap() else mapOf("bands" to bands)
    }

    /** What the phone does with the computer's answer; [address] is the computer's address on the link it chose, where
     * the stream goes (empty when the computer did not say) */
    sealed class Action {
        /** Android 11 and later: Settings.ACTION_WIFI_ADD_NETWORKS, one approval, the network saved, the platform joins */
        data class Save(val ssid: String, val password: String?, val channel: Int, val address: String) : Action()
        /** Android 10, the default: a suggestion (one approval); the network carries the phone's internet; Android joins */
        data class Suggest(val ssid: String, val password: String?, val channel: Int, val address: String) : Action()
        /** Android 10, the person's option: joins at once (WifiNetworkSpecifier); no internet for the phone */
        data class JoinNow(val ssid: String, val password: String?, val channel: Int, val address: String) : Action()
        /** Android 7 to 9: WifiManager.addNetwork and enableNetwork, the platform's own way there (no approval exists) */
        data class AddLegacy(val ssid: String, val password: String?, val channel: Int, val address: String) : Action()
        /** the network both are on is kept */
        data object StayShared : Action()
        /** no Wi-Fi both can use, and the computer can take the link over the USB cable: the person connects it and turns
         * on USB tethering; the computer then says when the cable carries the link */
        data class Cable(val computerSays: String) : Action()
        /** the cable carries the link: the stream goes to the computer's address on it */
        data class CableUp(val address: String, val computerSays: String) : Action()
        /** the computer waited for the phone's USB network, and none came */
        data class CableAbsent(val computerSays: String) : Action()
        /** neither a Wi-Fi both can use nor the cable: the computer's sentences say why */
        data class NoPath(val computerSays: String) : Action()
        data class Failed(val computerSays: String) : Action()
        data object Stopped : Action()
    }

    /** Android 10's answer to addNetworkSuggestions (WifiManager.STATUS_NETWORK_SUGGESTIONS_*): taken when it succeeded
     * (0) or the same suggestion was already there (3, ERROR_ADD_DUPLICATE); anything else is said, never hidden. 2
     * (ERROR_APP_DISALLOWED) is what Android answers after the person declined its notification once: "A user declining
     * the network suggestion notification removes the CHANGE_WIFI_STATE permission from the app" (Android's guide,
     * "Wi-Fi suggestion API for internet connectivity") */
    fun suggestionTaken(status: Int): Boolean = status == 0 || status == 3

    /** The request code of Android's save sheet (Settings.ACTION_WIFI_ADD_NETWORKS), opened for a result */
    const val ADD_NETWORKS_REQUEST = 1016

    /**
     * Android 11 and later: whether the save sheet saved the computer's hotspot. Android's reference: the result is
     * "RESULT_OK to indicate user pressed the save button to save the networks or RESULT_CANCELED to indicate that the
     * user rejected the request", and EXTRA_WIFI_NETWORK_RESULT_LIST holds one code per network (ADD_WIFI_RESULT_SUCCESS
     * 0, ADD_WIFI_RESULT_ADD_OR_UPDATE_FAILED 1, ADD_WIFI_RESULT_ALREADY_EXISTS 2), null when the person cancelled.
     */
    fun saveTaken(ok: Boolean, results: List<Int>?): Boolean = ok && (results == null || results.any { it == 0 || it == 2 })

    fun onAnswer(answer: Map<String, Any?>, sdk: Int, joinNowChosen: Boolean): Action {
        val says = answer["message"] as? String ?: ""
        val address = answer["address"] as? String ?: ""
        return when (answer["state"]) {
            "up" -> {
                val ssid = answer["ssid"] as? String ?: return Action.Failed(says)
                val password = if (answer["security"] == "open") null else answer["password"] as? String ?: return Action.Failed(says)
                val channel = (answer["channel"] as? Number)?.toInt() ?: 0
                when {
                    sdk >= 30 -> Action.Save(ssid, password, channel, address)
                    sdk == 29 && joinNowChosen -> Action.JoinNow(ssid, password, channel, address)
                    sdk == 29 -> Action.Suggest(ssid, password, channel, address)
                    else -> Action.AddLegacy(ssid, password, channel, address)
                }
            }
            "shared" -> Action.StayShared
            "usb" -> Action.Cable(says)
            "cable-up" -> if (address.isNotEmpty()) Action.CableUp(address, says) else Action.Failed(says)
            "cable-absent" -> Action.CableAbsent(says)
            "no-path" -> Action.NoPath(says)
            "stopped" -> Action.Stopped
            else -> Action.Failed(says)
        }
    }
}
