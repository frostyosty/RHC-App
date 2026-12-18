package com.rockhard.blocker.ar

import android.content.Context
import android.os.Handler
import android.os.Looper
import com.google.ar.core.ArCoreApk

enum class ArTier { FULL, BASIC, NONE }

object ArTierChecker {
    /**
     * What this phone can do right now. ARCore may still be checking in the
     * background ("transient"), which reads as NONE here: use the callback form
     * to wait for a real answer. A phone that can run ARCore but hasn't got it
     * (or has an old one) is BASIC: [ArSession.setup] installs it.
     */
    fun detect(context: Context): ArTier {
        val availability = ArCoreApk.getInstance().checkAvailability(context)
        if (availability.isTransient) return ArTier.NONE
        // FULL is decided in ArSession, once a session can say whether depth is supported
        return if (availability.isSupported) ArTier.BASIC else ArTier.NONE
    }

    /**
     * Asks again every [RETRY_MS] while ARCore is still checking, for up to
     * [WAIT_MS], then calls `done` on the main thread. NONE then means the phone
     * really can't (or ARCore never answered).
     */
    fun detect(context: Context, done: (ArTier) -> Unit) {
        val app = context.applicationContext
        val handler = Handler(Looper.getMainLooper())
        val started = System.currentTimeMillis()
        handler.post(object : Runnable {
            override fun run() {
                val availability = ArCoreApk.getInstance().checkAvailability(app)
                if (availability.isTransient && System.currentTimeMillis() - started < WAIT_MS) {
                    handler.postDelayed(this, RETRY_MS)
                } else done(detect(app))
            }
        })
    }

    private const val RETRY_MS = 200L
    private const val WAIT_MS = 3000L
}
