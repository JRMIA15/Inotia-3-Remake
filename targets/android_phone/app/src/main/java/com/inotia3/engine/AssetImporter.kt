package com.inotia3.engine

import java.io.BufferedOutputStream
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.FileOutputStream
import java.io.InputStream
import java.util.zip.ZipInputStream

object AssetImporter {
    data class ImportResult(
        val success: Boolean,
        val message: String,
        val totalFiles: Int = 0,
        val audioFiles: Int = 0
    )

    fun isReady(filesDir: File): Boolean {
        val marker = File(filesDir, ".import_ok")
        val gameDat = File(filesDir, "game_res/game.dat.jpg")
        return marker.exists() && gameDat.exists() && gameDat.length() > 100
    }

    fun importFromStream(input: InputStream, filesDir: File, onStatus: (String) -> Unit = {}): ImportResult {
        val hleDir = File(filesDir, "hle")
        val resDir = File(filesDir, "game_res")
        val marker = File(filesDir, ".import_ok")
        if (marker.exists()) marker.delete()
        hleDir.mkdirs()
        resDir.mkdirs()

        var foundLibgame = false
        var extractedResCount = 0

        onStatus("Reading archive...")
        ZipInputStream(input).use { zis ->
            while (true) {
                val entry = zis.nextEntry ?: break
                try {
                    if (entry.isDirectory) continue
                    val norm = entry.name.replace('\\', '/').trimStart('/')

                    when {
                        norm == "lib/armeabi/libgame.so" || norm == "hle/libgame.so" ||
                            (!foundLibgame && norm.startsWith("lib/") && norm.endsWith("/libgame.so")) -> {
                            val bytes = readAllBytes(zis)
                            if (isValidElf(bytes)) {
                                File(hleDir, "libgame.so").writeBytes(bytes)
                                foundLibgame = true
                                onStatus("Extracted libgame.so (${bytes.size / 1024} KB)")
                            }
                        }
                        norm == "hle/game_assets.bin" -> {
                            copyStreamToFile(zis, File(hleDir, "game_assets.bin"))
                        }
                        norm == "hle/game_assets.json" -> {
                            copyStreamToFile(zis, File(hleDir, "game_assets.json"))
                        }
                        norm.startsWith("assets/common/game_res/") || norm.startsWith("assets/game_res/") ||
                            norm.startsWith("game_res/") -> {
                            val name = norm.substringAfterLast('/')
                            if (name.isNotEmpty() && name != "." && name != "..") {
                                val target = File(resDir, name)
                                if (target.canonicalPath.startsWith(resDir.canonicalPath + File.separator)) {
                                    copyStreamToFile(zis, target)
                                    extractedResCount++
                                    if (extractedResCount % 50 == 0) {
                                        onStatus("Extracted $extractedResCount game assets...")
                                    }
                                }
                            }
                        }
                        norm.startsWith("res/xml/") && norm.lowercase().endsWith(".xml") -> {
                            // Unused by native runtime; skip to avoid malformed AXML crashes.
                        }
                    }
                } finally {
                    zis.closeEntry()
                }
            }
        }

        val resFiles = resDir.listFiles()?.filter { it.isFile }?.sortedBy { it.name } ?: emptyList()
        if (resFiles.isEmpty() || !File(resDir, "game.dat.jpg").exists()) {
            return ImportResult(false, "Missing game_res/game.dat.jpg in archive.")
        }
        val markerTmp = File(filesDir, ".import_ok.tmp")
        markerTmp.writeText("ok\n")
        if (!markerTmp.renameTo(marker)) {
            markerTmp.copyTo(marker, overwrite = true)
            markerTmp.delete()
        }
        return ImportResult(true, "Import complete!", resFiles.size, 0)
    }

    private fun copyStreamToFile(input: InputStream, dst: File) {
        val buf = ByteArray(16384)
        BufferedOutputStream(FileOutputStream(dst)).use { out ->
            while (true) {
                val n = input.read(buf)
                if (n <= 0) break
                out.write(buf, 0, n)
            }
        }
    }

    private fun isValidElf(bytes: ByteArray): Boolean =
        bytes.size > 52 && bytes[0] == 0x7F.toByte() && bytes[1] == 'E'.code.toByte() &&
            bytes[2] == 'L'.code.toByte() && bytes[3] == 'F'.code.toByte()

    private fun readAllBytes(input: InputStream): ByteArray {
        val bos = ByteArrayOutputStream()
        val buf = ByteArray(8192)
        while (true) {
            val n = input.read(buf)
            if (n <= 0) break
            bos.write(buf, 0, n)
        }
        return bos.toByteArray()
    }
}
