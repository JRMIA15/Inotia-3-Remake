package com.inotia3.engine

class NativeEngine(
    private val audio: AndroidAudioEngine,
    private val onReimport: () -> Unit
) {
    init {
        System.loadLibrary("inotia3_android")
    }

    external fun nativeInit(hleDir: String, resDir: String, saveDir: String): Boolean
    external fun nativeOnSurfaceCreated()
    external fun nativeOnSurfaceChanged(w: Int, h: Int, safeL: Int, safeT: Int, safeR: Int, safeB: Int, density: Float)
    external fun nativeOnContextLost()
    external fun nativeOnDrawFrame(targetFps: Int, savedScale: Int): Int
    external fun nativeOnTouch(pointerId: Int, action: Int, x: Float, y: Float)
    external fun nativeOnKey(keyCode: Int, down: Boolean)
    external fun nativeOnAnalog(lx: Float, ly: Float)
    external fun nativeOnPause()
    external fun nativeOnResume()
    external fun nativeShutdown()

    @Suppress("unused")
    fun onSoundCreate(id: Int, name: String, isStreaming: Boolean) = audio.onSoundCreate(id, name, isStreaming)
    @Suppress("unused")
    fun onSoundPlay(id: Int, repeat: Int) = audio.onSoundPlay(id, repeat)
    @Suppress("unused")
    fun onSoundPause(id: Int) = audio.onSoundPause(id)
    @Suppress("unused")
    fun onSoundResume(id: Int) = audio.onSoundResume(id)
    @Suppress("unused")
    fun onSoundStop(id: Int) = audio.onSoundStop(id)
    @Suppress("unused")
    fun onSoundDestroy(id: Int) = audio.onSoundDestroy(id)
    @Suppress("unused")
    fun onSoundVolume(vol: Int) = audio.onSoundVolume(vol)
    @Suppress("unused")
    fun onSoundSetVolume(id: Int, vol: Int) = audio.onSoundSetVolume(id, vol)
    @Suppress("unused")
    fun onSoundStreamVolume(vol: Int, isStreaming: Boolean) = audio.onSoundStreamVolume(vol, isStreaming)
    @Suppress("unused")
    fun onSoundStopAll(isStreaming: Boolean) = audio.onSoundStopAll(isStreaming)
    @Suppress("unused")
    fun onAmbientPlay(name: String) = audio.playAmbient(name)
    @Suppress("unused")
    fun onAmbientStop() = audio.stopAmbient()
    @Suppress("unused")
    fun onReimportRequested() = onReimport()
}
