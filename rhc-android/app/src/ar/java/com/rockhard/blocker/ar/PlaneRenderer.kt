package com.rockhard.blocker.ar

import android.opengl.GLES30
import android.opengl.Matrix
import com.google.ar.core.Plane
import com.google.ar.core.Session
import com.google.ar.core.TrackingState
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.FloatBuffer

/**
 * Outlines of the planes ARCore has found, for the debug screens: floors and
 * other upward planes green, walls blue, ceilings grey. GLES 3.
 */
internal class PlaneRenderer {
    private var program = 0
    private var buffer: FloatBuffer = ByteBuffer.allocateDirect(64 * 8).order(ByteOrder.nativeOrder()).asFloatBuffer()
    private val model = FloatArray(16)
    private val mvp = FloatArray(16)
    private val vp = FloatArray(16)

    fun createOnGlThread() {
        program = GLES30.glCreateProgram()
        fun shader(type: Int, src: String) = GLES30.glCreateShader(type).also {
            GLES30.glShaderSource(it, src)
            GLES30.glCompileShader(it)
            GLES30.glAttachShader(program, it)
        }
        shader(GLES30.GL_VERTEX_SHADER, VERTEX)
        shader(GLES30.GL_FRAGMENT_SHADER, FRAGMENT)
        GLES30.glLinkProgram(program)
    }

    fun draw(session: Session, view: FloatArray, proj: FloatArray) {
        Matrix.multiplyMM(vp, 0, proj, 0, view, 0)
        GLES30.glUseProgram(program)
        GLES30.glDisable(GLES30.GL_DEPTH_TEST)
        GLES30.glBindVertexArray(0)
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, 0) // client-side arrays
        GLES30.glLineWidth(4f)
        val mvpLoc = GLES30.glGetUniformLocation(program, "u_Mvp")
        val colorLoc = GLES30.glGetUniformLocation(program, "u_Color")
        GLES30.glEnableVertexAttribArray(0)
        for (plane in session.getAllTrackables(Plane::class.java)) {
            if (plane.trackingState != TrackingState.TRACKING || plane.subsumedBy != null) continue
            val polygon = plane.polygon
            val n = polygon.remaining() / 2
            if (n < 3) continue
            if (buffer.capacity() < n * 2) {
                buffer = ByteBuffer.allocateDirect(n * 2 * 4 * 2).order(ByteOrder.nativeOrder()).asFloatBuffer()
            }
            buffer.clear()
            buffer.put(polygon.duplicate())
            buffer.flip()
            plane.centerPose.toMatrix(model, 0)
            Matrix.multiplyMM(mvp, 0, vp, 0, model, 0)
            GLES30.glUniformMatrix4fv(mvpLoc, 1, false, mvp, 0)
            when (plane.type) {
                Plane.Type.VERTICAL -> GLES30.glUniform4f(colorLoc, 0.35f, 0.65f, 1f, 0.9f)
                Plane.Type.HORIZONTAL_DOWNWARD_FACING -> GLES30.glUniform4f(colorLoc, 0.7f, 0.7f, 0.7f, 0.9f)
                else -> GLES30.glUniform4f(colorLoc, 0.4f, 1f, 0.5f, 0.9f)
            }
            GLES30.glVertexAttribPointer(0, 2, GLES30.GL_FLOAT, false, 0, buffer)
            GLES30.glDrawArrays(GLES30.GL_LINE_LOOP, 0, n)
        }
        GLES30.glDisableVertexAttribArray(0)
        GLES30.glEnable(GLES30.GL_DEPTH_TEST)
    }

    companion object {
        // The polygon is (x, z) pairs in the plane's own frame, which lies in its x–z plane
        private const val VERTEX = """#version 300 es
layout(location = 0) in vec2 a_Xz;
uniform mat4 u_Mvp;
void main() {
    gl_Position = u_Mvp * vec4(a_Xz.x, 0.0, a_Xz.y, 1.0);
}
"""
        private const val FRAGMENT = """#version 300 es
precision mediump float;
uniform vec4 u_Color;
out vec4 o_Color;
void main() { o_Color = u_Color; }
"""
    }
}
