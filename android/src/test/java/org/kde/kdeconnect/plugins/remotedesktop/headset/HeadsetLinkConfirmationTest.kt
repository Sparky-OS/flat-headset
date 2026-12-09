/* SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL */
package org.kde.kdeconnect.plugins.remotedesktop.headset

import android.app.Activity
import android.app.Application
import android.content.Context
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.kde.kdeconnect.helpers.DeviceHelper
import org.kde.kdeconnect.helpers.security.RsaHelper
import org.kde.kdeconnect.helpers.security.SslHelper
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.annotation.Config
import org.robolectric.annotation.ConscryptMode

/** Row 1034: this app marks a link format it only guessed, and shows the stream in the format the computer confirmed. */
@RunWith(RobolectricTestRunner::class)
@Config(application = Application::class, sdk = [28])
@ConscryptMode(ConscryptMode.Mode.OFF)
class HeadsetLinkConfirmationTest {
    @Before fun prepareIdentity() {
        val context = RuntimeEnvironment.getApplication()
        DeviceHelper.initializeDeviceId(context)
        RsaHelper.initialiseRsaKeys(context)
        SslHelper.initialiseCertificate(context)
    }

    private fun measured(choice: String, guess: String = HeadsetLink.HALF_TB_720): JSONObject =
        Robolectric.buildActivity(Activity::class.java).setup().use { controller ->
            val activity = controller.get()
            activity.getSharedPreferences(HeadsetFitOverlay.PREFERENCES, Activity.MODE_PRIVATE)
                .edit().putString(HeadsetLink.PREFERENCE, choice).commit()
            // the app's own timing of one format, which its Automatic choice prefers (HeadsetLinkPolicy: measured delay)
            activity.getSharedPreferences("headset-link-timing", Context.MODE_PRIVATE).edit()
                .putLong("$guess-render", 12).putLong("$guess-interval", 17).putInt("$guess-samples", 60)
                .putLong("$guess-time", System.currentTimeMillis()).commit()
            PanelDescriptor.measure(activity, true)
        }

    @Test fun automaticMarksItsGuess() {
        val panel = measured(HeadsetLink.AUTOMATIC)
        assertEquals(2, panel.getInt("version"))
        assertEquals(HeadsetLink.HALF_TB_720, panel.getString("linkFormat"))
        assertTrue(panel.getBoolean(HeadsetLink.DESCRIPTOR_AUTOMATIC))
    }

    @Test fun aChosenFormatCarriesNoMark() {
        for (format in HeadsetLink.formats) {
            val panel = measured(format)
            assertFalse(format, panel.has(HeadsetLink.DESCRIPTOR_AUTOMATIC))
            assertEquals(format, panel.optString("linkFormat", HeadsetLink.NATIVE))
        }
    }

    @Test fun anAutomaticNativeGuessCarriesNoMark() {
        val panel = measured(HeadsetLink.AUTOMATIC, HeadsetLink.NATIVE)
        assertEquals(1, panel.getInt("version"))
        assertFalse(panel.has("linkFormat"))
        assertFalse(panel.has(HeadsetLink.DESCRIPTOR_AUTOMATIC))
    }

    /** What KRdp's toJson writes back: named keys only, scale 1.0 as 1. */
    private fun hostCopy(panel: JSONObject, change: (JSONObject) -> Unit = {}): JSONObject =
        JSONObject(panel.toString()).apply { put("scale", 1) }.also(change)

    @Test fun anOlderComputerKeepsTheGuess() {
        val panel = measured(HeadsetLink.AUTOMATIC)
        // KRdp up to +stereo3d25 does not know the mark and leaves it out of its reply
        assertEquals(HeadsetLink.HALF_TB_720, HeadsetLinkConfirmation.format(panel, hostCopy(panel) { it.remove(HeadsetLink.DESCRIPTOR_AUTOMATIC) }))
        // KDE Connect's plugin gives this app its own descriptor back
        assertEquals(HeadsetLink.HALF_TB_720, HeadsetLinkConfirmation.format(panel, JSONObject(panel.toString())))
    }

    @Test fun aComputerThatCalibratesSetsTheGuessAside() {
        val panel = measured(HeadsetLink.AUTOMATIC)
        val native = hostCopy(panel) { it.put("version", 1); it.remove("linkFormat") }
        assertEquals(HeadsetLink.NATIVE, HeadsetLinkConfirmation.format(panel, native))
    }

