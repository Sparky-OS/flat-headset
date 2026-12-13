/* SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL */
package org.kde.kdeconnect.plugins.remotedesktop.headset

import android.app.Application
import android.media.MediaCodec
import io.mockk.every
import io.mockk.mockk
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.After
import org.robolectric.RuntimeEnvironment
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.util.ReflectionHelpers
import java.nio.ByteBuffer
import java.nio.ByteOrder

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [29], application = Application::class, shadows = [WaitingSceneFailureTest.NoCardboard::class])
class HeadsetVideoFailureTest {
    private val panels = mutableListOf<PanelView>()
    @After fun cleanup() { panels.forEach { it.release(); it.onPause() } }
    private fun receiver(decoder: MediaCodec): HeadsetVideo = HeadsetVideo(PanelView(RuntimeEnvironment.getApplication(), true).also { panels.add(it) }) { true }.also {
        ReflectionHelpers.setField(it, "codec", decoder)
        ReflectionHelpers.setField(it, "width", 640)
        ReflectionHelpers.setField(it, "height", 480)
        ReflectionHelpers.setField(it, "announcedWidth", 640)
        ReflectionHelpers.setField(it, "announcedHeight", 480)
        ReflectionHelpers.setField(it, "rate", 60000)
    }

    private fun packet(width: Int = 640, sequence: Int = 1, flags: Int = 1): ByteArray = ByteBuffer.allocate(37).order(ByteOrder.LITTLE_ENDIAN).apply {
        listOf(1, 3, width, 480, 60000, sequence, flags, 1, 2).forEach { putInt(it) }
        put(0)
    }.array()

    @Test fun inputTimeoutStopsTheSessionInsteadOfRequestingH264() {
        val decoder = mockk<MediaCodec>(relaxed = true)
        every { decoder.dequeueInputBuffer(any()) } returns -1
        assertEquals(-1, receiver(decoder).receive(packet()))
    }

    @Test fun decoderFailureStopsTheSessionInsteadOfRequestingH264() {
        val decoder = mockk<MediaCodec>(relaxed = true)
        every { decoder.dequeueInputBuffer(any()) } throws IllegalStateException("decoder rejected access unit")
        val video = receiver(decoder)
        var reported = ""
        video.onFailure = { reported = it }
        assertEquals(-1, video.receive(packet()))
        assertEquals("decoder rejected access unit", reported)
        assertEquals(false, video.expireOffer())
    }

    // A new picture size is taken only at a key frame (row 1034); outside one the session stops with the reason.
    @Test fun geometryRejectionStopsTheSessionInsteadOfRequestingH264() {
        val video = receiver(mockk(relaxed = true)).also { ReflectionHelpers.setField(it, "sequence", 1) }
        assertEquals(-1, video.receive(packet(320, sequence = 2, flags = 0)))
        assertEquals("The computer changed the HEVC picture to 320x480 outside a key frame", video.failure)
    }
    @Test fun aPictureThatDoesNotSplitIntoTwoEyesIsRefused() {
        val video = receiver(mockk(relaxed = true))
        assertEquals(-1, video.receive(packet(641)))
        assertEquals("The computer sent HEVC at 641x480, which does not split into two eyes", video.failure)
    }
    @Test fun defaultH264DeclinesTheOptionalHevcChannel() {
        val context = RuntimeEnvironment.getApplication()
        val settings = context.getSharedPreferences(HeadsetFitOverlay.PREFERENCES, 0)
        settings.edit().clear().commit()
        val panel = PanelView(context, true).also { panels.add(it) }
        val video = HeadsetVideo(panel) { settings.getBoolean("hevc", false) }
        assertEquals(0, video.receive(packet()))
    }

}
