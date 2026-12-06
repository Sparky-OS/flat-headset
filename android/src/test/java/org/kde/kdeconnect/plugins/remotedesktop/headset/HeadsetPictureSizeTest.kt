/* SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL */
package org.kde.kdeconnect.plugins.remotedesktop.headset

import org.junit.Assert.*
import org.junit.Test

/** The channel's picture sizes as KRdp +stereo3d17 sends them (row 1034). */
class HeadsetPictureSizeTest {
    @Test fun anOfferThatTakesAnySizeIsAnsweredReadyAnySize() {
        assertEquals(3, HeadsetPictureSize.readyAnswer(2))
        // An older KRdp offers no flag: the answer is the Ready it knows.
        assertEquals(1, HeadsetPictureSize.readyAnswer(0))
    }

    @Test fun anyPictureOfTwoWholeEyesFits() {
        assertTrue(HeadsetPictureSize.fits(2560, 720))
        assertTrue(HeadsetPictureSize.fits(1920, 1080))
        assertTrue(HeadsetPictureSize.fits(1280, 360))
        assertFalse(HeadsetPictureSize.fits(2559, 720))
        assertFalse(HeadsetPictureSize.fits(0, 720))
        assertFalse(HeadsetPictureSize.fits(2560, 0))
        assertFalse(HeadsetPictureSize.fits(16386, 720))
    }

    @Test fun aNewSizeIsTakenAtAKeyFrameOnly() {
        assertNull(HeadsetPictureSize.refusal(1920, 1080, 1920, 1080, false))
        assertNull(HeadsetPictureSize.refusal(1920, 1080, 3840, 1080, true))
        assertEquals("The computer changed the HEVC picture to 3840x1080 outside a key frame",
            HeadsetPictureSize.refusal(1920, 1080, 3840, 1080, false))
        assertEquals("The computer sent HEVC at 3841x1080, which does not split into two eyes",
            HeadsetPictureSize.refusal(1920, 1080, 3841, 1080, true))
    }

    @Test fun aRefusedSizeSaysWhatThePhoneTakes() {
        assertEquals("this phone's HEVC decoder takes up to 4096x2304", HeadsetPictureSize.takes(4096, 2304))
    }

    @Test fun aStopCarriesTheReasonCutOnAWholeCharacter() {
        val into = ByteArray(HeadsetPictureSize.MAX_STOP_REASON)
        val reason = "No HEVC Main decoder for 3840x2160 at 60000 mHz; " + HeadsetPictureSize.takes(1920, 1088)
        val n = HeadsetPictureSize.stopReason(reason, into)
        assertEquals(reason, String(into, 0, n, Charsets.UTF_8))
        // 1022 bytes, then a two-byte character that ends exactly at the limit: kept whole.
        val fits = "x".repeat(1022) + "é" + "y".repeat(50)
        assertEquals(1024, HeadsetPictureSize.stopReason(fits, into))
        assertEquals("x".repeat(1022) + "é", String(into, 0, 1024, Charsets.UTF_8))
        // A two-byte character across the limit is left out whole.
        val across = "x".repeat(1023) + "é"
        assertEquals(1023, HeadsetPictureSize.stopReason(across, into))
        assertEquals(0, HeadsetPictureSize.stopReason("", into))
        // Never more than the buffer the native side gives.
        assertEquals(8, HeadsetPictureSize.stopReason("a longer reason", ByteArray(8)))
    }
}
