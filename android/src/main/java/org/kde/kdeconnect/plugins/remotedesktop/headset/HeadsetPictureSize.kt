/* SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL */
package org.kde.kdeconnect.plugins.remotedesktop.headset

/**
 * The picture sizes on the headset video channel (org.sparky.Headset.Video1), as KRdp +stereo3d17 sends them
 * (its HeadsetPicture.h). An offer with [OFFER_ANY_SIZE] is answered [READY_ANY_SIZE]: every frame header then carries
 * its own picture's size, a new size starting at a key frame. An older KRdp offers without the flag and is answered
 * [READY]; its encoder may still change the size inside the stream at a key frame, which the decoder reports.
 * The picture is shown fitted to the panel, each eye by one uniform factor, centred ([PanelFrameFit]).
 */
object HeadsetPictureSize {
    const val OFFER_ANY_SIZE = 2
    const val READY = 1
    const val READY_ANY_SIZE = 3

    /** The answer to an offer's flags: what the native side writes as the ready message's flags. */
    fun readyAnswer(offerFlags: Int): Int = if (offerFlags and OFFER_ANY_SIZE != 0) READY_ANY_SIZE else READY

    /** A side-by-side picture this app can show: two eyes of whole pixels, within the channel's 16384. */
    fun fits(width: Int, height: Int): Boolean = width in 2..16384 && width % 2 == 0 && height in 1..16384

    /** Why a frame of WIDTH x HEIGHT cannot follow a picture of CURRENT, or null when it can (the decoder is then reconfigured). */
    fun refusal(currentWidth: Int, currentHeight: Int, width: Int, height: Int, keyFrame: Boolean): String? = when {
        width == currentWidth && height == currentHeight -> null
        !keyFrame -> "The computer changed the HEVC picture to ${width}x$height outside a key frame"
        !fits(width, height) -> "The computer sent HEVC at ${width}x$height, which does not split into two eyes"
        else -> null
    }

    /** What the phone's decoder takes, for a size it refuses: "takes up to WxH at R frames a second". */
    fun takes(maxWidth: Int, maxHeight: Int): String = "this phone's HEVC decoder takes up to ${maxWidth}x$maxHeight"

    /** The descriptor's sign that this app takes a picture of any size up to its panel, on every codec (KRdp +stereo3d17). */
    const val DESCRIPTOR_ANY_SIZE = "anySize"

    /** The most bytes of reason a stop (kind 5) carries after the header, to a computer whose offer had [OFFER_ANY_SIZE]. */
    const val MAX_STOP_REASON = 1024

    /**
     * REASON as UTF-8 into INTO, cut at [MAX_STOP_REASON] bytes (or INTO's size) on a whole character; returns the
     * bytes written. The native side sends them after the stop's header, only to a computer that offered any size.
     */
    fun stopReason(reason: String, into: ByteArray): Int {
        val bytes = reason.toByteArray(Charsets.UTF_8)
        var length = minOf(bytes.size, into.size, MAX_STOP_REASON)
        while (length in 1 until bytes.size && (bytes[length].toInt() and 0xC0) == 0x80) length--
        bytes.copyInto(into, 0, 0, length)
        return length
    }
}
