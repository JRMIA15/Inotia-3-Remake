package com.inotia3.engine

import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.nio.file.Files
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

class AssetImporterTest {
    @Test
    fun importsGameResWithoutLibgameSo() {
        val tmpDir = Files.createTempDirectory("inotia3_native_import").toFile()
        try {
            val zipBytes = ByteArrayOutputStream().use { bos ->
                ZipOutputStream(bos).use { zos ->
                    zos.putNextEntry(ZipEntry("assets/common/game_res/game.dat.jpg"))
                    zos.write(ByteArray(256) { 1 })
                    zos.closeEntry()

                    zos.putNextEntry(ZipEntry("assets/common/game_res/m10.dat.jpg"))
                    zos.write("MAP".toByteArray())
                    zos.closeEntry()
                }
                bos.toByteArray()
            }
            val res = AssetImporter.importFromStream(ByteArrayInputStream(zipBytes), tmpDir)
            assertTrue(res.success)
            assertTrue(AssetImporter.isReady(tmpDir))
        } finally {
            tmpDir.deleteRecursively()
        }
    }
}
