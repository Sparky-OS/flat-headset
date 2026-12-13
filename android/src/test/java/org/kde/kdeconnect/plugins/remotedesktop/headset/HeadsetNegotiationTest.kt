/* SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL */
package org.kde.kdeconnect.plugins.remotedesktop.headset

import android.app.Activity
import android.app.Application
import android.content.res.Resources
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Paint
import android.os.Looper
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.Spinner
import android.widget.TextView
import androidx.activity.result.ActivityResult
import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.time.Duration
import java.util.concurrent.ExecutorService
import java.util.concurrent.atomic.AtomicLong
import org.junit.After
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import org.kde.kdeconnect_tp.R
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode
import org.robolectric.util.ReflectionHelpers.*
import org.robolectric.util.ReflectionHelpers.ClassParameter.from

/** Exercise the viewer's frame, timer, touch and result paths without a native RDP session. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [29], application = Application::class, shadows = [
    WaitingSceneFailureTest.NoCardboard::class, HeadsetFullscreenTest.NoActionBar::class])
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Suppress("DEPRECATION")
class HeadsetNegotiationTest {
    private val app = RuntimeEnvironment.getApplication()
    private val settings = app.getSharedPreferences(HeadsetFitOverlay.PREFERENCES, 0)
    private val strings = headsetMessages(File("src/main/res/values"))
    private val panels = mutableListOf<PanelView>()
    private val main = shadowOf(Looper.getMainLooper())
    private val messages = object : Resources(app.assets, app.resources.displayMetrics, app.resources.configuration) {
        override fun getString(id: Int): String = when (id) {
            R.string.headset_keep_h264 -> strings.getValue("headset_keep_h264")
            R.string.headset_back_update -> strings.getValue("headset_back_update")
            R.string.headset_update_computer -> strings.getValue("headset_update_computer")
            R.string.headset_hevc_no_offer -> strings.getValue("headset_hevc_no_offer")
            else -> super.getString(id)
        }
        override fun getText(id: Int): CharSequence = when (id) {
            R.string.headset_update_computer -> strings.getValue("headset_update_computer")
            R.string.headset_discovery_description -> "Ready"
            else -> super.getText(id)
        }
    }

    @After fun cleanUp() {
        panels.forEach { it.release(); it.onPause() }
        settings.edit().clear().commit()
    }

    private inner class Viewer(computer: String, format: String = HeadsetLink.NATIVE) {
        val activity = Robolectric.buildActivity(HeadsetActivity::class.java).get()
        val panel = PanelView(app, true).also { panels.add(it) }
        val video: HeadsetVideo
        val area: FrameLayout
        val screen: LinearLayout
        val bar get() = getField<HeadsetFallbackBar?>(activity, "fallback")
        val count get() = getField<AtomicLong>(panel, "timingSequence").get()

        init {
            setField(activity, "mResources", messages)
            activity.intent.putExtra(HeadsetActivity.EXTRA_COMPUTER, computer).putExtra(HeadsetLink.EXTRA, format)
            area = callInstanceMethod(activity, "pictureArea")
            screen = area.parent as LinearLayout
            video = callInstanceMethod(activity, "receiver", from(PanelView::class.java, panel))
            setField(activity, "panel", panel)
            setField(activity, "video", video)
            callInstanceMethod<Unit>(activity, "onSessionConnectionChanged", from(Boolean::class.javaPrimitiveType!!, true))
        }

        fun frame() {
            val bitmap = Bitmap.createBitmap(1280, 720, Bitmap.Config.ARGB_8888)
            val paint = Paint()
            val canvas = Canvas(bitmap)
            repeat(2) { eye ->
                canvas.save()
                canvas.translate(eye * 640f, 0f)
                canvas.drawRect(0f, 0f, 640f, 720f, paint.apply { color = 0xff25526b.toInt() })
                canvas.drawCircle(320f + (1 - 2 * eye) * 8f, 335f, 172f, paint.apply { color = 0xffffc467.toInt() })
                canvas.drawRect(0f, 500f, 640f, 720f, paint.apply { color = 0xff00776f.toInt() })
                canvas.restore()
            }
            callInstanceMethod<Unit>(activity, "onDesktopFrame", from(Bitmap::class.java, bitmap))
            bitmap.recycle()
            val submitted = getField<Bitmap>(panel, "pending")
            callInstanceMethod<Unit>(activity, "frameSubmitted",
                from(Long::class.javaPrimitiveType!!, 1L), from(Long::class.javaPrimitiveType!!, 2L))
            // The stand-in only paints the submitted bitmap, never the notice or the buttons.
            val pair = LinearLayout(activity)
            repeat(2) { eye ->
                pair.addView(ImageView(activity).apply {
                    setImageBitmap(Bitmap.createBitmap(submitted, eye * 640, 0, 640, 720))
                }, LinearLayout.LayoutParams(0, -1, 1f))
            }
            area.removeAllViews()
            area.addView(pair)
        }

        fun waitForOffer() {
            frame()
            main.idleFor(Duration.ofMillis(4999))
            assertNull(bar)
            main.idleFor(Duration.ofMillis(1))
            layout()
        }

        fun layout() {
            screen.measure(View.MeasureSpec.makeMeasureSpec(1280, View.MeasureSpec.EXACTLY),
                View.MeasureSpec.makeMeasureSpec(720, View.MeasureSpec.EXACTLY))
            screen.layout(0, 0, 1280, 720)
        }

        fun eye(i: Int) = (bar!!.getChildAt(0) as ViewGroup).getChildAt(i) as LinearLayout

        fun tap(eyeIndex: Int, action: Int) {
            val eye = eye(eyeIndex)
            val button = eye.getChildAt(action) as Button
            assertTrue(button.isClickable)
            // View.post delivers a tap only on an attached hierarchy. Exercise real window coordinates.
            val host = Robolectric.buildActivity(Activity::class.java).setup().get()
            host.setContentView(screen, ViewGroup.LayoutParams(1280, 720))
            main.idle()
            layout()
            assertTrue(button.isAttachedToWindow)
            val position = IntArray(2)
            button.getLocationInWindow(position)
            val x = position[0] + button.width / 2f
            val y = position[1] + button.height / 2f
            for (type in listOf(MotionEvent.ACTION_DOWN, MotionEvent.ACTION_UP)) {
                val event = MotionEvent.obtain(0, 1, type, x, y, 0)
                activity.dispatchTouchEvent(event)
                event.recycle()
            }
            main.idle()
        }
    }

    @Test fun missingOfferWaitsForAFrameThenKeepsBothEyesClear() {
        settings.edit().putBoolean("hevc", true).commit()
        val view = Viewer("one")
        main.idleFor(Duration.ofSeconds(6))
        assertNull(view.bar)
        view.frame()
        view.layout()
        val bar = checkNotNull(view.bar)
        assertEquals(view.area.bottom, bar.top)
        assertTrue(view.area.height >= 360)
        assertTrue(bar.height > 0)
        for (i in 0..2) {
            val left = view.eye(0).getChildAt(i) as TextView
            val right = view.eye(1).getChildAt(i) as TextView
            assertEquals(left.text, right.text)
            assertEquals(left.top, right.top)
            assertTrue(left.bottom <= bar.height)
        }
        assertEquals(640, view.eye(1).left)
        val capture = Bitmap.createBitmap(1280, 720, Bitmap.Config.ARGB_8888)
        view.screen.draw(Canvas(capture))
        assertEquals(0xffffc467.toInt(), capture.getPixel(320, view.area.height / 2))
        assertEquals(0xffffc467.toInt(), capture.getPixel(960, view.area.height / 2))
        File("build/headset-fallback.png").outputStream().use { capture.compress(Bitmap.CompressFormat.PNG, 100, it) }
        capture.recycle()
        main.idleFor(Duration.ofSeconds(30))
        assertSame(bar, view.bar)
        view.tap(1, 1)
        assertNull(view.bar)
        assertFalse(view.activity.isFinishing)
        assertEquals(0, view.video.receive(byteArrayOf(1)))
        view.frame()
        assertEquals(2L, view.count)
        assertTrue(settings.getBoolean("hevc", false))
        assertNull(Viewer("one").apply { waitForOffer() }.bar)
        assertNotNull(Viewer("two").apply { waitForOffer() }.bar)
        assertNotNull(Viewer("one", HeadsetLink.SBS_720).apply { waitForOffer() }.bar)
    }

    @Test fun aNewOfferReopensTheChoiceIfItLaterDisappears() {
        settings.edit().putBoolean("hevc", true).commit()
        Viewer("one").apply { waitForOffer(); tap(0, 1); assertNull(bar) }
        val view = Viewer("one")
        val packet = ByteBuffer.allocate(36).order(ByteOrder.LITTLE_ENDIAN)
        listOf(1, 1, 641, 480, 60000, 0, 0, 0, 2).forEach { packet.putInt(it) }
        var reason = ""
        view.video.onFailure = { reason = it }
        assertEquals(-1, view.video.receive(packet.array()))
        assertTrue(reason.contains("641x480"))
        main.idleFor(Duration.ofSeconds(6))
        assertNull(view.bar)
        assertNotNull(Viewer("one").apply { waitForOffer() }.bar)
    }

    @Test fun backEndsViewingAndReturnsToTheStartControlsWithTheUpdateSentence() {
        settings.edit().putBoolean("hevc", true).commit()
        val view = Viewer("one")
        view.waitForOffer()
        view.tap(0, 2)
        assertTrue(view.activity.isFinishing)
        val result = shadowOf(view.activity)
        assertEquals(Activity.RESULT_OK, result.resultCode)
        assertTrue(result.resultIntent.getBooleanExtra(HeadsetFailure.UPDATE, false))
        val start = Robolectric.buildActivity(StandaloneHeadsetActivity::class.java).get()
        setField(start, "mResources", messages)
        val status = TextView(start)
        val button = Button(start).apply { isEnabled = false }
        setField(start, "status", status)
        setField(start, "start", button)
        setField(start, "scanViewer", Button(start))
        for (field in listOf("linkFormat", "correction", "transport")) setField(start, field, Spinner(start))
        setField(start, "active", true)
        setField(start, "viewing", true)
        try {
            callInstanceMethod<Unit>(start, "viewerReturned", from(ActivityResult::class.java,
                ActivityResult(result.resultCode, result.resultIntent)))
            assertFalse(getField<Boolean>(start, "active"))
            assertFalse(getField<Boolean>(start, "viewing"))
            assertTrue(button.isEnabled)
            assertEquals(strings["headset_update_computer"], status.text.toString())
        } finally {
            getField<ExecutorService>(start, "worker").shutdown()
        }
    }

    @Test fun untouchedSettingsAndExplicitH264NeverAsk() {
        for (explicit in listOf(false, true)) {
            if (explicit) settings.edit().putBoolean("hevc", false).commit()
            val view = Viewer("one")
            view.waitForOffer()
            assertNull(view.bar)
            assertEquals(1L, view.count)
        }
    }
}
