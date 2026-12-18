package com.rockhard.blocker.ar

import android.graphics.Bitmap
import android.opengl.GLES20
import android.opengl.GLSurfaceView
import com.google.ar.core.Anchor
import com.google.ar.core.Camera
import com.google.ar.core.Frame
import com.google.ar.core.LightEstimate
import com.google.ar.core.Session
import com.google.ar.core.TrackingState
import com.rockhard.blocker.figure.Figure
import java.util.concurrent.ConcurrentLinkedQueue
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

/**
 * Draws the camera and, over it, the placed figures and pictures (and, for
 * debug screens, the planes found). The GLSurfaceView must ask for GLES 3
 * (`setEGLContextClientVersion(3)`).
 */
class ArRenderer(private val arSession: ArSession) : GLSurfaceView.Renderer {
    private val backgroundRenderer = BackgroundRenderer()
    private val figureRenderer = FigureRenderer()
    private val quadRenderer = QuadRenderer()
    private val planeRenderer = PlaneRenderer()
    private val tasks = ConcurrentLinkedQueue<(Frame, Session) -> Unit>()
    private val figures = ArrayList<PlacedFigure>()
    private val quads = ArrayList<PlacedQuad>()
    private val view = FloatArray(16)
    private val proj = FloatArray(16)
    private val light = floatArrayOf(1f, 1f, 1f, 0.466f)

    /** Notices stairs from the camera's height; read `stairs.onStairs` from any thread. */
    val stairs = StairsWatch()

    /**
     * Called on the GL thread every frame, after queued tasks and before
     * drawing, with the frame and its camera: where a game reads the pose and
     * tracking state for its own records (Homevisits' observations).
     */
    @Volatile var onFrame: ((Frame, Camera) -> Unit)? = null

    /** Whether to outline the planes found (debug screens). */
    @Volatile var showPlanes = false

    @Volatile var lastFrame: Frame? = null
        private set
    @Volatile var fps = 0
        private set
    @Volatile var planesCount = 0
        private set
    /** The planes tracked now, refreshed once a second. Read from any thread. */
    @Volatile var planes: List<PlaneInfo> = emptyList()
        private set
    /** The floor's height in the session (NaN until found; see [Surfaces.floorY]), refreshed once a second. */
    @Volatile var floorY = Float.NaN
        private set
    /** The camera's height in the session, updated every tracked frame. */
    @Volatile var cameraY = Float.NaN
        private set
    /** How many figures are placed; read from any thread. */
    @Volatile var figureCount = 0
        private set
    /** How many pictures are placed; read from any thread. */
    @Volatile var quadCount = 0
        private set
    /**
     * For checking ARCore's scale against a tape measure: the phone's height
     * above the newest figure's feet and how far it is along the floor, metres
     * (NaN with no figure). Read from any thread.
     */
    @Volatile var phoneAboveFeet = Float.NaN
        private set
    @Volatile var figureDistance = Float.NaN
        private set

    private var firstFrameNs = 0L
    private var frameCounter = 0
    private var lastFpsTime = System.currentTimeMillis()

    /**
     * Runs `task` on the GL thread with the next frame, after the session has
     * updated. Hit tests, anchors and placing or changing figures and pictures go through here.
     */
    fun queue(task: (Frame, Session) -> Unit) {
        tasks.add(task)
    }

    /** Stands a figure at an anchor (call from a queued task). */
    fun place(figure: Figure, anchor: Anchor, yaw: Float, height: Float): PlacedFigure =
        PlacedFigure(figure, anchor, yaw, height).also { figures.add(it); figureCount = figures.size }

    /** Takes a figure away and lets go of its anchor (call from a queued task). */
    fun remove(placed: PlacedFigure) {
        if (figures.remove(placed)) placed.anchor.detach()
        figureCount = figures.size
    }

    /** The figures standing now (read it from a queued task). */
    val placed: List<PlacedFigure> get() = figures

