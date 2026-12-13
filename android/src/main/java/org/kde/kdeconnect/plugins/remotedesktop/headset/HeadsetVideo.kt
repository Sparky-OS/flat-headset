/* SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL */
package org.kde.kdeconnect.plugins.remotedesktop.headset

import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaCodecList
import android.media.MediaFormat
import android.os.Build
import android.util.Log
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

/** Live access units on the existing authenticated RDP connection. No file or second socket. */
class HeadsetVideo(private val panel: PanelView, private val enabled: () -> Boolean) : AutoCloseable {
    @Volatile var failure: String? = null
        private set
    var onFailure: (String) -> Unit = {}

    companion object { const val NEGOTIATION_TIMEOUT_MS = 5000L }

    // As in the original headset negotiation, a late offer cannot replace the picture under the buttons.
    @Volatile var offered = false
        private set
    private var offerExpired = false
    var onOffer: () -> Unit = {}

    @Synchronized fun expireOffer(): Boolean {
        if (offered || offerExpired || failure != null) return false
        offerExpired = true
        return true
    }

    @Synchronized fun disconnected() {
        close()
        offered = false
        offerExpired = false
    }

    private var codec: MediaCodec? = null
    private var software = false
    private var planeBuffers = emptyList<ByteBuffer>()
    private var capabilities: MediaCodecInfo.VideoCapabilities? = null
    private var codecCapabilities: MediaCodecInfo.CodecCapabilities? = null
    private var decoderName = ""
    // The size the computer's headers announce, and the size the decoder shows (an older KRdp changes the second alone).
    private var announcedWidth = 0
    private var announcedHeight = 0
    private var width = 0
    private var height = 0
    private var keyFrame = false
    private var rate = 0
    private var sequence = 0
    @Volatile var active = false
        private set

