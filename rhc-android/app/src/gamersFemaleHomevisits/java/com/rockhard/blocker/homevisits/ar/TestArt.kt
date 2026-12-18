package com.rockhard.blocker.homevisits.ar

import android.graphics.Bitmap
import android.graphics.Color
import kotlin.math.abs
import kotlin.math.sqrt

/**
 * Stand-in pictures for the AR test screen, a few dozen pixels each and drawn
 * crisp by the kit, so the quads can be tried before autogen draws the real
 * parcel and "Harbour at dusk" (art.md, step 04). Not for the game itself.
 */
object TestArt {
    /** A parcel in brown paper and string, seen from the front: 24 × 20. */
    val parcel: Bitmap by lazy {
        val w = 24; val h = 20
        val paper = Color.rgb(176, 128, 80); val dark = Color.rgb(132, 92, 56); val light = Color.rgb(206, 160, 110)
        val string = Color.rgb(236, 226, 200)
        pixels(w, h) { x, y ->
            when {
                y < 4 && (x < 1 || x > w - 2) -> 0 // the lid's corners, a little rounded
                y == 3 -> dark                     // the lid's edge
                x == w / 2 || x == w / 2 - 1 -> string
                y == 9 || y == 10 -> string
                x < 2 || y > h - 3 -> dark         // shade on the side and bottom
                y < 3 -> light
                else -> paper
            }
        }
    }

    /** A small harbour at dusk in a gold frame: 32 × 24. */
    val painting: Bitmap by lazy {
        val w = 32; val h = 24
        val frame = Color.rgb(196, 152, 64); val frameDark = Color.rgb(140, 102, 40)
        pixels(w, h) { x, y ->
            when {
                x < 2 || y < 2 || x > w - 3 || y > h - 3 -> if (x == 0 || y == h - 1 || x == w - 1 || y == 0) frameDark else frame
                y < 7 -> Color.rgb(120 + y * 12, 80 + y * 6, 140 - y * 6) // dusk: violet to orange
                y < 9 && abs(x - 22) < 3 -> Color.rgb(250, 200, 110)     // the sun, low
                y < 12 && x < 14 - (y - 9) * 2 -> Color.rgb(64, 72, 60)   // a headland
                y < 12 -> Color.rgb(232, 150, 90)                          // the glow on the horizon
                y == 14 && x in 10..15 -> Color.rgb(240, 236, 220)        // a little boat
                y == 13 && x == 12 -> Color.rgb(240, 236, 220)
                (x + y) % 5 == 0 -> Color.rgb(70, 92, 140)                // ripples
                else -> Color.rgb(46, 62, 108)                            // the harbour
            }
        }
    }

    /** A glowing ring for tap targets (a floor decal): 32 × 32, white, tinted by nothing. */
    val ring: Bitmap by lazy {
        pixels(32, 32) { x, y ->
            val d = sqrt(((x - 15.5f) * (x - 15.5f) + (y - 15.5f) * (y - 15.5f)))
            val a = (1f - abs(d - 12f) / 3f).coerceIn(0f, 1f)
            Color.argb((a * 220).toInt(), 255, 236, 200)
        }
    }

    private fun pixels(w: Int, h: Int, color: (Int, Int) -> Int): Bitmap {
        val px = IntArray(w * h) { color(it % w, it / w) }
        return Bitmap.createBitmap(px, w, h, Bitmap.Config.ARGB_8888)
    }
}