    @Test fun anythingElseIsAnotherPanel() {
        val panel = measured(HeadsetLink.AUTOMATIC)
        // the native link without the mark: not a computer that knows this app guessed
        assertNull(HeadsetLinkConfirmation.format(panel, hostCopy(panel) { it.put("version", 1); it.remove("linkFormat"); it.remove(HeadsetLink.DESCRIPTOR_AUTOMATIC) }))
        // another format than the one guessed
        assertNull(HeadsetLinkConfirmation.format(panel, hostCopy(panel) { it.put("linkFormat", HeadsetLink.SBS_720) }))
        // the panel's own fields still decide
        assertNull(HeadsetLinkConfirmation.format(panel, hostCopy(panel) { it.put("width", 2) }))
        assertNull(HeadsetLinkConfirmation.format(panel, null))
        // a format the person chose is confirmed unchanged, as before: the native link is another panel
        val chosen = measured(HeadsetLink.HALF_TB_720)
        assertEquals(HeadsetLink.HALF_TB_720, HeadsetLinkConfirmation.format(chosen, hostCopy(chosen)))
        assertNull(HeadsetLinkConfirmation.format(chosen, hostCopy(chosen) { it.put("version", 1); it.remove("linkFormat"); it.put(HeadsetLink.DESCRIPTOR_AUTOMATIC, true) }))
    }

    // Row 1034, trap 71: the format the headset's view is given (HeadsetLink.EXTRA), on each route.

    @Test fun theViewIsGivenNativeAfterASetAsideGuess() {
        val panel = measured(HeadsetLink.AUTOMATIC, HeadsetLink.HALF_SBS_720)
        val native = hostCopy(panel) { it.put("version", 1); it.remove("linkFormat") }
        // the computer's own discovery: its connect message carries the descriptor it confirmed
        assertEquals(HeadsetLink.NATIVE, HeadsetLinkConfirmation.shown(panel, native))
    }

    @Test fun theViewKeepsTheGuessWithAnOlderComputer() {
        val panel = measured(HeadsetLink.AUTOMATIC, HeadsetLink.HALF_SBS_720)
        val older = hostCopy(panel) { it.remove(HeadsetLink.DESCRIPTOR_AUTOMATIC) }
        assertEquals(HeadsetLink.HALF_SBS_720, HeadsetLinkConfirmation.shown(panel, older))
        assertEquals(HeadsetLink.HALF_SBS_720, HeadsetLinkConfirmation.shownOverKdeConnect(older))
    }

    @Test fun theViewKeepsTheGuessOverKdeConnect() {
        val panel = measured(HeadsetLink.AUTOMATIC, HeadsetLink.HALF_SBS_720)
        // KDE Connect's plugin gives this app its own descriptor back; the computer keeps the guess over that transport
        val own = JSONObject(panel.toString())
        assertEquals(HeadsetLink.HALF_SBS_720, HeadsetLinkConfirmation.format(panel, own))
        assertEquals(HeadsetLink.HALF_SBS_720, HeadsetLinkConfirmation.shownOverKdeConnect(own))
        assertEquals(HeadsetLink.HALF_SBS_720, HeadsetLinkConfirmation.shown(panel, own))
    }

    @Test fun aNativePanelWithoutADescriptorInTheReplyIsShownNative() {
        val panel = measured(HeadsetLink.NATIVE)
        assertEquals(HeadsetLink.NATIVE, HeadsetLinkConfirmation.shown(panel, null))
        assertEquals(HeadsetLink.NATIVE, HeadsetLinkConfirmation.shownOverKdeConnect(null))
    }

    /** The table the rig's receiver also runs (ios/Tests/Rig/link-confirmation.py --cases), so the two stay one rule. */
    @Test fun everySharedCaseGivesTheSameFormat() {
        val table = JSONObject(requireNotNull(javaClass.getResource("/headset-link-confirmation-cases.json")).readText())
        val cases = table.getJSONArray("cases")
        assertTrue(cases.length() >= 10)
        for (i in 0 until cases.length()) {
            val case = cases.getJSONObject(i)
            val name = case.getString("name")
            val requested = case.getJSONObject("requested")
            val confirmed = if (case.isNull("confirmed")) null else case.getJSONObject("confirmed")
            val format = HeadsetLinkConfirmation.format(requested, confirmed)
            if (case.isNull("shown")) {
                // PanelControlServer refuses a version 2 panel whose reply is another panel
                assertEquals(name, 2, requested.getInt("version"))
                assertNull(name, format)
            } else {
                assertFalse(name, requested.getInt("version") == 2 && format == null)
                assertEquals(name, case.getString("shown"), HeadsetLinkConfirmation.shown(requested, confirmed))
            }
            if (case.has("shownOverKdeConnect")) {
                if (case.isNull("shownOverKdeConnect")) {
                    // RemoteDesktopPlugin refuses the reply
                    assertNull(name, format)
                } else {
                    assertEquals(name, case.getString("shownOverKdeConnect"), HeadsetLinkConfirmation.shownOverKdeConnect(confirmed))
                }
            }
        }
    }
}
