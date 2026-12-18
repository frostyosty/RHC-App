package com.rockhard.blocker.homevisits

import android.animation.ObjectAnimator
import android.animation.ValueAnimator
import android.app.Activity
import android.graphics.Typeface
import android.os.Bundle
import android.view.Gravity
import android.view.View
import android.view.animation.AccelerateDecelerateInterpolator
import android.view.animation.DecelerateInterpolator
import android.widget.LinearLayout
import android.widget.TextView
import android.widget.Toast
import com.rockhard.blocker.AetherEngine
import com.rockhard.blocker.Elegance
import com.rockhard.blocker.MomentumEngine
import com.rockhard.blocker.ar.ArSession
import com.rockhard.blocker.ar.ArTier
import com.rockhard.blocker.ar.ArTierChecker
import com.rockhard.blocker.ar.CameraPermission
import com.rockhard.blocker.ar.TrackingPhrases
import com.rockhard.blocker.homevisits.ar.ArTestScreen

class HomevisitsActivity : Activity() {
    // What a visitor would say when the camera loses track, indoors
    private val phrases = TrackingPhrases(
        starting = "Just a moment while I find my feet...",
        tooDark = "It's a bit dark in here. Can you switch a light on?",
        tooFast = "Whoa, slow down!",
        tooPlain = "Point it at something with a bit more going on.",
        noCamera = "I can't see through the camera right now.",
        searching = "Have a slow look around...",
        stairs = "Careful on the stairs",
    )

    private var taps = 0