    @Synchronized fun receive(packet: ByteArray): Int {
        if (offerExpired) return 0
        if (failure != null) return -1
        if (packet.isEmpty()) { close(); return 0 }
        // Zero declines an offer only when H.264 was selected by the person.
        if (!enabled() && codec == null) return 0
        try {
            require(packet.size in 36..(8 * 1024 * 1024 + 36))
            val input = ByteBuffer.wrap(packet).order(ByteOrder.LITTLE_ENDIAN)
            require(input.int == 1)
            val kind = input.int
            require(kind != 5) { "Computer stopped the selected HEVC stream" }
            val w = input.int; val h = input.int; val hz = input.int
            val seq = input.int; val flags = input.int; val size = input.int
            require(input.int == 2 && size == packet.size - 36)
            if (kind == 1) {
                require(enabled() && codec == null && seq == 0 && size == 0)
                require(hz in 1000..240000)
                offered = true
                onOffer()
                // Any picture that splits into two eyes is taken and fitted to the panel (row 1034): a link format's
                // 2560x720 on a 1920x1080 phone, or a transmission smaller than the panel.
                require(HeadsetPictureSize.fits(w, h)) { "The computer offered HEVC at ${w}x$h, which does not split into two eyes" }
                val hevc = MediaCodecList(MediaCodecList.REGULAR_CODECS).codecInfos.filter { info ->
                    !info.isEncoder && info.supportedTypes.any { it.equals("video/hevc", true) } &&
                        info.getCapabilitiesForType("video/hevc").profileLevels.any { it.profile == MediaCodecInfo.CodecProfileLevel.HEVCProfileMain }
                }
                val selected = hevc.firstOrNull { info ->
                    info.getCapabilitiesForType("video/hevc").videoCapabilities?.areSizeAndRateSupported(w, h, hz / 1000.0) == true
                } ?: error("No HEVC Main decoder for ${w}x$h at $hz mHz" + (hevc.firstOrNull()?.getCapabilitiesForType("video/hevc")?.videoCapabilities?.let {
                    "; " + HeadsetPictureSize.takes(it.supportedWidths.upper, it.supportedHeights.upper)
                } ?: ""))
                software = HeadsetCodec.isSoftware(selected.name,
                    Build.VERSION.SDK_INT >= 29 && selected.isSoftwareOnly)
                val caps = selected.getCapabilitiesForType("video/hevc")
                capabilities = caps.videoCapabilities
                codecCapabilities = caps
                decoderName = selected.name
                codec = MediaCodec.createByCodecName(selected.name)
                rate = hz
                configure(w, h)
                Log.i("HeadsetVideo", "HEVC ready ${selected.name} ${w}x$h at $hz mHz software=$software")
                return HeadsetPictureSize.readyAnswer(flags)
            }
            require(kind == 3 && hz == rate && seq == sequence + 1) { "HEVC packet rate or sequence changed" }
            require(sequence > 0 || flags and 1 != 0)
            keyFrame = flags and 1 != 0
            if (w != announcedWidth || h != announcedHeight) {
                // A new size from KRdp +stereo3d17: at a key frame the decoder is configured again for it and the
                // picture goes on, fitted; a size this phone's decoder does not take is told with what it takes.
                HeadsetPictureSize.refusal(announcedWidth, announcedHeight, w, h, keyFrame)?.let { error(it) }
                capabilities?.let { caps ->
                    require(caps.areSizeAndRateSupported(w, h, rate / 1000.0)) {
                        "The computer sent HEVC at ${w}x$h; " + HeadsetPictureSize.takes(caps.supportedWidths.upper, caps.supportedHeights.upper)
                    }
                }
                val old = "${width}x$height"
                codec?.stop()
                configure(w, h)
                Log.i("HeadsetVideo", "HEVC picture is ${w}x$h from frame $seq (it was $old), $decoderName configured again")
            }
            val decoder = codec ?: error("HEVC not configured")
            val index = decoder.dequeueInputBuffer(100000)
            require(index >= 0) { "Input buffer timeout" }
            val buffer = decoder.getInputBuffer(index)!!
            require(size <= buffer.capacity()) { "Access unit exceeds input buffer" }
            buffer.clear(); buffer.put(packet, 36, size)
            val received = android.os.SystemClock.elapsedRealtimeNanos()
            decoder.queueInputBuffer(index, 0, size, seq.toLong() * 1_000_000_000L / rate, 0)
            val info = MediaCodec.BufferInfo()
            val waitMs = if (sequence == 0) 2000L else 500L
            val deadline = System.nanoTime() + waitMs * 1_000_000L
            while (System.nanoTime() < deadline) {
                val output = decoder.dequeueOutputBuffer(info, 10000)
                if (output == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                    val outputFormat = decoder.outputFormat
                    Log.i("HeadsetVideo", "HEVC output format $outputFormat")
                    fun cropSize(first: String, last: String, dimension: String): Int =
                        if (outputFormat.containsKey(first) && outputFormat.containsKey(last))
                            outputFormat.getInteger(last) - outputFormat.getInteger(first) + 1
                        else outputFormat.getInteger(dimension)
                    val cw = cropSize("crop-left", "crop-right", MediaFormat.KEY_WIDTH)
                    val ch = cropSize("crop-top", "crop-bottom", MediaFormat.KEY_HEIGHT)
                    if (cw != width || ch != height) {
                        // An older KRdp keeps announcing its offered size while its encoder changes size at a key
                        // frame: the decoder reports the new picture, which is taken and fitted as decoded.
                        require(keyFrame && HeadsetPictureSize.fits(cw, ch)) { "Decoder changed visible geometry to ${cw}x$ch" }
                        Log.i("HeadsetVideo", "HEVC decoder's picture is ${cw}x$ch from frame $seq (it was ${width}x$height)")
                        width = cw; height = ch
                        if (software) planeBuffers = planes(cw, ch) else panel.decoderSize(cw, ch)
                    }
                } else if (output >= 0) {
                    val presented = CountDownLatch(1)
                    panel.expectDecoderFrame(received) { presented.countDown() }
                    if (org.kde.kdeconnect_tp.BuildConfig.DEBUG && seq <= 3)
                        Log.d("HeadsetVideo", "Release decoded frame $seq ${System.nanoTime()}")
                    if (software) {
                        val format = decoder.outputFormat
                        require(format.getInteger(MediaFormat.KEY_COLOR_STANDARD) == MediaFormat.COLOR_STANDARD_BT709 &&
                            format.getInteger(MediaFormat.KEY_COLOR_RANGE) == MediaFormat.COLOR_RANGE_FULL) { "Unsupported software color space" }
                        decoder.getOutputImage(output)?.use { image ->
                            val crop = image.cropRect
                            require(crop.width() == width && crop.height() == height && crop.left % 2 == 0 && crop.top % 2 == 0)
                            for (i in 0..2) {
                                val factor = if (i == 0) 1 else 2
                                val plane = image.planes[i]
                                HeadsetPlanes.pack(plane.buffer, plane.rowStride, plane.pixelStride,
                                    crop.left / factor, crop.top / factor, (width + factor - 1) / factor,
                                    (height + factor - 1) / factor, planeBuffers[i])
                            }
                        } ?: error("Software decoder did not expose YUV planes")
                        panel.recordDecoderPlanes(seq, planeBuffers)
                        panel.submitDecoderPlanes(width, height, planeBuffers)
                        decoder.releaseOutputBuffer(output, false)
                    } else {
                        decoder.releaseOutputBuffer(output, true)
                    }
                    require(presented.await(waitMs, TimeUnit.MILLISECONDS)) { "GL submission timeout" }
                    sequence = seq
                    active = true
                    if (seq <= 5 || seq % 300 == 0) Log.i("HeadsetVideo", "HEVC frame $seq decoded and GL submitted at ${System.nanoTime()}")
                    return 1
                }
            }
            error("HEVC decoder output timeout")
        } catch (error: Exception) {
            val reason = DecoderFailure.describe(error)
            failure = reason
            Log.e("HeadsetVideo", reason, error)
            close()
            onFailure(reason)
            return -1
        }
    }

