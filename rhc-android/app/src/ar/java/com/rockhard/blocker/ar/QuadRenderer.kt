package com.rockhard.blocker.ar

import android.graphics.Bitmap
import android.opengl.GLES30
import android.opengl.GLUtils
import android.opengl.Matrix
import android.util.Log
import com.google.ar.core.Anchor
import com.google.ar.core.TrackingState
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.FloatBuffer
import kotlin.math.atan2
import kotlin.math.sin

/** How a flat picture sits in the room. */
enum class QuadKind {
    /** Upright, turned to face the phone about the vertical only, bottom edge on the anchor (parcels, pot plants). */
    BILLBOARD,
    /** Flat on a wall, facing out along `yaw`, centred on the anchor (paintings). */
    WALL,
    /** Flat on the floor, centred on the anchor (contact shadows, glowing tap targets). */
    DECAL,
}

/**
 * A picture placed in the room. Made with [ArRenderer.placeQuad]; change it
 * only from tasks queued with [ArRenderer.queue], which run on the GL thread.
 * The bitmap is drawn with nearest-neighbour filtering, so pixel art stays crisp.
 */
class PlacedQuad internal constructor(
    val anchor: Anchor,
    val kind: QuadKind,
    var image: Bitmap,
    /** Metres. */
    var width: Float,
    var height: Float,
    /** WALL: the way it faces out of the wall. DECAL: its turn on the floor. BILLBOARD: ignored (it faces the phone). */
    var yaw: Float = 0f,
) {
    /** Raised this far above the anchor (WALL: slid up the wall), metres; the hanging beat drags it. */
    var lift = 0f
    /** A bounce this high, about twice a second ("There it is!"). */
    var bounce = 0f
    /** A slow glow between half and full strength (tap targets). */
    var pulse = false
    var alpha = 1f
    var visible = true
    internal val bornNs = System.nanoTime()
}

/**
 * Draws [PlacedQuad]s over the camera: premultiplied alpha, tinted by ARCore's
 * light estimate so nothing glows in a dim room, farthest first. GLES 3.
 * On FULL phones the depth image could hide pixels behind real things; that's
 * left for step 10 to tune (Homevisits 02 only needed the hook to be possible).
 */
internal class QuadRenderer {
    private var program = 0
    private val textures = HashMap<Bitmap, Int>()
    private val model = FloatArray(16)
    private val mvp = FloatArray(16)
    private val vp = FloatArray(16)
    private val tint = FloatArray(4)
    private val order = ArrayList<PlacedQuad>()
    // Unit quad: x −0.5..0.5, y 0..1 (BILLBOARD's bottom edge at its feet), facing +z; uv v=0 at the top row
    private val corners: FloatBuffer = floats(
        -0.5f, 0f, 0f, 1f,
        0.5f, 0f, 1f, 1f,
        -0.5f, 1f, 0f, 0f,
        0.5f, 1f, 1f, 0f,
    )

    fun createOnGlThread() {
        program = link(VERTEX, FRAGMENT)
        textures.clear() // a new GL context has none of the old textures
    }

    fun draw(quads: List<PlacedQuad>, view: FloatArray, proj: FloatArray, camX: Float, camY: Float, camZ: Float, light: FloatArray) {
        if (quads.isEmpty()) return
        Matrix.multiplyMM(vp, 0, proj, 0, view, 0)
        val gain = light[3] / 0.466f
        val now = System.nanoTime()

        order.clear()
        for (q in quads) if (q.visible && q.alpha > 0f && q.anchor.trackingState == TrackingState.TRACKING) order.add(q)
        // Farthest first, so nearer pictures blend over farther ones
        order.sortByDescending { q ->
            val p = q.anchor.pose
            val dx = p.tx() - camX; val dy = p.ty() - camY; val dz = p.tz() - camZ
            dx * dx + dy * dy + dz * dz
        }

        GLES30.glUseProgram(program)
        GLES30.glEnable(GLES30.GL_DEPTH_TEST)
        GLES30.glDepthMask(false)
        GLES30.glEnable(GLES30.GL_BLEND)
        GLES30.glBlendFunc(GLES30.GL_ONE, GLES30.GL_ONE_MINUS_SRC_ALPHA)
        GLES30.glBindVertexArray(0)
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, 0) // the quad is a client-side array
        val mvpLoc = GLES30.glGetUniformLocation(program, "u_Mvp")
        val tintLoc = GLES30.glGetUniformLocation(program, "u_Tint")
        GLES30.glUniform1i(GLES30.glGetUniformLocation(program, "u_Texture"), 0)
        GLES30.glActiveTexture(GLES30.GL_TEXTURE0)

        corners.position(0)
        GLES30.glEnableVertexAttribArray(0)
        GLES30.glVertexAttribPointer(0, 2, GLES30.GL_FLOAT, false, 16, corners)
        corners.position(2)
        GLES30.glEnableVertexAttribArray(1)
        GLES30.glVertexAttribPointer(1, 2, GLES30.GL_FLOAT, false, 16, corners)