    private var arSession: ArSession? = null
    /** The AR test screen while it's open (seven taps on the title). */
    private var arScreen: ArTestScreen? = null
    /** The Play Store was opened for ARCore: try again when we come back. */
    private var waitingForInstall = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val prefs = getSharedPreferences("RHC_PREFS", MODE_PRIVATE)
        val closed = AetherEngine.closedReason(prefs)
        if (closed != null) {
            Toast.makeText(this, closed, Toast.LENGTH_LONG).show()
            finish()
            return
        }
        Elegance.crossFade(this)
        showPlaceholderScreen()
    }

    /** The welcome screen: script title, today's Momentum counting up, everything fading in. Seven taps opens the AR test. */
    private fun showPlaceholderScreen() {
        val dp = resources.displayMetrics.density
        val momentum = MomentumEngine.calculateCurrentMomentum(getSharedPreferences("RHC_PREFS", MODE_PRIVATE))
        val faces = Elegance.faces(this)

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            background = Elegance.backdrop()
            setPadding((32 * dp).toInt(), 0, (32 * dp).toInt(), 0)
            setOnClickListener {
                taps++
                if (taps >= 7) {
                    taps = 0
                    launchArDebugMode()
                }
            }
        }
        fun line(text: String, sizeSp: Float, face: Typeface, color: Int, topDp: Int = 0, spacing: Float = 0f) = TextView(this).apply {
            this.text = text
            textSize = sizeSp
            typeface = face
            letterSpacing = spacing
            setTextColor(color)
            gravity = Gravity.CENTER
            root.addView(this, LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT).apply { topMargin = (topDp * dp).toInt() })
        }

        line("WELCOME HOME", 14f, faces.label, Elegance.ROSE_GOLD, spacing = 0.35f)
        line("Homevisits", 64f, faces.script, Elegance.IVORY, topDp = 2)
        root.addView(View(this).apply { setBackgroundColor(Elegance.ROSE_GOLD); alpha = 0.6f },
            LinearLayout.LayoutParams((56 * dp).toInt(), (1 * dp).coerceAtLeast(1f).toInt()).apply { topMargin = (18 * dp).toInt(); bottomMargin = (22 * dp).toInt() })
        val count = line("0", 76f, faces.light, Elegance.IVORY)
        line(if (momentum == 1) "minute of Momentum today" else "minutes of Momentum today", 18f, faces.body, Elegance.MUTED, spacing = 0.03f)
        val visitor = line("Your first visitor is on the way.", 22f, faces.italic, Elegance.ROSE_GOLD, topDp = 44)

        setContentView(root)

        Elegance.reveal(root, stepMs = 140, startMs = 120)
        ValueAnimator.ofInt(0, momentum).apply {
            duration = 1400
            startDelay = 600
            interpolator = DecelerateInterpolator(2f)
            addUpdateListener { count.text = (it.animatedValue as Int).toString() }
        }.start()
        // The visitor line breathes gently once it has faded in
        breathing?.cancel()
        breathing = ObjectAnimator.ofFloat(visitor, View.ALPHA, 1f, 0.45f).apply {
            duration = 2600
            startDelay = 1900
            repeatCount = ValueAnimator.INFINITE
            repeatMode = ValueAnimator.REVERSE
            interpolator = AccelerateDecelerateInterpolator()
            start()
        }
    }
    private var breathing: ObjectAnimator? = null

    override fun finish() {
        super.finish()
        Elegance.crossFade(this)
    }

    /** Seven taps on the welcome screen: the camera first (past the Guardian), then what this phone can do. */
    private fun launchArDebugMode() {
        if (!CameraPermission.hasPermission(this)) {
            Toast.makeText(this, "We'll look through your camera. Nothing it sees is saved as a photo or leaves your phone.", Toast.LENGTH_LONG).show()
            CameraPermission.requestPermission(this)
            return
        }
        ArTierChecker.detect(this) { tier ->
            if (isFinishing || arScreen != null) return@detect
            if (tier == ArTier.NONE) showNotOnThisPhone(null) else startArSession(userRequestedInstall = true)
        }
    }

    private fun startArSession(userRequestedInstall: Boolean) {
        val session = arSession ?: ArSession(this).also { arSession = it }
        when (session.setup(userRequestedInstall)) {
            ArSession.Setup.INSTALLING -> { waitingForInstall = true; return }
            ArSession.Setup.FAILED -> { arSession = null; showNotOnThisPhone(session.lastError); return }
            ArSession.Setup.READY -> Unit
        }
        waitingForInstall = false
        breathing?.cancel()
        val screen = ArTestScreen(this, session, phrases) { closeArScreen() }
        arScreen = screen
        setContentView(screen.view)
        screen.resume()
    }

    private fun closeArScreen() {
        arScreen?.destroy()
        arScreen = null
        arSession = null
        taps = 0
        showPlaceholderScreen()
    }

    /** A kind screen for phones without ARCore (step 09's 2D visits will go here), with why when it's known. */
    private fun showNotOnThisPhone(why: String?) {
        val dp = resources.displayMetrics.density
        val faces = Elegance.faces(this)
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            background = Elegance.backdrop()
            setPadding((32 * dp).toInt(), 0, (32 * dp).toInt(), 0)
            setOnClickListener { taps = 0; showPlaceholderScreen() }
        }
        fun line(text: String, sizeSp: Float, face: Typeface, color: Int, topDp: Int = 0) = TextView(this).apply {
            this.text = text
            textSize = sizeSp
            typeface = face
            setTextColor(color)
            gravity = Gravity.CENTER
            root.addView(this, LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT).apply { topMargin = (topDp * dp).toInt() })
        }
        line("Not on this phone yet", 30f, faces.italic, Elegance.IVORY)
        line("Visits through the camera need Google Play Services for AR. Visits without the camera are coming.", 17f, faces.body, Elegance.MUTED, topDp = 18)
        if (why != null) line(why, 12f, faces.label, Elegance.MUTED, topDp = 18)
        line("Tap to go back", 14f, faces.label, Elegance.ROSE_GOLD, topDp = 36)
        setContentView(root)
        Elegance.reveal(root, stepMs = 120, startMs = 80)
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        if (requestCode == CameraPermission.REQUEST_CODE) {
            if (CameraPermission.onPermissionResult(this)) {
                launchArDebugMode()
            } else {
                Toast.makeText(this, "No worries, we'll do this another time.", Toast.LENGTH_SHORT).show()
                taps = 0
            }
        }
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
    }

    override fun onResume() {
        super.onResume()
        // Back from the Play Store: finish the install, or hear that it was declined
        if (waitingForInstall && arScreen == null) startArSession(userRequestedInstall = false)
        arScreen?.resume()
    }

    override fun onPause() {
        super.onPause()
        arScreen?.pause()
    }

    override fun onDestroy() {
        super.onDestroy()
        breathing?.cancel()
        arScreen?.destroy()
        arScreen = null
    }
}
