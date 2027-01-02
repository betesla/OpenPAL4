package org.pal4.port

import kotlinx.coroutines.runBlocking
import org.junit.Assert.*
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File
import java.security.MessageDigest
import java.util.zip.CRC32
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

class HdUiUpgradeTest {
    @get:Rule val temp = TemporaryFolder()
    private val destination get() = File(temp.root.canonicalFile, "PAL4")
    private val ui get() = File(destination, SteamPackage.UI)
    private val stage get() = File(temp.root.canonicalFile, "scratch").apply { mkdir() }
    private val progress = SteamProgress { _, _, _ -> }
    private fun hash(text: String) = SteamPackage.hex(MessageDigest.getInstance("SHA-256").digest(text.toByteArray()))
    private val old = """{"members":{"old.txt":"${hash("original")}"}}"""
    private fun original() {
        ui.mkdirs()
        File(ui, "deployment.json").writeText(old)
        File(ui, "old.txt").writeText("original")
    }

    private fun plan(data: String = "atlas") = runBlocking {
        val archive = File(stage, "ui.zip")
        val name = "skins/atlases/page.tga"
        ZipOutputStream(archive.outputStream()).use { zip ->
            zip.putNextEntry(ZipEntry(name))
            zip.write(data.toByteArray())
            zip.closeEntry()
        }
        val crc = CRC32().apply { update("atlas".toByteArray()) }.value
        val items = SteamPackage.uiIndex("5\t${hash("atlas")}\t$crc\t$name\n".toByteArray())
        HdUiResources.resolve(destination, items, progress) { archive }!!
    }

    @Test fun migrateRealDistributionWithoutGameOrSaveWrites() = runBlocking {
        val previous = System.getenv("PAL4_TEST_HD_OLD")
        val archive = System.getenv("PAL4_TEST_HD_ZIP")
        val index = System.getenv("PAL4_TEST_HD_INDEX")
        org.junit.Assume.assumeNotNull(previous, archive, index)
        File(previous!!).copyRecursively(ui)
        val save = File(destination, "save/1.dat").apply { parentFile!!.mkdirs(); writeText("preserved") }
        val data = File(destination, "gamedata/ui.cpk").apply { parentFile!!.mkdirs(); writeText("original") }
        assertTrue(HdUiUpgrade.isStock(destination))
        val items = SteamPackage.uiIndex(File(index!!).readBytes())
        val upgrade = HdUiResources.resolve(destination, items, progress) { File(archive!!) }!!
        val backup = HdUiUpgrade.publish(destination, upgrade, stage, progress)
        assertTrue(File(backup, "ui/deployment.json").isFile)
        assertTrue(File(ui, "atlases.txt").isFile)
        assertFalse(HdUiUpgrade.isStock(destination))
        assertNull(HdUiResources.resolve(destination, items, progress) { error("redownload") })
        assertEquals("preserved", save.readText())
        assertEquals("original", data.readText())
    }

    @Test fun onlyCompleteStockTreesQualify() {
        original()
        assertTrue(HdUiUpgrade.matches(ui, hash(old)))
        assertFalse(HdUiUpgrade.isStock(destination))
        assertFalse(HdUiUpgrade.matches(ui, hash("other release")))
        val custom = File(ui, "custom.txt").apply { writeText("extra") }
        assertFalse(HdUiUpgrade.matches(ui, hash(old)))
        assertTrue(custom.delete())
        val member = File(ui, "old.txt")
        member.writeText("modified")
        assertFalse(HdUiUpgrade.matches(ui, hash(old)))
        assertTrue(member.delete())
        assertFalse(HdUiUpgrade.matches(ui, hash(old)))
    }

    @Test fun completeSwapBacksUpLooseFilesAndLeavesOtherTreesAlone() {
        original()
        val others = listOf("save/1.dat", "gamedata/ui.cpk", "mods/other/config").map {
            File(destination, it).apply { parentFile!!.mkdirs(); writeText("unchanged") }
        }
        val backup = HdUiUpgrade.publish(destination, plan(), stage, progress)
        assertEquals("original", File(backup, "ui/old.txt").readText())
        assertFalse(File(ui, "old.txt").exists())
        assertEquals("atlas", File(ui, "skins/atlases/page.tga").readText())
        others.forEach { assertEquals("unchanged", it.readText()) }
    }

    @Test fun invalidMemberNeverReplacesLiveDirectory() {
        original()
        try {
            HdUiUpgrade.publish(destination, plan("wrong"), stage, progress)
            fail("accepted modified archive")
        } catch (_: IllegalArgumentException) { }
        assertTrue(HdUiUpgrade.matches(ui, hash(old)))
        assertFalse(File(stage, "next").exists())
    }

    @Test fun interruptedSwapRecoversOnlyWhenUiIsAbsent() {
        original()
        val previous = File(ui.parentFile, ".openpal4-ui-previous")
        assertTrue(ui.renameTo(previous))
        HdUiUpgrade.recoverBeforeCheck(destination)
        assertTrue(HdUiUpgrade.matches(ui, hash(old)))
        assertTrue(previous.mkdir())
        HdUiUpgrade.recoverBeforeCheck(destination)
        assertTrue(HdUiUpgrade.matches(ui, hash(old)))
        assertTrue(previous.exists())
    }
}
