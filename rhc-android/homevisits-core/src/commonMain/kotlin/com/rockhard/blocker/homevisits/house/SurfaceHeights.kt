package com.rockhard.blocker.homevisits.house

/**
 * What a surface is, from which way it faces and how far above the floor it
 * is (02). The AR kit only says which way a plane faces; telling a bench from a
 * table or a seat is the game's, and it's done here so the debug screen, the
 * beat runner and the tests agree.
 *
 * The ranges are half-open so every height has one answer, and they're the
 * plan's starting values: tune them from the at-home test (02, Findings).
 */
object SurfaceHeights {
    /** An upward surface this close to the floor is the floor (rugs, a step, ARCore's own wobble). */
    const val FLOOR_TOLERANCE = 0.2f
    const val SEAT_MIN = 0.35f
    const val TABLE_MIN = 0.55f
    const val BENCH_MIN = 0.8f
    const val BENCH_MAX = 1.0f

    /** How high a hand-held phone usually is above the floor: used to check a floor guess is believable. */
    val PHONE_ABOVE_FLOOR = 1.1f..1.7f

    /**
     * The kind of an upward-facing surface `aboveFloor` metres above the floor,
     * or null for anything that's none of them (a shelf, a windowsill, a step).
     */
    fun upward(aboveFloor: Float): SurfaceKind? = when {
        aboveFloor < -FLOOR_TOLERANCE -> null // below the floor: a mistake, or the floor guess was wrong
        aboveFloor < FLOOR_TOLERANCE -> SurfaceKind.FLOOR
        aboveFloor < SEAT_MIN -> null
        aboveFloor < TABLE_MIN -> SurfaceKind.SEAT
        aboveFloor < BENCH_MIN -> SurfaceKind.TABLE
        aboveFloor <= BENCH_MAX -> SurfaceKind.BENCH
        else -> null
    }

    /**
     * What a surface is: a wall whatever its height; an upward one by
     * [upward]; with no floor known yet, an upward one can't be told and is null.
     */
    fun kindOf(facingUp: Boolean, isWall: Boolean, aboveFloor: Float?): SurfaceKind? = when {
        isWall -> SurfaceKind.WALL
        !facingUp -> null // a ceiling, the underside of a table
        aboveFloor == null -> null
        else -> upward(aboveFloor)
    }

    /** Whether `aboveFloor` is inside `range` (a beat's heights, widened by its hints). */
    fun within(aboveFloor: Float?, range: ClosedFloatingPointRange<Float>?): Boolean =
        range == null || (aboveFloor != null && aboveFloor in range)
}
