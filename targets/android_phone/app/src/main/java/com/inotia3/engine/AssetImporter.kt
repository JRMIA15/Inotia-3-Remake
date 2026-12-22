package com.inotia3.engine

import org.json.JSONArray
import org.json.JSONObject
import java.io.BufferedOutputStream
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.FileOutputStream
import java.io.InputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.TreeMap
import java.util.zip.ZipInputStream

object AssetImporter {
    data class ImportResult(
        val success: Boolean,
        val message: String,
        val totalFiles: Int = 0,
        val audioFiles: Int = 0
    )

    private data class AssetEntry(val offset: Long, val length: Int, val isAudio: Boolean)

    fun isReady(filesDir: File): Boolean {
        val marker = File(filesDir, ".import_ok")
        val gameDat = File(filesDir, "game_res/game.dat.jpg")
        return marker.exists() && gameDat.exists() && gameDat.length() > 100
    }

    fun importFromStream(input: InputStream, filesDir: File, onStatus: (String) -> Unit = {}): ImportResult {
        val hleDir = File(filesDir, "hle")
        val resDir = File(filesDir, "game_res")
        hleDir.mkdirs()
        resDir.mkdirs()

        val xmlStrings = TreeMap<String, Map<String, List<String>>>()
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
                            if (name.isNotEmpty()) {
                                copyStreamToFile(zis, File(resDir, name))
                                extractedResCount++
                                if (extractedResCount % 50 == 0) {
                                    onStatus("Extracted $extractedResCount game assets...")
                                }
                            }
                        }
                        norm.startsWith("res/xml/") && norm.lowercase().endsWith(".xml") -> {
                            val bytes = readAllBytes(zis)
                            val tableName = norm.substringAfterLast('/').dropLast(4)
                            val parsed = parseXmlTable(bytes)
                            if (parsed.isNotEmpty()) xmlStrings[tableName] = parsed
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
        markerTmp.renameTo(File(filesDir, ".import_ok"))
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

    private fun decodeXmlText(raw: String): String =
        raw.trim()
            .replace("\\10", "\n")
            .replace("\\9", "\t")
            .replace("&apos;", "'")
            .replace("&quot;", "\"")
            .replace("&lt;", "<")
            .replace("&gt;", ">")
            .replace("&amp;", "&")

    private fun parseXmlTable(bytes: ByteArray): Map<String, List<String>> {
        if (bytes.size >= 8 && ByteBuffer.wrap(bytes, 0, 2).order(ByteOrder.LITTLE_ENDIAN).short.toInt() == 0x0003) {
            return parseAxmlStrings(bytes)
        }
        return parsePlainPlistXml(String(bytes, Charsets.UTF_8))
    }

    fun parsePlainPlistXml(xml: String): Map<String, List<String>> {
        val result = LinkedHashMap<String, List<String>>()
        val tokenRe = Regex("<key>([\\s\\S]*?)</key>\\s*(?:<array>([\\s\\S]*?)</array>|<string>([\\s\\S]*?)</string>)")
        val strRe = Regex("<string>([\\s\\S]*?)</string>")
        for (m in tokenRe.findAll(xml)) {
            val key = decodeXmlText(m.groupValues[1])
            if (key.isEmpty()) continue
            val arrBody = m.groups[2]?.value
            val singleBody = m.groups[3]?.value
            if (arrBody != null) {
                result[key] = strRe.findAll(arrBody).map { decodeXmlText(it.groupValues[1]) }.toList()
            } else if (singleBody != null) {
                result[key] = listOf(decodeXmlText(singleBody))
            }
        }
        return result
    }

    private fun parseAxmlStrings(data: ByteArray): Map<String, List<String>> {
        val bb = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN)
        if (data.size < 16) return emptyMap()
        val fileType = bb.getShort(0).toInt() and 0xFFFF
        if (fileType != 0x0003) return emptyMap()
        val headerSize = bb.getShort(2).toInt() and 0xFFFF
        var off = headerSize
        val strings = ArrayList<String>()
        val result = LinkedHashMap<String, List<String>>()
        var currentKey: String? = null
        val currentList = ArrayList<String>()
        var inKey = false
        var inString = false
        var inArray = false

        while (off + 8 <= data.size) {
            val chunkType = bb.getShort(off).toInt() and 0xFFFF
            val chunkHeaderSize = bb.getShort(off + 2).toInt() and 0xFFFF
            val chunkSize = bb.getInt(off + 4)
            if (chunkSize < 8 || off + chunkSize > data.size) break
            when (chunkType) {
                0x0001 -> {
                    val stringCount = bb.getInt(off + 8)
                    val flags = bb.getInt(off + 16)
                    val stringsStart = bb.getInt(off + 20)
                    val isUtf8 = (flags and (1 shl 8)) != 0
                    val base = off + stringsStart
                    for (i in 0 until stringCount) {
                        val strOff = bb.getInt(off + chunkHeaderSize + i * 4)
                        val p = base + strOff
                        if (p >= data.size) break
                        if (isUtf8) {
                            var pos = p
                            if ((data[pos].toInt() and 0x80) != 0) pos += 2 else pos += 1
                            var len = data[pos].toInt() and 0x7F
                            if ((data[pos].toInt() and 0x80) != 0) {
                                len = ((len shl 8) or (data[pos + 1].toInt() and 0xFF))
                                pos += 2
                            } else pos += 1
                            val end = minOf(data.size, pos + len)
                            strings.add(String(data, pos, end - pos, Charsets.UTF_8))
                        } else {
                            val len = bb.getShort(p).toInt() and 0xFFFF
                            val pos = p + 2
                            val end = minOf(data.size, pos + len * 2)
                            strings.add(String(data, pos, end - pos, Charsets.UTF_16LE))
                        }
                    }
                }
                0x0102 -> {
                    val nameIdx = bb.getInt(off + 20)
                    val tag = strings.getOrNull(nameIdx) ?: ""
                    when (tag) {
                        "key" -> inKey = true
                        "array" -> { inArray = true; currentList.clear() }
                        "string" -> inString = true
                    }
                }
                0x0103 -> {
                    val nameIdx = bb.getInt(off + 20)
                    val tag = strings.getOrNull(nameIdx) ?: ""
                    when (tag) {
                        "key" -> inKey = false
                        "string" -> inString = false
                        "array" -> {
                            inArray = false
                            currentKey?.let { result[it] = currentList.toList() }
                            currentKey = null
                            currentList.clear()
                        }
                    }
                }
                0x0104 -> {
                    val textIdx = bb.getInt(off + 16)
                    val txt = decodeXmlText(strings.getOrNull(textIdx) ?: "")
                    if (inKey && txt.isNotEmpty()) currentKey = txt
                    else if (inString) {
                        if (inArray) currentList.add(txt)
                        else currentKey?.let { result[it] = listOf(txt); currentKey = null }
                    }
                }
            }
            off += chunkSize
        }
        return result
    }
}
