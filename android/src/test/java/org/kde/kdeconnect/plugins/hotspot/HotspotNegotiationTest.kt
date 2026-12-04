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

    @Test fun aPhoneOnA24GHzNetworkHasThatBand() {
        // Android 9 just started: the scan list apps read is empty, the phone is connected at 2447 MHz (channel 8)
        val report = PhoneWifiReport(28, band5 = false, connectedFrequency = 2447)
        assertEquals(mapOf("bands" to listOf("2.4")), HotspotNegotiation.capability(report))
        // connected at 5 GHz: that says nothing of 2.4 GHz
        assertEquals(mapOf("bands" to listOf("5")), HotspotNegotiation.capability(PhoneWifiReport(28, band5 = true, connectedFrequency = 5180)))
    }

    @Test fun android11SaysWhenItsSaveIsRefused() {
        assertTrue(HotspotNegotiation.saveTaken(true, listOf(0)))    // Save pressed: saved
        assertTrue(HotspotNegotiation.saveTaken(true, listOf(2)))    // Save pressed: it was saved already
        assertTrue(!HotspotNegotiation.saveTaken(true, listOf(1)))   // Save pressed, Android could not save it
        assertTrue(!HotspotNegotiation.saveTaken(false, null))       // the person refused (Cancel or Back)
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

    private val up = mapOf("state" to "up", "ssid" to "test-hotspot", "security" to "wpa-psk", "password" to "test-pass-1016",
        "channel" to 165, "address" to "10.42.0.1")

    @Test fun android11AndLaterSaveTheNetwork() {
        assertEquals(HotspotNegotiation.Action.Save("test-hotspot", "test-pass-1016", 165, "10.42.0.1"), HotspotNegotiation.onAnswer(up, 30, false))
        assertEquals(HotspotNegotiation.Action.Save("test-hotspot", "test-pass-1016", 165, "10.42.0.1"), HotspotNegotiation.onAnswer(up, 34, true))
    }

    @Test fun android10SuggestsByDefaultAndJoinsAtOnceOnlyByChoice() {
        // decided in review: the default keeps the phone's internet; the immediate join (no internet) is the person's
        assertEquals(HotspotNegotiation.Action.Suggest("test-hotspot", "test-pass-1016", 165, "10.42.0.1"), HotspotNegotiation.onAnswer(up, 29, false))
        assertEquals(HotspotNegotiation.Action.JoinNow("test-hotspot", "test-pass-1016", 165, "10.42.0.1"), HotspotNegotiation.onAnswer(up, 29, true))
    }

    @Test fun android10SaysWhenItsSuggestionIsNotTaken() {
        // WifiManager.STATUS_NETWORK_SUGGESTIONS_*: success and an existing suggestion are taken; the person having
        // declined once (app disallowed), an internal error or too many suggestions are said
        assertTrue(HotspotNegotiation.suggestionTaken(0))
        assertTrue(HotspotNegotiation.suggestionTaken(3))
        for (status in listOf(1, 2, 4, 5, 6, 7, 8)) assertTrue("status $status", !HotspotNegotiation.suggestionTaken(status))
    }

    @Test fun android7To9AddTheNetworkTheirOwnWay() {
        // no suggestion or specifier there (API 29): WifiManager.addNetwork, the platform's way on those levels
        for (sdk in 24..28) {
            assertEquals(HotspotNegotiation.Action.AddLegacy("test-hotspot", "test-pass-1016", 165, "10.42.0.1"), HotspotNegotiation.onAnswer(up, sdk, false))
            assertEquals(HotspotNegotiation.Action.AddLegacy("test-hotspot", "test-pass-1016", 165, "10.42.0.1"), HotspotNegotiation.onAnswer(up, sdk, true))
        }
    }

    @Test fun theCableIsAWorkingPath() {
        // offered only when the computer can take it (it answers usb), then up with its address, or absent
        assertEquals(HotspotNegotiation.Action.Cable("No compatible Wi-Fi. Connect the device with its USB cable."),
            HotspotNegotiation.onAnswer(mapOf("state" to "usb", "path" to "usb", "message" to "No compatible Wi-Fi. Connect the device with its USB cable."), 34, false))
        assertEquals(HotspotNegotiation.Action.CableUp("192.168.42.20", "The USB cable carries the link."),
            HotspotNegotiation.onAnswer(mapOf("state" to "cable-up", "address" to "192.168.42.20", "message" to "The USB cable carries the link."), 29, false))
        assertTrue(HotspotNegotiation.onAnswer(mapOf("state" to "cable-up"), 29, false) is HotspotNegotiation.Action.Failed)
        assertEquals(HotspotNegotiation.Action.CableAbsent("No USB network"), HotspotNegotiation.onAnswer(mapOf("state" to "cable-absent", "message" to "No USB network"), 31, false))
        assertEquals(HotspotNegotiation.Action.NoPath("No compatible Wi-Fi. The USB cable cannot carry the link"),
            HotspotNegotiation.onAnswer(mapOf("state" to "no-path", "message" to "No compatible Wi-Fi. The USB cable cannot carry the link"), 34, false))
    }

    @Test fun theOtherAnswers() {
        assertEquals(HotspotNegotiation.Action.StayShared, HotspotNegotiation.onAnswer(mapOf("state" to "shared"), 29, false))
        assertEquals(HotspotNegotiation.Action.Stopped, HotspotNegotiation.onAnswer(mapOf("state" to "stopped"), 34, false))
        // an open hotspot has no password; a secured one without its password is a failure, never a guess
        assertEquals(HotspotNegotiation.Action.Save("open-hotspot", null, 1, ""), HotspotNegotiation.onAnswer(mapOf("state" to "up", "ssid" to "open-hotspot", "security" to "open", "channel" to 1), 34, false))
        assertTrue(HotspotNegotiation.onAnswer(up - "password", 34, false) is HotspotNegotiation.Action.Failed)
        // an answer this phone does not know is a failure with the computer's sentence, never a path
        assertEquals(HotspotNegotiation.Action.Failed("x"), HotspotNegotiation.onAnswer(mapOf("state" to "no-compatible", "message" to "x"), 34, false))
    }
}
