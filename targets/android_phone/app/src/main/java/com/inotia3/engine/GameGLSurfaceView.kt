package com.inotia3.engine

import android.app.Activity
import android.content.Context
import android.os.Build
import android.view.Surface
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

    @Volatile private var safeL = 0
    @Volatile private var safeT = 0
    @Volatile private var safeR = 0
    @Volatile private var safeB = 0
    private val settings = context.getSharedPreferences("display", Context.MODE_PRIVATE)
    private var pixelScale = settings.getInt("pixelScale", 5)
    @Volatile private var targetFps = if (settings.getBoolean("highRefresh", true)) 120 else 60

    // Request a mode for this game window only. Never change system display settings.
    private fun applyRefreshRate() {
        val screen = display ?: return
        val window = (context as? Activity)?.window ?: return
        val current = screen.mode
        val mode = screen.supportedModes.filter {
            it.physicalWidth == current.physicalWidth && it.physicalHeight == current.physicalHeight &&
                it.refreshRate <= targetFps + 0.5f
        }.maxByOrNull { it.refreshRate }
        val attrs = window.attributes
        val id = mode?.modeId ?: 0
        if (attrs.preferredDisplayModeId != id) {
            attrs.preferredDisplayModeId = id
            window.attributes = attrs
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R && holder.surface.isValid) {
            holder.surface.setFrameRate(mode?.refreshRate ?: targetFps.toFloat(),
                Surface.FRAME_RATE_COMPATIBILITY_DEFAULT)
        }
    }

    private var prevL2Trig = false
    private var prevR2Trig = false

    init {
        setEGLContextClientVersion(2)
        setEGLConfigChooser(8, 8, 8, 8, 0, 0)
        preserveEGLContextOnPause = true
        setRenderer(this)
        renderMode = RENDERMODE_CONTINUOUSLY
        isFocusable = true
        isFocusableInTouchMode = true
        requestFocus()
    }

    fun updateSafeInsets(l: Int, t: Int, r: Int, b: Int) {
        safeL = l; safeT = t; safeR = r; safeB = b
        val w = width
        val h = height
        if (w > 0 && h > 0) {
            val d = resources.displayMetrics.density
            queueEvent { engine.nativeOnSurfaceChanged(w, h, l, t, r, b, d) }
        }
    }

    override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
        engine.nativeOnSurfaceCreated()
        post { applyRefreshRate() }
    }

    override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
        engine.nativeOnSurfaceChanged(width, height, safeL, safeT, safeR, safeB, resources.displayMetrics.density)
    }

    override fun onDrawFrame(gl: GL10?) {
        val requested = engine.nativeOnDrawFrame(targetFps, pixelScale)
        if (requested == 4 || requested == 5) {
            pixelScale = requested
            settings.edit().putInt("pixelScale", requested).apply()
        } else if (requested != 0 && requested != targetFps) {
            targetFps = requested
            post {
                settings.edit().putBoolean("highRefresh", requested == 120).apply()
                applyRefreshRate()
            }
        }
    }

    override fun onPause() {
        engine.nativeOnPause()
        super.onPause()
    }

    override fun onResume() {
        super.onResume()
        post { applyRefreshRate() }
        requestFocus()
        queueEvent { engine.nativeOnResume() }
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val actionMasked = event.actionMasked
        val idx = event.actionIndex
        when (actionMasked) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                val pid = event.getPointerId(idx)
                val x = event.getX(idx)
                val y = event.getY(idx)
                queueEvent { engine.nativeOnTouch(pid, 0, x, y) }
            }
            MotionEvent.ACTION_MOVE -> {
                // Copy only scalar values. Android recycles the MotionEvent on return.
                for (i in 0 until event.pointerCount) {
                    val pid = event.getPointerId(i)
                    val x = event.getX(i)
                    val y = event.getY(i)
                    queueEvent { engine.nativeOnTouch(pid, 1, x, y) }
                }
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP -> {
                val pid = event.getPointerId(idx)
                val x = event.getX(idx)
                val y = event.getY(idx)
                queueEvent { engine.nativeOnTouch(pid, 2, x, y) }
            }
            MotionEvent.ACTION_CANCEL -> {
                queueEvent { engine.nativeOnTouch(-1, 3, 0f, 0f) }
            }
        }
        return true
    }

    override fun onGenericMotionEvent(event: MotionEvent): Boolean {
        if ((event.source and InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK &&
            event.action == MotionEvent.ACTION_MOVE
        ) {
            var lx = event.getAxisValue(MotionEvent.AXIS_X)
            var ly = event.getAxisValue(MotionEvent.AXIS_Y)
            val hatX = event.getAxisValue(MotionEvent.AXIS_HAT_X)
            val hatY = event.getAxisValue(MotionEvent.AXIS_HAT_Y)
            if (kotlin.math.abs(hatX) > 0.5f) lx = hatX
            if (kotlin.math.abs(hatY) > 0.5f) ly = hatY
            val l2 = (event.getAxisValue(MotionEvent.AXIS_LTRIGGER) > 0.5f) ||
                     (event.getAxisValue(MotionEvent.AXIS_BRAKE) > 0.5f)
            val r2 = (event.getAxisValue(MotionEvent.AXIS_RTRIGGER) > 0.5f) ||
                     (event.getAxisValue(MotionEvent.AXIS_GAS) > 0.5f)
            val sendL2 = l2 != prevL2Trig
            val sendR2 = r2 != prevR2Trig
            prevL2Trig = l2
            prevR2Trig = r2
            queueEvent {
                engine.nativeOnAnalog(lx, ly)
                if (sendL2) engine.nativeOnKey(KeyEvent.KEYCODE_BUTTON_L2, l2)
                if (sendR2) engine.nativeOnKey(KeyEvent.KEYCODE_BUTTON_R2, r2)
            }
            return true
        }
        return super.onGenericMotionEvent(event)
    }

    private fun isSystemKey(keyCode: Int): Boolean = when (keyCode) {
        KeyEvent.KEYCODE_VOLUME_UP,
        KeyEvent.KEYCODE_VOLUME_DOWN,
        KeyEvent.KEYCODE_VOLUME_MUTE,
        KeyEvent.KEYCODE_POWER,
        KeyEvent.KEYCODE_HEADSETHOOK,
        KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE,
        KeyEvent.KEYCODE_MEDIA_NEXT,
        KeyEvent.KEYCODE_MEDIA_PREVIOUS,
        KeyEvent.KEYCODE_HOME,
        KeyEvent.KEYCODE_APP_SWITCH,
        KeyEvent.KEYCODE_CAMERA -> true
        else -> false
    }

    override fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean {
        if (isSystemKey(keyCode)) return false
        if (event.repeatCount == 0) {
            queueEvent { engine.nativeOnKey(keyCode, true) }
        }
        return true
    }

    override fun onKeyUp(keyCode: Int, event: KeyEvent): Boolean {
        if (isSystemKey(keyCode)) return false
        queueEvent { engine.nativeOnKey(keyCode, false) }
        return true
    }
}
