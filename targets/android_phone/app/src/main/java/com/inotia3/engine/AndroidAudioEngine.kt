package com.inotia3.engine

import android.media.AudioAttributes
import android.media.MediaPlayer
import android.media.SoundPool
import java.io.File
import java.util.Locale
import java.util.concurrent.ConcurrentHashMap

class AndroidAudioEngine(private val resDir: File) {
    private data class Slot(
        val name: String,
        val path: File?,
        val isStreaming: Boolean,
        var volume: Int = 100,
        var sampleId: Int = 0,
        var streamId: Int = 0,
        var player: MediaPlayer? = null
    )

    private val lock = Any()
    private val pausedByLifecycle = HashSet<Int>()
    private var ambientPausedByLifecycle = false
    private val slots = ConcurrentHashMap<Int, Slot>()
    private val fileIndex = HashMap<String, File>()
    private val loadedSamples = ConcurrentHashMap<Int, Boolean>()
    private val pendingPlay = ConcurrentHashMap<Int, Int>()

    private var volBgm = 100
    private var volSfx = 100
    private var ambientPlayer: MediaPlayer? = null
    private var ambientName: String? = null

    private val soundPool: SoundPool = SoundPool.Builder()
        .setMaxStreams(16)
        .setAudioAttributes(
            AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_GAME)
                .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                .build()
        )
        .build()

    init {
        resDir.listFiles()?.forEach { f ->
            if (f.isFile) fileIndex[f.name.lowercase(Locale.US)] = f
        }
        soundPool.setOnLoadCompleteListener { _, sampleId, status ->
            if (status == 0) {
                val repeat: Int?
                val slot: Slot?
                synchronized(lock) {
                    loadedSamples[sampleId] = true
                    repeat = pendingPlay.remove(sampleId)
                    slot = if (repeat != null) slots.values.firstOrNull { it.sampleId == sampleId } else null
                }
                if (repeat != null && slot != null) {
                    val v = effectiveVol(slot)
                    slot.streamId = soundPool.play(sampleId, v, v, 1, if (repeat < 0) -1 else maxOf(0, repeat - 1), 1f)
                }
            }
        }
    }

    private fun resolveAudio(rawName: String): File? {
        val base = rawName.substringAfterLast('/').substringAfterLast('\\').lowercase(Locale.US)
        val candidates = listOf(base, "$base.jpg", "$base.ogg.jpg", "$base.ogg")
        for (c in candidates) {
            fileIndex[c]?.let { return it }
        }
        return null
    }

    private fun effectiveVol(slot: Slot): Float {
        val master = if (slot.isStreaming) volBgm else volSfx
        return ((slot.volume / 100f) * (master / 100f)).coerceIn(0f, 1f)
    }

    fun onSoundCreate(id: Int, name: String, isStreaming: Boolean) {
        onSoundDestroy(id)
        val file = resolveAudio(name)
        val slot = Slot(name, file, isStreaming)
        if (!isStreaming && file != null) {
            try {
                slot.sampleId = soundPool.load(file.absolutePath, 1)
            } catch (_: Throwable) {
                slot.sampleId = 0
            }
        }
        slots[id] = slot
    }

    fun onSoundPlay(id: Int, repeat: Int) {
        val slot = slots[id] ?: return
        val file = slot.path ?: return
        val v = effectiveVol(slot)
        if (slot.isStreaming) {
            synchronized(lock) {
                // Map loads can request the current loop again. Leave lifecycle
                // pauses to resumeAll and retry if an earlier prepare failed.
                val looping = repeat < 0 || repeat > 1
                val current = slot.player
                if (looping && current != null) {
                    try {
                        if (current.isLooping && (id in pausedByLifecycle || current.isPlaying)) return
                    } catch (_: IllegalStateException) {
                        // A failed player is replaced below.
                    }
                }
                var mp: MediaPlayer? = null
                try {
                    try { slot.player?.stop() } catch (_: Throwable) {}
                    try { slot.player?.release() } catch (_: Throwable) {}
                    slot.player = null
                    mp = MediaPlayer()
                    mp.setDataSource(file.absolutePath)
                    mp.isLooping = looping
                    mp.setVolume(v, v)
                    mp.prepare()
                    mp.start()
                    slot.player = mp
                } catch (_: Throwable) {
                    try { mp?.release() } catch (_: Throwable) {}
                    slot.player = null
                }
            }
        } else if (slot.sampleId != 0) {
            val ready = synchronized(lock) {
                if (loadedSamples[slot.sampleId] == true) {
                    true
                } else {
                    pendingPlay[slot.sampleId] = repeat
                    false
                }
            }
            if (ready) {
                slot.streamId = soundPool.play(slot.sampleId, v, v, 1, if (repeat < 0) -1 else maxOf(0, repeat - 1), 1f)
            }
        }
    }

    fun onSoundPause(id: Int) {
        val slot = slots[id] ?: return
        if (slot.isStreaming) slot.player?.takeIf { it.isPlaying }?.pause()
        else if (slot.streamId != 0) soundPool.pause(slot.streamId)
    }

    fun onSoundResume(id: Int) {
        val slot = slots[id] ?: return
        if (slot.isStreaming) slot.player?.start()
        else if (slot.streamId != 0) soundPool.resume(slot.streamId)
    }

    fun onSoundStop(id: Int) {
        val slot = slots[id] ?: return
        if (slot.isStreaming) {
            try {
                slot.player?.stop()
                slot.player?.release()
            } catch (_: Throwable) {}
            slot.player = null
        } else if (slot.streamId != 0) {
            soundPool.stop(slot.streamId)
            slot.streamId = 0
        }
    }

    fun onSoundDestroy(id: Int) {
        onSoundStop(id)
        val slot = slots.remove(id) ?: return
        synchronized(lock) {
            pausedByLifecycle.remove(id)
            if (slot.isStreaming) {
                try { slot.player?.stop() } catch (_: Throwable) {}
                try { slot.player?.release() } catch (_: Throwable) {}
                slot.player = null
            } else if (slot.sampleId != 0) {
                soundPool.unload(slot.sampleId)
                loadedSamples.remove(slot.sampleId)
                pendingPlay.remove(slot.sampleId)
            }
        }
    }

    fun playAmbient(name: String) {
        if (name == ambientName && ambientPlayer != null) {
            try {
                if (ambientPlayer?.isPlaying == false) ambientPlayer?.start()
            } catch (_: Throwable) {}
            return
        }
        stopAmbient()
        val file = resolveAudio(name) ?: return
        try {
            val mp = MediaPlayer()
            mp.setDataSource(file.absolutePath)
            mp.isLooping = true
            val v = (volSfx / 100f).coerceIn(0f, 1f)
            mp.setVolume(v, v)
            mp.prepare()
            mp.start()
            ambientPlayer = mp
            ambientName = name
        } catch (_: Throwable) {
            ambientPlayer = null
            ambientName = null
        }
    }

    fun stopAmbient() {
        try {
            ambientPlayer?.stop()
            ambientPlayer?.release()
        } catch (_: Throwable) {}
        ambientPlayer = null
        ambientName = null
    }

    fun onSoundVolume(vol: Int) {
        val c = vol.coerceIn(0, 100)
        volBgm = c
        volSfx = c
        val v = (volSfx / 100f).coerceIn(0f, 1f)
        try { ambientPlayer?.setVolume(v, v) } catch (_: Throwable) {}
        slots.values.forEach { applyVolume(it) }
    }

    fun onSoundSetVolume(id: Int, vol: Int) {
        val slot = slots[id] ?: return
        slot.volume = vol.coerceIn(0, 100)
        applyVolume(slot)
    }

    fun onSoundStreamVolume(vol: Int, isStreaming: Boolean) {
        val c = vol.coerceIn(0, 100)
        if (isStreaming) {
            if (volBgm == c) return
            volBgm = c
        } else {
            if (volSfx == c) return
            volSfx = c
            val av = (volSfx / 100f).coerceIn(0f, 1f)
            try { ambientPlayer?.setVolume(av, av) } catch (_: Throwable) {}
        }
        slots.values.forEach { if (it.isStreaming == isStreaming) applyVolume(it) }
    }

    fun onSoundStopAll(isStreaming: Boolean) {
        slots.forEach { (id, s) -> if (s.isStreaming == isStreaming) onSoundStop(id) }
    }

    private fun applyVolume(slot: Slot) {
        val v = effectiveVol(slot)
        if (slot.isStreaming) slot.player?.setVolume(v, v)
        else if (slot.streamId != 0) soundPool.setVolume(slot.streamId, v, v)
    }

    fun pauseAll() {
        soundPool.autoPause()
        synchronized(lock) {
            pausedByLifecycle.clear()
            slots.forEach { (id, s) ->
                if (s.isStreaming) {
                    try {
                        if (s.player?.isPlaying == true) {
                            s.player?.pause()
                            pausedByLifecycle.add(id)
                        }
                    } catch (_: Throwable) {}
                }
            }
            ambientPausedByLifecycle = false
            try {
                if (ambientPlayer?.isPlaying == true) {
                    ambientPlayer?.pause()
                    ambientPausedByLifecycle = true
                }
            } catch (_: Throwable) {}
        }
    }

    fun resumeAll() {
        soundPool.autoResume()
        synchronized(lock) {
            pausedByLifecycle.forEach { id ->
                try { slots[id]?.player?.start() } catch (_: Throwable) {}
            }
            pausedByLifecycle.clear()
            if (ambientPausedByLifecycle) {
                try { ambientPlayer?.start() } catch (_: Throwable) {}
                ambientPausedByLifecycle = false
            }
        }
    }

    fun release() {
        stopAmbient()
        slots.keys.toList().forEach { onSoundDestroy(it) }
        soundPool.release()
    }
}
