/* SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL */
package org.kde.kdeconnect.plugins.remotedesktop.headset

import java.io.File
import javax.xml.parsers.DocumentBuilderFactory
import org.junit.Assert.assertTrue
import org.junit.Test

class HeadsetMessageLanguagesTest {
    @Test fun everyAppLanguageHasTheNoticeBothActionsAndUpdateHint() {
        val values = File("src/main/res").listFiles()!!.filter { it.resolve("strings.xml").isFile }
        val required = setOf("values", "values-de", "values-fr", "values-pl", "values-pt-rBR",
            "values-es", "values-ko", "values-ja", "values-zh-rCN", "values-zh-rTW")
        assertTrue(values.map { it.name }.containsAll(required))
        for (directory in values) {
            val messages = headsetMessages(directory)
            for (key in listOf("headset_hevc_no_offer", "headset_keep_h264", "headset_back_update", "headset_update_computer")) {
                assertTrue("Missing $key in $directory", !messages[key].isNullOrBlank())
            }
        }
    }
}

internal fun headsetMessages(directory: File): Map<String, String> {
    val xml = DocumentBuilderFactory.newInstance().newDocumentBuilder()
        .parse(directory.resolve("headset_negotiation_strings.xml")).getElementsByTagName("string")
    return (0 until xml.length).associate {
        val item = xml.item(it)
        item.attributes.getNamedItem("name").nodeValue to item.textContent
    }
}
