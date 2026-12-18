package com.rockhard.blocker.homevisits.ar

import android.content.Context
import android.os.Build
import com.rockhard.blocker.homevisits.house.SurfaceKind
import org.json.JSONObject
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * What the AR test screen saw, for 02's at-home checklist: how long surfaces
 * took to find, where tracking dropped, fps, battery and heat. Numbers and
 * words only: no images, nothing about what the rooms look like (README
 * rule 1). The player sends it themselves, through the share sheet.
 */
class ArReport(private val context: Context) {
    private val startedMs = System.currentTimeMillis()
    private var lastSampleMs = startedMs

    var tier = "?"
    var depthOn = false
    var setupError: String? = null

    private var trackedS = 0f
    private var lostS = 0f
    private val lostBy = LinkedHashMap<String, Float>()
    private var fpsMin = Int.MAX_VALUE
    private var fpsSum = 0L
    private var fpsSamples = 0
    private val firstSeenS = LinkedHashMap<String, Float>()
    private val mostPlanes = LinkedHashMap<String, Int>()
    private var phoneAboveFloorMin = Float.NaN
    private var phoneAboveFloorMax = Float.NaN
    private var lightMin = Float.NaN
    private var lightSum = 0f
    private var lightSamples = 0
    private var batteryStart = -1
    private var batteryEnd = -1
    private var tempStart = Float.NaN
    private var tempMax = Float.NaN
    private val taps = LinkedHashMap<String, Int>()
    var stairsFlights = 0
    var figuresPlaced = 0
    var picturesPlaced = 0

    private val seconds: Float get() = (System.currentTimeMillis() - startedMs) / 1000f

    /** One look at the screen's state, about twice a second. `reason` is null while tracking. */
    fun sample(
        reason: String?, fps: Int, planesByKind: Map<String, Int>, phoneAboveFloor: Float,
        light: Float, battery: Int, temp: Float,
    ) {
        val now = System.currentTimeMillis()
        val dt = (now - lastSampleMs) / 1000f
        lastSampleMs = now
        if (reason == null) trackedS += dt else {
            lostS += dt
            lostBy[reason] = (lostBy[reason] ?: 0f) + dt
        }
        if (fps > 0) {
            fpsMin = minOf(fpsMin, fps); fpsSum += fps; fpsSamples++
        }
        for ((kind, n) in planesByKind) {
            if (n > 0 && kind !in firstSeenS) firstSeenS[kind] = seconds
            mostPlanes[kind] = maxOf(mostPlanes[kind] ?: 0, n)
        }
        if (!phoneAboveFloor.isNaN()) {
            phoneAboveFloorMin = if (phoneAboveFloorMin.isNaN()) phoneAboveFloor else minOf(phoneAboveFloorMin, phoneAboveFloor)
            phoneAboveFloorMax = if (phoneAboveFloorMax.isNaN()) phoneAboveFloor else maxOf(phoneAboveFloorMax, phoneAboveFloor)
        }
        if (!light.isNaN()) {
            lightMin = if (lightMin.isNaN()) light else minOf(lightMin, light)
            lightSum += light; lightSamples++
        }
        if (battery >= 0) {
            if (batteryStart < 0) batteryStart = battery
            batteryEnd = battery
        }
        if (!temp.isNaN()) {
            if (tempStart.isNaN()) tempStart = temp
            tempMax = if (tempMax.isNaN()) temp else maxOf(tempMax, temp)
        }
    }

    /** A tap: what it landed on (`source`: PLANE, DEPTH, POINT, INSTANT, or "nothing") and what that was taken for. */
    fun tap(source: String, kind: SurfaceKind?) {
        val key = "$source:${kind?.name?.lowercase() ?: "other"}"
        taps[key] = (taps[key] ?: 0) + 1
    }

    fun toJson(): String {
        val o = JSONObject()
        o.put("report", "homevisits-ar-test")
        o.put("started", SimpleDateFormat("yyyy-MM-dd HH:mm", Locale.US).format(Date(startedMs)))
        o.put("seconds", seconds.toInt())
        o.put("device", JSONObject().apply {
            put("make", Build.MANUFACTURER)
            put("model", Build.MODEL)
            put("android", Build.VERSION.SDK_INT)
            put("arcore", arcoreVersion())
        })
        o.put("tier", tier)
        o.put("depth", depthOn)
        setupError?.let { o.put("setupError", it) }
        o.put("tracking", JSONObject().apply {
            put("trackedS", trackedS.toInt())
            put("lostS", lostS.toInt())
            put("lostBecause", JSONObject(lostBy.mapValues { it.value.toInt() }))
        })
        o.put("fps", JSONObject().apply {
            put("min", if (fpsSamples == 0) 0 else fpsMin)
            put("avg", if (fpsSamples == 0) 0 else (fpsSum / fpsSamples).toInt())
        })
        o.put("firstSeenS", JSONObject(firstSeenS.mapValues { it.value.toInt() }))
        o.put("mostPlanes", JSONObject(mostPlanes as Map<*, *>))
        o.put("phoneAboveFloorM", JSONObject().apply {
            put("min", round2(phoneAboveFloorMin)); put("max", round2(phoneAboveFloorMax))
        })
        o.put("light", JSONObject().apply {
            put("min", round2(lightMin)); put("avg", round2(if (lightSamples == 0) Float.NaN else lightSum / lightSamples))
        })
        o.put("battery", JSONObject().apply {
            put("startPct", batteryStart); put("endPct", batteryEnd)
            put("startC", round2(tempStart)); put("maxC", round2(tempMax))
        })
        o.put("stairsFlights", stairsFlights)
        o.put("taps", JSONObject(taps as Map<*, *>))
        o.put("figuresPlaced", figuresPlaced)
        o.put("picturesPlaced", picturesPlaced)
        return o.toString(2)
    }

    private fun round2(v: Float): Any = if (v.isNaN()) JSONObject.NULL else Math.round(v * 100) / 100.0

    private fun arcoreVersion(): String = try {
        context.packageManager.getPackageInfo("com.google.ar.core", 0).versionName ?: "?"
    } catch (e: Exception) {
        "not installed"
    }
}
