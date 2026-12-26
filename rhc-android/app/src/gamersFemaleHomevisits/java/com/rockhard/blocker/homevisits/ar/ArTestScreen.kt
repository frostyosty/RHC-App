package com.rockhard.blocker.homevisits.ar

import android.app.Activity
import android.content.Intent
import android.content.IntentFilter
import android.graphics.Color
import android.opengl.GLSurfaceView
import android.os.BatteryManager
import android.os.Handler
import android.os.Looper
import android.view.GestureDetector
import android.view.Gravity
import android.view.MotionEvent
import android.view.View
import android.widget.Button
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.TextView
import android.widget.Toast
import com.google.ar.core.Frame
import com.google.ar.core.LightEstimate
import com.google.ar.core.TrackingState
import com.rockhard.blocker.ar.ArRenderer
import com.rockhard.blocker.ar.ArSession
import com.rockhard.blocker.ar.Facing
import com.rockhard.blocker.ar.FigureAssets
import com.rockhard.blocker.ar.HitSource
import com.rockhard.blocker.ar.QuadKind
import com.rockhard.blocker.ar.SurfaceHit
import com.rockhard.blocker.ar.Surfaces
import com.rockhard.blocker.ar.Tracking
import com.rockhard.blocker.ar.TrackingPhrases
import com.rockhard.blocker.homevisits.house.SurfaceHeights
import com.rockhard.blocker.homevisits.house.SurfaceKind
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.sin

/**
 * The hidden AR test screen (Homevisits 02): the camera with the planes found
 * outlined, a HUD of what the game sees, and taps that drop things where they
 * land so you can walk away and check they stay put:
 *
 * - the floor (or a lawn): the test figure, facing you;
 * - a seat, table or bench: the parcel, on a glowing ring;
 * - a wall: the painting, flat on it;
 * - a long press: the painting by Instant Placement a step ahead, the last
 *   resort for plain walls.
 *
 * [Export report] shares numbers only (ArReport), never pictures.
 */
