/* SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL */
package org.kde.kdeconnect.plugins.remotedesktop.headset

import android.content.Context
import android.graphics.Color
import android.view.Gravity
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import org.kde.kdeconnect_tp.R

/** A single scroll position keeps both eyes together even with large text. */
internal class HeadsetFallbackBar(context: Context, keep: () -> Unit, back: () -> Unit) : ScrollView(context) {
    init {
        setBackgroundColor(Color.BLACK)
        isVerticalScrollBarEnabled = false
        val padding = (8 * resources.displayMetrics.density).toInt()
        val pair = LinearLayout(context)
        repeat(2) {
            val eye = LinearLayout(context).apply {
                orientation = LinearLayout.VERTICAL
                setPadding(padding, padding, padding, padding)
            }
            eye.addView(TextView(context).apply {
                text = context.getString(R.string.headset_hevc_no_offer)
                gravity = Gravity.CENTER
                setTextColor(Color.WHITE)
                textSize = 15f
            }, -1, -2)
            fun action(label: Int, answer: () -> Unit) {
                eye.addView(Button(context).apply {
                    text = context.getString(label)
                    isAllCaps = false
                    setSingleLine(false)
                    setTextColor(Color.WHITE)
                    setBackgroundColor(0xff18446a.toInt())
                    setPadding(padding, padding / 2, padding, padding / 2)
                    minimumHeight = 6 * padding
                    textSize = 14f
                    setOnClickListener { answer() }
                }, LinearLayout.LayoutParams(-1, -2).apply { topMargin = padding / 2 })
            }
            action(R.string.headset_keep_h264, keep)
            action(R.string.headset_back_update, back)
            pair.addView(eye, LinearLayout.LayoutParams(0, -2, 1f))
        }
        addView(pair, -1, -2)
    }

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        val half = MeasureSpec.getSize(heightMeasureSpec) / 2
        super.onMeasure(widthMeasureSpec, MeasureSpec.makeMeasureSpec(half, MeasureSpec.AT_MOST))
    }
}
