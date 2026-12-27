package com.inotia3.engine

import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.view.View
import android.view.WindowManager
import android.widget.Button
import android.widget.ProgressBar
import android.widget.TextView
import androidx.activity.OnBackPressedCallback
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import java.io.File
import java.util.concurrent.Executors

class MainActivity : AppCompatActivity() {
    private var glView: GameGLSurfaceView? = null
    private var nativeEngine: NativeEngine? = null
    @Volatile private var audioEngine: AndroidAudioEngine? = null
    private val ioExec = Executors.newSingleThreadExecutor()

    private val pickArchive = registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri: Uri? ->
        if (uri != null) runImport(uri)
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.attributes.layoutInDisplayCutoutMode =
                WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
        } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            window.attributes.layoutInDisplayCutoutMode =
                WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
        }
        onBackPressedDispatcher.addCallback(this, object : OnBackPressedCallback(true) {
            override fun handleOnBackPressed() {
                val view = glView
                val eng = nativeEngine
                if (view != null && eng != null) {
                    view.queueEvent { eng.nativeOnKey(android.view.KeyEvent.KEYCODE_BACK, true) }
                } else {
                    isEnabled = false
                    onBackPressedDispatcher.onBackPressed()
                }
            }
        })
        hideSystemBars()

        if (AssetImporter.isReady(filesDir)) {
            startGameAsync()
        } else {
            showImporter()
        }
    }

    private fun hideSystemBars() {
        try {
            WindowCompat.setDecorFitsSystemWindows(window, false)
            val controller = WindowInsetsControllerCompat(window, window.decorView)
            controller.hide(WindowInsetsCompat.Type.systemBars())
            controller.systemBarsBehavior =
                WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
        } catch (_: Throwable) {
        }
    }

    private fun showImporter(statusMsg: String = "Select your legally owned Inotia 3 APK or pre-packed ZIP.", isRetry: Boolean = false) {
        glView?.onPause()
        glView = null
        nativeEngine?.nativeShutdown()
        nativeEngine = null
        audioEngine?.release()
        audioEngine = null
        setContentView(R.layout.activity_importer)
        val root = findViewById<View>(R.id.importerRoot)
        root?.setOnApplyWindowInsetsListener { v, insets ->
            val cut = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) insets.displayCutout else null
            val pl = cut?.safeInsetLeft ?: 0
            val pt = cut?.safeInsetTop ?: 0
            val pr = cut?.safeInsetRight ?: 0
            val pb = cut?.safeInsetBottom ?: 0
            v.setPadding(pl, pt, pr, pb)
            insets
        }
        val status = findViewById<TextView>(R.id.tvStatus)
        val btnImport = findViewById<Button>(R.id.btnImport)
        val progress = findViewById<ProgressBar>(R.id.progressBar)
        status.text = statusMsg
        btnImport.text = if (isRetry) "RETRY IMPORT" else "IMPORT APK / ZIP"
        btnImport.isEnabled = true
        progress.visibility = View.GONE
        btnImport.setOnClickListener {
            pickArchive.launch(arrayOf("*/*"))
        }
        hideSystemBars()
    }

    private fun runImport(uri: Uri) {
        val status = findViewById<TextView>(R.id.tvStatus)
        val btnImport = findViewById<Button>(R.id.btnImport)
        val progress = findViewById<ProgressBar>(R.id.progressBar)
        btnImport.isEnabled = false
        progress.visibility = View.VISIBLE
        ioExec.execute {
            val res = try {
                contentResolver.openInputStream(uri)?.use { stream ->
                    AssetImporter.importFromStream(stream, filesDir) { msg ->
                        runOnUiThread {
                            if (!isFinishing && !isDestroyed) status.text = msg
                        }
                    }
                } ?: AssetImporter.ImportResult(false, "Could not open selected file.")
            } catch (t: Throwable) {
                AssetImporter.ImportResult(false, "Import error: ${t.message}")
            }
            runOnUiThread {
                if (isFinishing || isDestroyed) return@runOnUiThread
                if (res.success) {
                    startGameAsync()
                } else {
                    btnImport.text = "RETRY IMPORT"
                    btnImport.isEnabled = true
                    progress.visibility = View.GONE
                    status.text = res.message
                }
            }
        }
    }

    private fun startGameAsync() {
        setContentView(R.layout.activity_importer)
        val status = findViewById<TextView>(R.id.tvStatus)
        val btnImport = findViewById<Button>(R.id.btnImport)
        val progress = findViewById<ProgressBar>(R.id.progressBar)
        btnImport.isEnabled = false
        btnImport.visibility = View.GONE
        progress.visibility = View.VISIBLE
        status.text = "Initializing Inotia 3 native engine..."
        hideSystemBars()

        val resDir = File(filesDir, "game_res")
        val hleDir = File(filesDir, "hle")
        val saveDir = File(filesDir, "saves").apply { mkdirs() }

        ioExec.execute {
            try {
                val audio = AndroidAudioEngine(resDir)
                audioEngine = audio
                val engine = NativeEngine(audio) {
                    runOnUiThread { showImporter("Select a new Inotia 3 APK or pre-packed ZIP.") }
                }
                val ok = engine.nativeInit(hleDir.absolutePath, resDir.absolutePath, saveDir.absolutePath)
                if (!ok) {
                    audioEngine = null
                    audio.release()
                    runOnUiThread {
                        showImporter("Failed to initialize game runtime. Please re-import assets.")
                    }
                    return@execute
                }
                runOnUiThread {
                    if (isFinishing || isDestroyed) {
                        engine.nativeShutdown()
                        audioEngine = null
                        audio.release()
                        return@runOnUiThread
                    }
                    nativeEngine = engine
                    val view = GameGLSurfaceView(this, engine)
                    view.setOnApplyWindowInsetsListener { _, insets ->
                        val cut = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) insets.displayCutout else null
                        view.updateSafeInsets(
                            cut?.safeInsetLeft ?: 0,
                            cut?.safeInsetTop ?: 0,
                            cut?.safeInsetRight ?: 0,
                            cut?.safeInsetBottom ?: 0
                        )
                        insets
                    }
                    glView = view
                    setContentView(view)
                    view.requestFocus()
                    view.onResume()
                    hideSystemBars()
                }
            } catch (t: Throwable) {
                runOnUiThread {
                    showImporter("Engine error: ${t.javaClass.simpleName}: ${t.message}")
                }
            }
        }
    }

    override fun onPause() {
        super.onPause()
        glView?.onPause()
        audioEngine?.pauseAll()
    }

    override fun onResume() {
        super.onResume()
        if (glView != null) hideSystemBars()
        glView?.onResume()
        audioEngine?.resumeAll()
    }

    override fun onDestroy() {
        glView?.onPause()
        glView = null
        super.onDestroy()
        nativeEngine?.nativeShutdown()
        nativeEngine = null
        audioEngine?.release()
        audioEngine = null
        ioExec.shutdown()
    }
}
