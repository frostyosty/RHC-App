package com.rockhard.blocker.ar

import com.google.ar.core.Camera
import com.google.ar.core.TrackingFailureReason
import com.google.ar.core.TrackingState
import kotlin.math.abs

/**
 * What to say when ARCore loses track. Each game passes its own wording: "Can you switch a light
 * on?" is right in a lounge and wrong in a park.
 */
class TrackingPhrases(
    val starting: String,
    val tooDark: String,
    val tooFast: String,
    val tooPlain: String,
    val noCamera: String,
    val searching: String,
    /** Shown instead of any other text while the phone is going up or down stairs. */
    val stairs: String = "Careful on the stairs",
)

object Tracking {
    /** Null while tracking; otherwise the game's line for what's wrong. */
    fun getHint(camera: Camera?, phrases: TrackingPhrases): String? {
        if (camera == null) return phrases.starting
        if (camera.trackingState == TrackingState.TRACKING) return null

        return when (camera.trackingFailureReason) {
            TrackingFailureReason.INSUFFICIENT_LIGHT -> phrases.tooDark
            TrackingFailureReason.EXCESSIVE_MOTION -> phrases.tooFast
            TrackingFailureReason.INSUFFICIENT_FEATURES -> phrases.tooPlain
            TrackingFailureReason.CAMERA_UNAVAILABLE -> phrases.noCamera
            else -> phrases.searching
        }
    }

    /** Like [getHint], but the stairs line wins while `stairs` is up (README rule 6: nothing else to read). */
    fun getHint(camera: Camera?, phrases: TrackingPhrases, stairs: StairsWatch): String? =
        if (stairs.onStairs) phrases.stairs else getHint(camera, phrases)
}

/**
 * Notices stairs: the phone going up or down faster than [CLIMB_SPEED] m/s,
 * on average over the last [WINDOW_S] seconds. Lifting the phone to look at
 * something is quicker and shorter than that, so it doesn't count. It stays
 * up for [HOLD_S] seconds after the climbing stops, so the line doesn't
 * flicker on a landing. Plain Kotlin; feed it every tracked frame.
 */
class StairsWatch {
    private val times = FloatArray(CAPACITY)
    private val heights = FloatArray(CAPACITY)
    private var count = 0
    private var head = 0
    private var lastClimbT = Float.NEGATIVE_INFINITY

    /** Whether the player seems to be on stairs now. */
    @Volatile var onStairs = false
        private set

    /** How many times stairs were noticed (for the debug report). */
    var flights = 0
        private set

    /** `t` in seconds (any monotonic clock), `y` the camera's height. */
    fun update(t: Float, y: Float) {
        times[head] = t
        heights[head] = y
        head = (head + 1) % CAPACITY
        if (count < CAPACITY) count++

        // The oldest sample still inside the window
        var oldest = -1
        for (i in 1..count) {
            val k = (head - i + CAPACITY) % CAPACITY
            if (t - times[k] > WINDOW_S) break
            oldest = k
        }
        val span = if (oldest < 0) 0f else t - times[oldest]
        val climbing = span >= WINDOW_S * 0.8f && abs(y - heights[oldest]) / span > CLIMB_SPEED
        if (climbing) {
            if (!onStairs) flights++
            lastClimbT = t
            onStairs = true
        } else if (t - lastClimbT > HOLD_S) {
            onStairs = false
        }
    }

    /** Tracking was lost or the session restarted: old heights mean nothing now. */
    fun reset() {
        count = 0
        head = 0
        onStairs = false
        lastClimbT = Float.NEGATIVE_INFINITY
    }

    companion object {
        /** Starting values from the plan (02); tune from the at-home test. */
        const val CLIMB_SPEED = 0.25f
        const val WINDOW_S = 1.0f
        const val HOLD_S = 1.5f
        private const val CAPACITY = 128 // a second and a bit at 60 fps, four at 30
    }
}
