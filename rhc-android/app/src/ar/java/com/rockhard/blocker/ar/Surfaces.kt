package com.rockhard.blocker.ar

import com.google.ar.core.Anchor
import com.google.ar.core.DepthPoint
import com.google.ar.core.Frame
import com.google.ar.core.HitResult
import com.google.ar.core.Plane
import com.google.ar.core.Point
import com.google.ar.core.Pose
import com.google.ar.core.Session
import com.google.ar.core.TrackingState
import kotlin.math.abs

/** Which way a surface faces. What it is (a floor, a bench, a park lawn) is the game's to decide, e.g. by height. */
enum class Facing { UP, DOWN, WALL }

/** What a hit landed on, most trusted first. */
enum class HitSource {
    /** A plane ARCore found, inside its outline. Anchors on it follow the plane as ARCore refines it. */
    PLANE,
    /** The depth image (FULL phones): finds plain walls that have no plane yet. */
    DEPTH,
    /** A feature point with a surface normal (door frames, switches and pictures give points). */
    POINT,
    /** Instant Placement: a guess at a distance, firmed up as ARCore learns more. */
    INSTANT,
}

/** A tap that landed on something: which way it faces and its height in the session's world space. */
data class SurfaceHit(
    val facing: Facing,
    val y: Float,
    val source: HitSource,
    val result: HitResult,
) {
    val pose: Pose get() = result.hitPose
    val isDepth: Boolean get() = source == HitSource.DEPTH

    /** An anchor at the hit, kept upright (no tilt or turn), that moves with what was hit as ARCore refines it. */
    fun uprightAnchor(): Anchor =
        result.trackable.createAnchor(Pose.makeTranslation(pose.tx(), pose.ty(), pose.tz()))

    /** Like [uprightAnchor], but moved along the floor to (x, z), at the hit's height and on the same plane. */
    fun uprightAnchorAt(x: Float, z: Float): Anchor =
        result.trackable.createAnchor(Pose.makeTranslation(x, pose.ty(), z))

    /**
     * On a wall: the yaw that faces out of it (towards the room), in the
     * figures' convention (something at yaw faces (sin yaw, 0, cos yaw)).
     * Uses the wall's normal, so it doesn't depend on where the phone stood.
     */
    fun wallYaw(): Float {
        // A vertical plane's Y axis is its normal; so is a depth or feature point's.
        val n = pose.yAxis
        return kotlin.math.atan2(n[0], n[2])
    }
}

/** A plane ARCore is tracking, summed up for HUDs and for finding the floor. */
data class PlaneInfo(val facing: Facing, val y: Float, val area: Float)

object Surfaces {
    /**
     * What a tap at (x, y) on the screen landed on: a found plane if there is
     * one, then (for plain walls, which ARCore finds late or never) the depth
     * image, then a feature point with a normal. Null when nothing was hit.
     * Instant Placement is separate ([instant]): it always "hits", so only a
     * beat that has run out of better ideas should use it.
     */
    fun hit(frame: Frame, x: Float, y: Float): SurfaceHit? {
        var depth: SurfaceHit? = null
        var point: SurfaceHit? = null
        // ARCore sorts hits nearest first; take the nearest of each source
        for (hit in frame.hitTest(x, y)) {
            when (val t = hit.trackable) {
                is Plane -> if (t.trackingState == TrackingState.TRACKING && t.isPoseInPolygon(hit.hitPose)) {
                    val facing = when (t.type) {
                        Plane.Type.VERTICAL -> Facing.WALL
                        Plane.Type.HORIZONTAL_DOWNWARD_FACING -> Facing.DOWN
                        else -> Facing.UP
                    }
                    return SurfaceHit(facing, hit.hitPose.ty(), HitSource.PLANE, hit)
                }
                is DepthPoint -> if (depth == null) {
                    depth = facingOf(hit.hitPose)?.let { SurfaceHit(it, hit.hitPose.ty(), HitSource.DEPTH, hit) }
                }
                is Point -> if (point == null && t.orientationMode == Point.OrientationMode.ESTIMATED_SURFACE_NORMAL) {
                    point = facingOf(hit.hitPose)?.let { SurfaceHit(it, hit.hitPose.ty(), HitSource.POINT, hit) }
                }
            }
        }
        return depth ?: point
    }

    /**
     * Instant Placement at `distance` metres along the tap (arm's length is
     * about 0.6; a step back from a wall about 1.0). `facing` is what the beat
     * assumes it is, since a guess has no normal yet: for a wall, the caller
     * turns it to face the camera.
     */
    fun instant(frame: Frame, x: Float, y: Float, distance: Float, facing: Facing): SurfaceHit? {
        val hit = frame.hitTestInstantPlacement(x, y, distance).firstOrNull() ?: return null
        return SurfaceHit(facing, hit.hitPose.ty(), HitSource.INSTANT, hit)
    }

    /** Every plane ARCore is tracking now (merged planes once). Call on the GL thread. */
    fun planes(session: Session): List<PlaneInfo> =
        session.getAllTrackables(Plane::class.java)
            .filter { it.trackingState == TrackingState.TRACKING && it.subsumedBy == null }
            .map { p ->
                val facing = when (p.type) {
                    Plane.Type.VERTICAL -> Facing.WALL
                    Plane.Type.HORIZONTAL_DOWNWARD_FACING -> Facing.DOWN
                    else -> Facing.UP
                }
                PlaneInfo(facing, p.centerPose.ty(), p.extentX * p.extentZ)
            }

    /**
     * The floor's height, or NaN while it can't be told: the lowest large
     * upward plane that's a believable distance under the phone (a hand-held
     * phone is usually 1.1–1.7 m up; anything 0.6–2.4 m below counts, so a
     * phone held low or high still finds it). Outdoors it's the lawn.
     */
    fun floorY(planes: List<PlaneInfo>, cameraY: Float): Float {
        var best = Float.NaN
        for (p in planes) {
            if (p.facing != Facing.UP || p.area < FLOOR_MIN_AREA) continue
            val below = cameraY - p.y
            if (below < FLOOR_BELOW_MIN || below > FLOOR_BELOW_MAX) continue
            if (best.isNaN() || p.y < best) best = p.y
        }
        return best
    }

    /** A point's facing from its normal (the pose's Y axis); null when it's slanted. */
    private fun facingOf(pose: Pose): Facing? {
        val ny = pose.yAxis[1]
        return when {
            ny > 0.8f -> Facing.UP
            ny < -0.8f -> Facing.DOWN
            abs(ny) < 0.35f -> Facing.WALL
            else -> null
        }
    }

    /** Square metres a plane needs to be taken for the floor (a rug's worth). */
    private const val FLOOR_MIN_AREA = 0.5f
    private const val FLOOR_BELOW_MIN = 0.6f
    private const val FLOOR_BELOW_MAX = 2.4f
}