    private fun planes(w: Int, h: Int) = listOf(ByteBuffer.allocateDirect(w * h),
        ByteBuffer.allocateDirect((w + 1) / 2 * ((h + 1) / 2)), ByteBuffer.allocateDirect((w + 1) / 2 * ((h + 1) / 2)))

    /** Configures the decoder (made, or stopped) for a picture of W x H on the panel's surface. */
    private fun configure(w: Int, h: Int) {
        val caps = codecCapabilities
        val format = MediaFormat.createVideoFormat("video/hevc", w, h).apply {
            setInteger(MediaFormat.KEY_MAX_INPUT_SIZE, 8 * 1024 * 1024)
            if (software) setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatYUV420Flexible)
            setFloat(MediaFormat.KEY_FRAME_RATE, rate / 1000f)
            if (Build.VERSION.SDK_INT >= 30 && caps?.isFeatureSupported(MediaCodecInfo.CodecCapabilities.FEATURE_LowLatency) == true) {
                setInteger(MediaFormat.KEY_LOW_LATENCY, 1)
            }
        }
        val surface = if (software) null else panel.decoderSurface(w, h) ?: error("Panel surface unavailable for ${w}x$h")
        planeBuffers = if (software) planes(w, h) else emptyList()
        codec!!.configure(format, surface, null, 0)
        codec!!.start()
        announcedWidth = w; announcedHeight = h; width = w; height = h
    }

    /** The reason of the last refusal or failure, UTF-8 into INTO for the channel's stop; 0 when there is none. */
    fun stopReason(into: ByteArray): Int = failure?.let { HeadsetPictureSize.stopReason(it, into) } ?: 0

    @Synchronized override fun close() {
        active = false
        runCatching { codec?.stop() }
        runCatching { codec?.release() }
        codec = null; sequence = 0
        planeBuffers = emptyList()
        panel.stopDecoder()
    }
}
