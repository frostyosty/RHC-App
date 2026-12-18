package com.rockhard.blocker.ar

import android.app.Activity
import com.google.ar.core.ArCoreApk
import com.google.ar.core.CameraConfig
import com.google.ar.core.CameraConfigFilter
import com.google.ar.core.Config
import com.google.ar.core.Session
import java.util.EnumSet

class ArSession(private val activity: Activity) {
    var session: Session? = null
        private set

    var tier: ArTier = ArTier.NONE
        private set

    /** Whether depth is switched on in this session (FULL phones). */
    val depthOn: Boolean get() = tier == ArTier.FULL

    /** Why the last [setup] failed, in plain words, for the debug screen and its report. */
    var lastError: String? = null
        private set

    enum class Setup {
        /** The session exists; resume it with the activity. */
        READY,
        /** The Play Store was opened to install or update ARCore: call [setup] again from onResume. */
        INSTALLING,
        /** No session ([lastError] says why). */
        FAILED,
    }

    /**
     * Makes the session. The first call may send the player to the Play Store
     * for "Google Play Services for AR" (INSTALLING); call again with
     * `userRequestedInstall = false` when the activity resumes, which either
     * finishes the job or reports that the install was declined.
     */
    fun setup(userRequestedInstall: Boolean = true): Setup {
        lastError = null
        try {
            if (ArCoreApk.getInstance().requestInstall(activity, userRequestedInstall) == ArCoreApk.InstallStatus.INSTALL_REQUESTED) {
                return Setup.INSTALLING
            }

            val s = Session(activity)
            val config = Config(s)
            config.planeFindingMode = Config.PlaneFindingMode.HORIZONTAL_AND_VERTICAL
            config.lightEstimationMode = Config.LightEstimationMode.AMBIENT_INTENSITY
            config.instantPlacementMode = Config.InstantPlacementMode.LOCAL_Y_UP
            config.focusMode = Config.FocusMode.AUTO

            // Lock to 30 fps to save battery and reduce heat
            val filter = CameraConfigFilter(s)
            filter.targetFps = EnumSet.of(CameraConfig.TargetFps.TARGET_FPS_30)
            // Only ever the camera and image size ARCore picked itself, at 30 fps: on a
            // phone with several back cameras another config can be a lens whose
            // calibration doesn't match, which throws ARCore's sense of a metre out.
            val default = s.cameraConfig
            s.getSupportedCameraConfigs(filter).firstOrNull {
                it.cameraId == default.cameraId && it.imageSize == default.imageSize && it.textureSize == default.textureSize
            }?.let { s.cameraConfig = it }

            if (s.isDepthModeSupported(Config.DepthMode.AUTOMATIC)) {
                config.depthMode = Config.DepthMode.AUTOMATIC
                tier = ArTier.FULL
            } else {
                tier = ArTier.BASIC
            }

            s.configure(config)
            session = s
            return Setup.READY
        } catch (e: Exception) {
            // UnavailableUserDeclinedInstallationException, UnavailableDeviceNotCompatibleException,
            // a camera another app holds, ...: the class name says which
            lastError = e.javaClass.simpleName + (e.message?.let { ": $it" } ?: "")
            tier = ArTier.NONE
            return Setup.FAILED
        }
    }

    /** Whether the session is running (resumed and not paused since). */
    var running = false
        private set

    /**
     * Starts the camera. Safe to call twice (a screen opened while the activity
     * is already resumed, then onResume after a permission prompt). False when
     * the camera couldn't be had ([lastError] says why).
     */
    fun resume(): Boolean {
        val s = session ?: return false
        if (running) return true
        return try {
            s.resume()
            running = true
            true
        } catch (e: Exception) {
            lastError = e.javaClass.simpleName + (e.message?.let { ": $it" } ?: "")
            false
        }
    }

    fun pause() {
        if (!running) return
        session?.pause()
        running = false
    }

    fun destroy() {
        pause()
        session?.close()
        session = null
    }
}