class ArTestScreen(
    private val activity: Activity,
    private val arSession: ArSession,
    private val phrases: TrackingPhrases,
    private val onExit: () -> Unit,
) {
    val renderer = ArRenderer(arSession)
    private val report = ArReport(activity)
    private val glView: GLSurfaceView
    private val hud: TextView
    val view: View

    // The test figure: "figures/test.glb" once imported (tools/figures), the blocky mannequin until then
    @Volatile private var testFigure: FigureAssets.Loaded? = null
    private var moveIndex = 0

    // Written on the GL thread each frame, read by the HUD
    @Volatile private var hint: String? = phrases.starting
    @Volatile private var lostReason: String? = "starting"
    @Volatile private var lightIntensity = Float.NaN

    private val hudHandler = Handler(Looper.getMainLooper())
    private val hudTick = object : Runnable {
        override fun run() {
            updateHud()
            hudHandler.postDelayed(this, 500)
        }
    }

    init {
        report.tier = arSession.tier.name
        report.depthOn = arSession.depthOn
        val root = FrameLayout(activity)
        val gestures = GestureDetector(activity, object : GestureDetector.SimpleOnGestureListener() {
            override fun onDown(e: MotionEvent) = true
            override fun onSingleTapUp(e: MotionEvent): Boolean { tap(e.x, e.y); return true }
            override fun onLongPress(e: MotionEvent) { instantPainting(e.x, e.y) }
        })
        glView = GLSurfaceView(activity).apply {
            preserveEGLContextOnPause = true
            setEGLContextClientVersion(3) // the figures and pictures need GLES 3
            setEGLConfigChooser(8, 8, 8, 8, 16, 0)
            setRenderer(renderer)
            renderMode = GLSurfaceView.RENDERMODE_CONTINUOUSLY
            setOnTouchListener { _, e -> gestures.onTouchEvent(e) }
        }
        renderer.showPlanes = true
        renderer.onFrame = { frame, camera ->
            val tracking = camera.trackingState == TrackingState.TRACKING
            hint = Tracking.getHint(camera, phrases, renderer.stairs)
            lostReason = if (tracking) null else camera.trackingFailureReason.name.lowercase()
            val estimate = frame.lightEstimate
            lightIntensity = if (estimate.state == LightEstimate.State.VALID) estimate.pixelIntensity else Float.NaN
        }
        root.addView(glView)

        hud = TextView(activity).apply {
            setTextColor(Color.GREEN)
            textSize = 13f
            setPadding(32, 64, 32, 32)
            setShadowLayer(3f, 1f, 1f, Color.BLACK)
        }
        root.addView(hud, FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT))

        fun button(label: String, onClick: () -> Unit) = Button(activity).apply {
            text = label
            textSize = 12f
            setOnClickListener { onClick() }
        }
        val row1 = LinearLayout(activity).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_HORIZONTAL
            addView(button("Next move") { nextMove() })
            addView(button("Planes") { renderer.showPlanes = !renderer.showPlanes })
            addView(button("Clear") { clear() })
        }
        val row2 = LinearLayout(activity).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_HORIZONTAL
            addView(button("Export report") { share() })
            addView(button("Exit") { onExit() }.apply {
                setBackgroundColor(Color.parseColor("#D32F2F"))
                setTextColor(Color.WHITE)
            })
        }
        val buttons = LinearLayout(activity).apply {
            orientation = LinearLayout.VERTICAL
            addView(row1)
            addView(row2)
        }
        root.addView(buttons, FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT).apply {
            gravity = Gravity.BOTTOM or Gravity.CENTER_HORIZONTAL
            bottomMargin = 64
        })
        ArChecklist.attach(activity, root)
        view = root

        Thread { testFigure = FigureAssets.load(activity.applicationContext, "test") }.start()
    }

    /** With the activity's onResume, and once when the screen opens. */
    fun resume() {
        if (!arSession.resume()) {
            Toast.makeText(activity, "The camera's busy: ${arSession.lastError ?: "try again"}", Toast.LENGTH_LONG).show()
            report.setupError = arSession.lastError
        }
        glView.onResume()
        hudHandler.removeCallbacks(hudTick)
        hudHandler.post(hudTick)
    }

    fun pause() {
        hudHandler.removeCallbacks(hudTick)
        glView.onPause()
        arSession.pause()
    }

    fun destroy() {
        pause()
        renderer.onFrame = null
        arSession.destroy()
    }

    // ---- What a tap does ----

    private fun tap(x: Float, y: Float) {
        renderer.queue { frame, _ ->
            val hit = Surfaces.hit(frame, x, y)
            if (hit == null) {
                report.tap("nothing", null)
                toast("Nothing found there yet. Hold and press for a guess.")
                return@queue
            }
            val kind = kindOf(hit)
            report.tap(hit.source.name, kind)
            when {
                hit.facing == Facing.WALL -> hangPainting(frame, hit, "Wall (${hit.source.name.lowercase()})")
                hit.facing == Facing.DOWN -> toast("That faces down (a ceiling or under a table)")
                kind == SurfaceKind.FLOOR || (kind == null && renderer.floorY.isNaN()) -> standFigure(frame, hit)
                else -> dropParcel(hit, kind)
            }
        }
    }

    /** The surface's kind by its height over the floor, as the game will judge it. */
    private fun kindOf(hit: SurfaceHit): SurfaceKind? {
        val floor = renderer.floorY
        val above = if (floor.isNaN()) null else hit.y - floor
        return SurfaceHeights.kindOf(hit.facing == Facing.UP, hit.facing == Facing.WALL, above)
    }

    /**
     * The test figure on the floor, turned to face the phone, 1.6 m tall,
     * doing the current move. A tap nearer than [MIN_DROP_M] along the floor
     * puts them that far away instead, in the same direction, so nobody
     * appears in your face.
     */
    private fun standFigure(frame: Frame, hit: SurfaceHit) {
        val loaded = testFigure ?: return toast("The figure's still loading")
        val cam = frame.camera.pose
        val dx = hit.pose.tx() - cam.tx()
        val dz = hit.pose.tz() - cam.tz()
        val along = Math.hypot(dx.toDouble(), dz.toDouble()).toFloat()
        val anchor = if (along >= MIN_DROP_M || along < 0.01f) hit.uprightAnchor() else {
            val k = MIN_DROP_M / along
            hit.uprightAnchorAt(cam.tx() + dx * k, cam.tz() + dz * k)
        }
        val feet = anchor.pose
        val yaw = atan2(cam.tx() - feet.tx(), cam.tz() - feet.tz())
        val placed = renderer.place(loaded.figure, anchor, yaw, 1.6f)
        loaded.clips.getOrNull(moveIndex)?.let { placed.play(it, fadeS = 0f) }
        report.figuresPlaced++
    }

    /** The parcel on a seat, table or bench (or any upward surface), on a pulsing ring like a tap target. */
    private fun dropParcel(hit: SurfaceHit, kind: SurfaceKind?) {
        val anchor = hit.uprightAnchor()
        renderer.placeQuad(TestArt.ring, hit.uprightAnchor(), QuadKind.DECAL, 0.5f, 0.5f).apply { pulse = true }
        renderer.placeQuad(TestArt.parcel, anchor, QuadKind.BILLBOARD, 0.36f, 0.3f).apply { bounce = 0.02f }
        report.picturesPlaced++
        val above = renderer.floorY.let { if (it.isNaN()) "" else String.format(" (%.2f m up)", hit.y - it) }
        toast((kind?.name?.lowercase()?.replaceFirstChar { it.uppercase() } ?: "Something") + above)
    }

    /** The painting flat on the wall, facing out of it towards the phone, centred where it was tapped. */
    private fun hangPainting(frame: Frame, hit: SurfaceHit, label: String) {
        val cam = frame.camera.pose
        var yaw = hit.wallYaw()
        // A normal can point into the wall; turn it to face the side the phone is on
        if (sin(yaw) * (cam.tx() - hit.pose.tx()) + cos(yaw) * (cam.tz() - hit.pose.tz()) < 0f) yaw += Math.PI.toFloat()
        renderer.placeQuad(TestArt.painting, hit.uprightAnchor(), QuadKind.WALL, 0.6f, 0.45f, yaw)
        report.picturesPlaced++
        toast(label)
    }

    /** Long press: Instant Placement a step ahead (1 m), assuming a wall that faces the phone. */
    private fun instantPainting(x: Float, y: Float) {
        renderer.queue { frame, _ ->
            val hit = Surfaces.instant(frame, x, y, 1.0f, Facing.WALL)
            if (hit == null) {
                report.tap("nothing", null)
                return@queue toast("No guess yet: move the phone about a bit")
            }
            report.tap(HitSource.INSTANT.name, SurfaceKind.WALL)
            val cam = frame.camera.pose
            val yaw = atan2(cam.tx() - hit.pose.tx(), cam.tz() - hit.pose.tz())
            renderer.placeQuad(TestArt.painting, hit.uprightAnchor(), QuadKind.WALL, 0.6f, 0.45f, yaw)
            report.picturesPlaced++
            toast("Instant Placement, 1 m ahead")
        }
    }

    private fun nextMove() {
        val loaded = testFigure ?: return
        if (loaded.clips.isEmpty()) return
        moveIndex = (moveIndex + 1) % loaded.clips.size
        val clip = loaded.clips[moveIndex]
        renderer.queue { _, _ -> renderer.placed.forEach { it.play(clip) } }
    }

    private fun clear() {
        renderer.queue { _, _ ->
            renderer.placed.toList().forEach(renderer::remove)
            renderer.placedQuads.toList().forEach(renderer::remove)
        }
    }

    private fun share() {
        report.stairsFlights = renderer.stairs.flights
        val send = Intent(Intent.ACTION_SEND).apply {
            type = "text/plain"
            putExtra(Intent.EXTRA_SUBJECT, "Homevisits AR test report")
            putExtra(Intent.EXTRA_TEXT, report.toJson())
        }
        activity.startActivity(Intent.createChooser(send, "Send the AR report"))
    }

    private fun toast(text: String) {
        activity.runOnUiThread { Toast.makeText(activity, text, Toast.LENGTH_SHORT).show() }
    }

    // ---- The HUD ----

    private fun planesByKind(): Map<String, Int> {
        val floor = renderer.floorY
        val counts = linkedMapOf("floor" to 0, "seat" to 0, "table" to 0, "bench" to 0, "wall" to 0, "other" to 0)
        for (p in renderer.planes) {
            val kind = when (p.facing) {
                Facing.WALL -> SurfaceKind.WALL
                Facing.DOWN -> null
                Facing.UP -> if (floor.isNaN()) null else SurfaceHeights.upward(p.y - floor)
            }
            val key = kind?.name?.lowercase() ?: "other"
            counts[key] = (counts[key] ?: 0) + 1
        }
        return counts
    }

    private fun updateHud() {
        val battery = activity.registerReceiver(null, IntentFilter(Intent.ACTION_BATTERY_CHANGED))
        val level = battery?.getIntExtra(BatteryManager.EXTRA_LEVEL, -1) ?: -1
        val scale = battery?.getIntExtra(BatteryManager.EXTRA_SCALE, -1) ?: -1
        val pct = if (level >= 0 && scale > 0) level * 100 / scale else -1
        val temp = battery?.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, Int.MIN_VALUE)?.takeIf { it != Int.MIN_VALUE }?.div(10f) ?: Float.NaN

        val floor = renderer.floorY
        val camY = renderer.cameraY
        val phoneAbove = if (floor.isNaN() || camY.isNaN()) Float.NaN else camY - floor
        val kinds = planesByKind()
        report.sample(lostReason, renderer.fps, kinds, phoneAbove, lightIntensity, pct, temp)

        fun m(v: Float) = if (v.isNaN()) "-" else String.format("%.2f m", v)
        val loaded = testFigure
        hud.text = """
            Tier ${arSession.tier.name} · ${renderer.fps} fps · depth ${if (arSession.depthOn) "on" else "off"}
            ${hint ?: "Tracking"}${if (renderer.stairs.onStairs) " (stairs)" else ""}
            Planes ${renderer.planesCount}: ${kinds.entries.joinToString(" · ") { "${it.key} ${it.value}" }}
            Floor ${m(floor)} · phone ${m(phoneAbove)} above it
            Figures ${renderer.figureCount} (${loaded?.let { if (it.isMannequin) "mannequin" else "test.glb" } ?: "loading"}, ${loaded?.clips?.getOrNull(moveIndex)?.name ?: "-"}) · pictures ${renderer.quadCount}
            Phone above feet ${m(renderer.phoneAboveFeet)} · figure ${m(renderer.figureDistance)} away
            Light ${if (lightIntensity.isNaN()) "-" else String.format("%.2f", lightIntensity)} · batt $pct% · ${if (temp.isNaN()) "-" else "$temp°C"}
        """.trimIndent()
    }

    companion object {
        /** How near the phone, along the floor, a tapped-in figure may stand (metres). */
        private const val MIN_DROP_M = 1.6f
    }
}
