/* SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL */
package org.kde.kdeconnect.plugins.remotedesktop.headset

import org.json.JSONObject

/**
 * Which link format the stream comes in, read from the panel descriptor the computer confirmed (row 1034).
 *
 * A format the person chose is confirmed unchanged, as before. A format this app only guessed (its Automatic) carries
 * [HeadsetLink.DESCRIPTOR_AUTOMATIC]: a computer that measures the link itself confirms the native link with that mark
 * (it calibrates the transmission on the phone, as Daniel asked on 2026-12-04), and an older computer confirms the
 * guess as it was, without the mark. Returns null when the computer confirmed a different panel.
 */
internal object HeadsetLinkConfirmation {
    fun format(requested: JSONObject, confirmed: JSONObject?): String? {
        if (confirmed == null) return null
        val guessed = requested.optBoolean(HeadsetLink.DESCRIPTOR_AUTOMATIC, false)
        val settled = if (guessed) setOf("version", "linkFormat", HeadsetLink.DESCRIPTOR_AUTOMATIC) else emptySet()
        val same = requested.keys().asSequence().filter { it !in settled }.all { key ->
            val expected = requested.get(key)
            val actual = confirmed.opt(key)
            // JSON does not preserve Integer/Double storage: scale 1.0 returns from the host as 1. Compare numeric
            // values while retaining type checks for strings and booleans.
            confirmed.has(key) && if (expected is Number && actual is Number) expected.toDouble() == actual.toDouble() else expected == actual
        }
        if (!same) return null
        val asked = requested.optString("linkFormat", HeadsetLink.NATIVE)
        if (!guessed) return asked
        return when {
            // an older computer, or KDE Connect's reply, which gives this app its own descriptor back: the guess stands
            confirmed.has("linkFormat") ->
                asked.takeIf { confirmed.optString("linkFormat") == it && confirmed.optInt("version") == requested.optInt("version") }
            // a computer that set the guess aside: the native link, the mark kept
            confirmed.optBoolean(HeadsetLink.DESCRIPTOR_AUTOMATIC, false) && confirmed.optInt("version") == 1 -> HeadsetLink.NATIVE
            else -> null
        }
    }
}