        for (q in order) {
            val t = (now - q.bornNs) / 1e9f
            modelMatrix(q, t, camX, camZ)
            Matrix.multiplyMM(mvp, 0, vp, 0, model, 0)
            GLES30.glUniformMatrix4fv(mvpLoc, 1, false, mvp, 0)
            val glow = if (q.pulse) 0.75f + 0.25f * sin(t * 4f) else 1f
            // Decals glow by themselves; everything else takes the room's light
            val k = if (q.kind == QuadKind.DECAL) 1f else gain
            tint[0] = (light[0] * k).coerceIn(0f, 1.5f)
            tint[1] = (light[1] * k).coerceIn(0f, 1.5f)
            tint[2] = (light[2] * k).coerceIn(0f, 1.5f)
            tint[3] = q.alpha * glow
            GLES30.glUniform4fv(tintLoc, 1, tint, 0)
            GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, texture(q.image))
            GLES30.glDrawArrays(GLES30.GL_TRIANGLE_STRIP, 0, 4)
        }

        GLES30.glDisableVertexAttribArray(0)
        GLES30.glDisableVertexAttribArray(1)
        GLES30.glDisable(GLES30.GL_BLEND)
        GLES30.glDepthMask(true)
    }

    /** Lets go of a picture's texture once nothing shows it any more (call on the GL thread). */
    fun forget(image: Bitmap) {
        textures.remove(image)?.let { GLES30.glDeleteTextures(1, intArrayOf(it), 0) }
    }

    private fun modelMatrix(q: PlacedQuad, t: Float, camX: Float, camZ: Float) {
        val p = q.anchor.pose
        // Upright anchors: only the anchor's position is used, so a tilted plane never tilts a picture
        Matrix.setIdentityM(model, 0)
        Matrix.translateM(model, 0, p.tx(), p.ty(), p.tz())
        val hop = if (q.bounce > 0f) q.bounce * kotlin.math.abs(sin(t * Math.PI.toFloat() * 2f)) else 0f
        when (q.kind) {
            QuadKind.BILLBOARD -> {
                val yaw = atan2(camX - p.tx(), camZ - p.tz())
                Matrix.rotateM(model, 0, Math.toDegrees(yaw.toDouble()).toFloat(), 0f, 1f, 0f)
                Matrix.translateM(model, 0, 0f, q.lift + hop, 0f)
                Matrix.scaleM(model, 0, q.width, q.height, 1f)
            }
            QuadKind.WALL -> {
                Matrix.rotateM(model, 0, Math.toDegrees(q.yaw.toDouble()).toFloat(), 0f, 1f, 0f)
                // 5 mm off the wall so it doesn't flicker into the plane, centred on the anchor
                Matrix.translateM(model, 0, 0f, q.lift + hop - q.height / 2f, 0.005f)
                Matrix.scaleM(model, 0, q.width, q.height, 1f)
            }
            QuadKind.DECAL -> {
                Matrix.rotateM(model, 0, Math.toDegrees(q.yaw.toDouble()).toFloat(), 0f, 1f, 0f)
                // 4 mm above the floor, lying flat (the quad's +y becomes the floor's −z)
                Matrix.translateM(model, 0, 0f, 0.004f + q.lift, 0f)
                Matrix.rotateM(model, 0, -90f, 1f, 0f, 0f)
                Matrix.scaleM(model, 0, q.width, q.height, 1f)
                Matrix.translateM(model, 0, 0f, -0.5f, 0f)
            }
        }
    }

    private fun texture(bmp: Bitmap): Int = textures.getOrPut(bmp) {
        val id = IntArray(1).also { GLES30.glGenTextures(1, it, 0) }[0]
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, id)
        // GLUtils uploads premultiplied, which is what the blend expects
        GLUtils.texImage2D(GLES30.GL_TEXTURE_2D, 0, bmp, 0)
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_MIN_FILTER, GLES30.GL_NEAREST)
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_MAG_FILTER, GLES30.GL_NEAREST)
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_WRAP_S, GLES30.GL_CLAMP_TO_EDGE)
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_WRAP_T, GLES30.GL_CLAMP_TO_EDGE)
        id
    }

    private fun link(vs: String, fs: String): Int {
        fun shader(type: Int, src: String) = GLES30.glCreateShader(type).also {
            GLES30.glShaderSource(it, src)
            GLES30.glCompileShader(it)
            val ok = IntArray(1)
            GLES30.glGetShaderiv(it, GLES30.GL_COMPILE_STATUS, ok, 0)
            if (ok[0] == 0) Log.e(TAG, "shader: " + GLES30.glGetShaderInfoLog(it))
        }
        val p = GLES30.glCreateProgram()
        GLES30.glAttachShader(p, shader(GLES30.GL_VERTEX_SHADER, vs))
        GLES30.glAttachShader(p, shader(GLES30.GL_FRAGMENT_SHADER, fs))
        GLES30.glLinkProgram(p)
        val ok = IntArray(1)
        GLES30.glGetProgramiv(p, GLES30.GL_LINK_STATUS, ok, 0)
        if (ok[0] == 0) Log.e(TAG, "link: " + GLES30.glGetProgramInfoLog(p))
        return p
    }

    companion object {
        private const val TAG = "QuadRenderer"

        private fun floats(vararg v: Float): FloatBuffer =
            ByteBuffer.allocateDirect(v.size * 4).order(ByteOrder.nativeOrder()).asFloatBuffer().put(v).also { it.position(0) }

        private const val VERTEX = """#version 300 es
layout(location = 0) in vec2 a_Pos;
layout(location = 1) in vec2 a_Uv;
uniform mat4 u_Mvp;
out vec2 v_Uv;
void main() {
    v_Uv = a_Uv;
    gl_Position = u_Mvp * vec4(a_Pos, 0.0, 1.0);
}
"""

        // Premultiplied: the tint's rgb lights the picture, its alpha fades the whole thing
        private const val FRAGMENT = """#version 300 es
precision mediump float;
in vec2 v_Uv;
uniform sampler2D u_Texture;
uniform vec4 u_Tint;
out vec4 o_Color;
void main() {
    vec4 c = texture(u_Texture, v_Uv);
    if (c.a < 0.01) discard;
    o_Color = vec4(c.rgb * u_Tint.rgb, c.a) * u_Tint.a;
}
"""
    }
}
