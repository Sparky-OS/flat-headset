/* SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL */
package org.kde.kdeconnect.plugins.hotspot

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class HotspotNegotiationTest {
    @Test fun android14ListsItsChannels() {
        // getAllowedChannels gives frequencies: 2.4 GHz, 5 GHz up to 165, and a 6 GHz one that is left out
        val report = PhoneWifiReport(34, allowedFrequencies = listOf(2412, 2437, 2462, 5180, 5745, 5825, 5955))
        assertEquals(mapOf("channels" to listOf(1, 6, 11, 36, 149, 165)), HotspotNegotiation.capability(report))
    }

    @Test fun android10NamesOnlyWhatItCanRead() {
        // the Redmi Note 7's case: Android 10, a 5 GHz radio, no 2.4 GHz flag, 2.4 GHz networks heard in its scan
        val heard = PhoneWifiReport(29, band5 = true, heardFrequencies = listOf(2437, 5220))
        assertEquals(mapOf("bands" to listOf("2.4", "5")), HotspotNegotiation.capability(heard))
        // nothing heard on 2.4 GHz: 2.4 GHz is not claimed
        val quiet = PhoneWifiReport(29, band5 = true)
        assertEquals(mapOf("bands" to listOf("5")), HotspotNegotiation.capability(quiet))
    }

    @Test fun aPhoneThatCannotSaySaysSo() {
        assertTrue(HotspotNegotiation.capability(PhoneWifiReport(29, band5 = false)).isEmpty())
        // an empty channel list from the platform is not a list: the band flags are used instead
        assertEquals(mapOf("bands" to listOf("2.4")), HotspotNegotiation.capability(PhoneWifiReport(34, allowedFrequencies = emptyList(), band24 = true)))
    }

    @Test fun channelNumbersFromFrequencies() {
        assertEquals(1, HotspotNegotiation.channelOf(2412))
        assertEquals(14, HotspotNegotiation.channelOf(2484))
        assertEquals(165, HotspotNegotiation.channelOf(5825))
        assertEquals(177, HotspotNegotiation.channelOf(5885))
        assertEquals(0, HotspotNegotiation.channelOf(5955))
    }

    private val up = mapOf("state" to "up", "ssid" to "test-hotspot", "security" to "wpa-psk", "password" to "test-pass-1016", "channel" to 165)

    @Test fun android11AndLaterSaveTheNetwork() {
        assertEquals(HotspotNegotiation.Action.Save("test-hotspot", "test-pass-1016", 165), HotspotNegotiation.onAnswer(up, 30, false))
        assertEquals(HotspotNegotiation.Action.Save("test-hotspot", "test-pass-1016", 165), HotspotNegotiation.onAnswer(up, 34, true))
    }

    @Test fun android10SuggestsByDefaultAndJoinsAtOnceOnlyByChoice() {
        // decided in review: the default keeps the phone's internet; the immediate join (no internet) is the person's
        assertEquals(HotspotNegotiation.Action.Suggest("test-hotspot", "test-pass-1016", 165), HotspotNegotiation.onAnswer(up, 29, false))
        assertEquals(HotspotNegotiation.Action.JoinNow("test-hotspot", "test-pass-1016", 165), HotspotNegotiation.onAnswer(up, 29, true))
    }

    @Test fun theOtherAnswers() {
        assertEquals(HotspotNegotiation.Action.StayShared, HotspotNegotiation.onAnswer(mapOf("state" to "shared"), 29, false))
        val cable = HotspotNegotiation.onAnswer(mapOf("state" to "no-compatible", "path" to "usb", "message" to "No compatible Wi-Fi"), 29, false)
        assertEquals(HotspotNegotiation.Action.Cable("No compatible Wi-Fi"), cable)
        assertEquals(HotspotNegotiation.Action.Stopped, HotspotNegotiation.onAnswer(mapOf("state" to "stopped"), 34, false))
        // an open hotspot has no password; a secured one without its password is a failure, never a guess
        assertEquals(HotspotNegotiation.Action.Save("open-hotspot", null, 1), HotspotNegotiation.onAnswer(mapOf("state" to "up", "ssid" to "open-hotspot", "security" to "open", "channel" to 1), 34, false))
        assertTrue(HotspotNegotiation.onAnswer(up - "password", 34, false) is HotspotNegotiation.Action.Failed)
    }
}
