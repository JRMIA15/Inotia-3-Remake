package com.inotia3.engine

import android.content.Context
import android.opengl.GLSurfaceView
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

class GameGLSurfaceView(
    context: Context,
    private val engine: NativeEngine
) : GLSurfaceView(context), GLSurfaceView.Renderer {

    private var safeL = 0
    private var safeT = 0
    private var safeR = 0
    private var safeB = 0

    init {
        setEGLContextClientVersion(2)
        setEGLConfigChooser(8, 8, 8, 8, 0, 0)
        preserveEGLContextOnPause = true
        setRenderer(this)
        renderMode = RENDERMODE_CONTINUOUSLY
        isFocusable = true
        isFocusableInTouchMode = true
    }

    fun updateSafeInsets(l: Int, t: Int, r: Int, b: Int) {
        safeL = l; safeT = t; safeR = r; safeB = b
        if (width > 0 && height > 0) {
            val d = resources.displayMetrics.density
            queueEvent { engine.nativeOnSurfaceChanged(width, height, safeL, safeT, safeR, safeB, d) }
        }
    }

    override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
        engine.nativeOnSurfaceCreated()
    }

    override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
        engine.nativeOnSurfaceChanged(width, height, safeL, safeT, safeR, safeB, resources.displayMetrics.density)
    }

    override fun onDrawFrame(gl: GL10?) {
        engine.nativeOnDrawFrame()
    }

    override fun onPause() {
        engine.nativeOnPause()
        super.onPause()
    }

    override fun onResume() {
        super.onResume()
        queueEvent { engine.nativeOnResume() }
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val actionMasked = event.actionMasked
        val idx = event.actionIndex
        when (actionMasked) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                engine.nativeOnTouch(event.getPointerId(idx), 0, event.getX(idx), event.getY(idx))
            }
            MotionEvent.ACTION_MOVE -> {
                for (i in 0 until event.pointerCount) {
                    engine.nativeOnTouch(event.getPointerId(i), 1, event.getX(i), event.getY(i))
                }
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> {
                engine.nativeOnTouch(event.getPointerId(idx), 2, event.getX(idx), event.getY(idx))
            }
            MotionEvent.ACTION_CANCEL -> {
                engine.nativeOnTouch(-1, 3, 0f, 0f)
            }
        }
        return true
    }

    override fun onGenericMotionEvent(event: MotionEvent): Boolean {
        if ((event.source and InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK &&
            event.action == MotionEvent.ACTION_MOVE
        ) {
            val lx = event.getAxisValue(MotionEvent.AXIS_X)
            val ly = event.getAxisValue(MotionEvent.AXIS_Y)
            queueEvent { engine.nativeOnAnalog(lx, ly) }
            return true
        }
        return super.onGenericMotionEvent(event)
    }

    override fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean {
        if (event.repeatCount == 0) {
            queueEvent { engine.nativeOnKey(keyCode, true) }
        }
        return keyCode != KeyEvent.KEYCODE_VOLUME_UP && keyCode != KeyEvent.KEYCODE_VOLUME_DOWN
    }

    override fun onKeyUp(keyCode: Int, event: KeyEvent): Boolean {
        queueEvent { engine.nativeOnKey(keyCode, false) }
        return keyCode != KeyEvent.KEYCODE_VOLUME_UP && keyCode != KeyEvent.KEYCODE_VOLUME_DOWN
    }
}
