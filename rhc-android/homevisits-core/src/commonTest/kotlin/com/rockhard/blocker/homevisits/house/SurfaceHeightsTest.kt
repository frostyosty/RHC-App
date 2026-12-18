package com.rockhard.blocker.homevisits.house

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNull
import kotlin.test.assertTrue

class SurfaceHeightsTest {
    @Test
    fun heightsGiveTheKinds() {
        assertEquals(SurfaceKind.FLOOR, SurfaceHeights.upward(0f))
        assertEquals(SurfaceKind.FLOOR, SurfaceHeights.upward(0.15f))
        assertEquals(SurfaceKind.FLOOR, SurfaceHeights.upward(-0.1f))
        assertNull(SurfaceHeights.upward(0.25f))          // a step, a low stool
        assertEquals(SurfaceKind.SEAT, SurfaceHeights.upward(0.45f))
        assertEquals(SurfaceKind.TABLE, SurfaceHeights.upward(0.72f))
        assertEquals(SurfaceKind.BENCH, SurfaceHeights.upward(0.9f))
        assertNull(SurfaceHeights.upward(1.3f))           // a shelf
        assertNull(SurfaceHeights.upward(-0.5f))          // under the floor: the floor guess is wrong
    }

    /** Every edge belongs to exactly one kind: the ranges are half-open, the bench's top is inclusive. */
    @Test
    fun edgesHaveOneAnswer() {
        assertEquals(SurfaceKind.SEAT, SurfaceHeights.upward(SurfaceHeights.SEAT_MIN))
        assertEquals(SurfaceKind.TABLE, SurfaceHeights.upward(SurfaceHeights.TABLE_MIN))
        assertEquals(SurfaceKind.BENCH, SurfaceHeights.upward(SurfaceHeights.BENCH_MIN))
        assertEquals(SurfaceKind.BENCH, SurfaceHeights.upward(SurfaceHeights.BENCH_MAX))
    }

    @Test
    fun wallsAndUnknownFloors() {
        assertEquals(SurfaceKind.WALL, SurfaceHeights.kindOf(facingUp = false, isWall = true, aboveFloor = null))
        assertNull(SurfaceHeights.kindOf(facingUp = true, isWall = false, aboveFloor = null))
        assertNull(SurfaceHeights.kindOf(facingUp = false, isWall = false, aboveFloor = 2.4f)) // a ceiling
        assertEquals(SurfaceKind.BENCH, SurfaceHeights.kindOf(facingUp = true, isWall = false, aboveFloor = 0.9f))
    }

    @Test
    fun withinARange() {
        assertTrue(SurfaceHeights.within(0.9f, 0.8f..1.0f))
        assertFalse(SurfaceHeights.within(0.6f, 0.8f..1.0f))
        assertTrue(SurfaceHeights.within(0.6f, 0.55f..1.1f)) // the "any table's fine" hint widens it
        assertTrue(SurfaceHeights.within(null, null))
        assertFalse(SurfaceHeights.within(null, 0.8f..1.0f))
    }
}