    /** Puts a picture in the room at an anchor (call from a queued task). Sizes in metres. */
    fun placeQuad(image: Bitmap, anchor: Anchor, kind: QuadKind, width: Float, height: Float, yaw: Float = 0f): PlacedQuad =
        PlacedQuad(anchor, kind, image, width, height, yaw).also { quads.add(it); quadCount = quads.size }

    /** Takes a picture away and lets go of its anchor (call from a queued task). */
    fun remove(quad: PlacedQuad) {
        if (quads.remove(quad)) {
            quad.anchor.detach()
            if (quads.none { it.image === quad.image }) quadRenderer.forget(quad.image)
        }
        quadCount = quads.size
    }

    /** The pictures in the room now (read it from a queued task). */
    val placedQuads: List<PlacedQuad> get() = quads

    override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
        GLES20.glClearColor(0.1f, 0.1f, 0.1f, 1.0f)
        backgroundRenderer.createOnGlThread()
        figureRenderer.createOnGlThread()
        quadRenderer.createOnGlThread()
        planeRenderer.createOnGlThread()
        arSession.session?.setCameraTextureName(backgroundRenderer.textureId)
    }

    override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
        GLES20.glViewport(0, 0, width, height)
        arSession.session?.setDisplayGeometry(0, width, height)
    }

    override fun onDrawFrame(gl: GL10?) {
        GLES20.glClear(GLES20.GL_COLOR_BUFFER_BIT or GLES20.GL_DEPTH_BUFFER_BIT)
        val session = arSession.session ?: return

        try {
            session.setCameraTextureName(backgroundRenderer.textureId)
            val frame = session.update()
            lastFrame = frame

            val camera = frame.camera

            // Draw camera background
            backgroundRenderer.draw(frame)

            while (true) {
                val task = tasks.poll() ?: break
                task(frame, session)
            }
            onFrame?.invoke(frame, camera)

            if (camera.trackingState == TrackingState.TRACKING) {
                val cam = camera.pose
                cameraY = cam.ty()
                // Seconds since this renderer's first frame: since boot, a Float would be too coarse after a few days
                if (firstFrameNs == 0L) firstFrameNs = frame.timestamp
                stairs.update((frame.timestamp - firstFrameNs) / 1e9f, cam.ty())

                camera.getViewMatrix(view, 0)
                camera.getProjectionMatrix(proj, 0, 0.05f, 50f)
                val estimate = frame.lightEstimate
                if (estimate.state == LightEstimate.State.VALID) estimate.getColorCorrection(light, 0)
                if (showPlanes) planeRenderer.draw(session, view, proj)
                figureRenderer.draw(figures, view, proj, light)
                quadRenderer.draw(quads, view, proj, cam.tx(), cam.ty(), cam.tz(), light)

                val feet = figures.lastOrNull()?.anchor?.pose
                phoneAboveFeet = if (feet == null) Float.NaN else cam.ty() - feet.ty()
                figureDistance = if (feet == null) Float.NaN else
                    Math.hypot((cam.tx() - feet.tx()).toDouble(), (cam.tz() - feet.tz()).toDouble()).toFloat()
            } else {
                stairs.reset()
            }

            // Calculate metrics for HUD
            frameCounter++
            val now = System.currentTimeMillis()
            if (now - lastFpsTime >= 1000) {
                fps = frameCounter
                frameCounter = 0
                lastFpsTime = now

                val found = Surfaces.planes(session)
                planes = found
                planesCount = found.size
                if (!cameraY.isNaN()) {
                    val floor = Surfaces.floorY(found, cameraY)
                    // Keep the last floor while it's out of sight; a lower one replaces it
                    if (!floor.isNaN() && (floorY.isNaN() || floor < floorY || cameraY - floorY > 2.4f)) floorY = floor
                }
            }

        } catch (e: Exception) {
            // Ignore AR update exceptions on GL thread
        }
    }
}
