package com.rockhard.blocker.homevisits.ar

import android.app.Activity
import android.content.res.ColorStateList
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.view.Gravity
import android.view.View
import android.widget.CheckBox
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView

/**
 * Slide-out side checklist for AR phone tests.
 *
 * Rule (CLAUDE.md): whenever a build gives the user a set of things to check
 * on their phone in AR, update [TITLE] and [ITEMS] here so they can pull out
 * the side tab and tick items off while walking around.
 */
object ArChecklist {
    const val TITLE = "Step 02 · Indoor checks"

    val ITEMS: List<String> = listOf(
        "Camera prompt works past Guardian",
        "Walk lounge → kitchen → bedroom (watch tracking)",
        "Walk stairs (check \"Careful on the stairs\")",
        "Tap floor → figure drops (+ Next move)",
        "Tap bench / table / seat → parcel & height",
        "Tap plain wall → painting (long-press if needed)",
        "Walk away & come back → check drift",
        "Evening lights on & ~10 min battery / heat",
        "Tap Export report & share JSON",
    )

    /** Attaches the right-edge "Checks" handle and slide-out drawer to an AR screen's root FrameLayout. */
    fun attach(
        activity: Activity,
        root: FrameLayout,
        title: String = TITLE,
        items: List<String> = ITEMS,
    ) {
        if (items.isEmpty()) return
        val dp = activity.resources.displayMetrics.density
        fun px(v: Int) = (v * dp).toInt()
        val drawerW = px(260)

        var doneCount = 0
        var open = false

        val tab = TextView(activity).apply {
            text = "◀\nC\nh\ne\nc\nk\ns"
            textSize = 11f
            typeface = Typeface.DEFAULT_BOLD
            setTextColor(Color.WHITE)
            gravity = Gravity.CENTER
            setPadding(px(8), px(12), px(8), px(12))
            background = GradientDrawable().apply {
                setColor(Color.argb(200, 24, 28, 36))
                setStroke(px(1).coerceAtLeast(1), Color.argb(140, 255, 255, 255))
                val r = px(10).toFloat()
                cornerRadii = floatArrayOf(r, r, 0f, 0f, 0f, 0f, r, r)
            }
        }

        val headerCount = TextView(activity).apply {
            text = "0/${items.size}"
            textSize = 12f
            setTextColor(Color.parseColor("#90CAF9"))
        }

        val closeBtn = TextView(activity).apply {
            text = "✕"
            textSize = 16f
            typeface = Typeface.DEFAULT_BOLD
            setTextColor(Color.WHITE)
            setPadding(px(12), px(4), px(4), px(4))
        }

        val header = LinearLayout(activity).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            addView(
                TextView(activity).apply {
                    text = title
                    textSize = 13f
                    typeface = Typeface.DEFAULT_BOLD
                    setTextColor(Color.WHITE)
                },
                LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f),
            )
            addView(headerCount)
            addView(closeBtn)
        }

        val tint = ColorStateList.valueOf(Color.parseColor("#90CAF9"))
        val listBox = LinearLayout(activity).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(0, px(8), 0, 0)
        }
        for (item in items) {
            val cb = CheckBox(activity).apply {
                text = item
                textSize = 12.5f
                setTextColor(Color.WHITE)
                buttonTintList = tint
                setPadding(px(4), px(6), px(4), px(6))
                setOnCheckedChangeListener { _, checked ->
                    doneCount += if (checked) 1 else -1
                    setTextColor(if (checked) Color.parseColor("#8899AA") else Color.WHITE)
                    headerCount.text = "$doneCount/${items.size}"
                }
            }
            listBox.addView(cb)
        }

        val scroll = ScrollView(activity).apply {
            addView(listBox)
        }

        val drawer = LinearLayout(activity).apply {
            orientation = LinearLayout.VERTICAL
            isClickable = true
            setPadding(px(12), px(12), px(12), px(12))
            background = GradientDrawable().apply {
                setColor(Color.argb(225, 18, 22, 28))
                setStroke(px(1).coerceAtLeast(1), Color.argb(120, 255, 255, 255))
                val r = px(12).toFloat()
                cornerRadii = floatArrayOf(r, r, 0f, 0f, 0f, 0f, r, r)
            }
            addView(header)
            addView(
                scroll,
                LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT),
            )
            visibility = View.GONE
            translationX = drawerW.toFloat()
        }

        fun setOpen(show: Boolean) {
            if (open == show) return
            open = show
            if (show) {
                tab.visibility = View.GONE
                drawer.visibility = View.VISIBLE
                drawer.animate().translationX(0f).setDuration(180L).start()
            } else {
                drawer.animate().translationX(drawerW.toFloat()).setDuration(180L).withEndAction {
                    drawer.visibility = View.GONE
                    tab.visibility = View.VISIBLE
                }.start()
            }
        }

        tab.setOnClickListener { setOpen(true) }
        closeBtn.setOnClickListener { setOpen(false) }

        root.addView(
            tab,
            FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT).apply {
                gravity = Gravity.END or Gravity.CENTER_VERTICAL
            },
        )
        root.addView(
            drawer,
            FrameLayout.LayoutParams(drawerW, FrameLayout.LayoutParams.WRAP_CONTENT).apply {
                gravity = Gravity.END or Gravity.CENTER_VERTICAL
                topMargin = px(96)
                bottomMargin = px(120)
            },
        )
    }
}
