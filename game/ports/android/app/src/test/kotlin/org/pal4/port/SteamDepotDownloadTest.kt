package org.pal4.port

import `in`.dragonbra.javasteam.enums.EDepotFileFlag
import `in`.dragonbra.javasteam.types.ChunkData
import `in`.dragonbra.javasteam.types.DepotManifest
import `in`.dragonbra.javasteam.types.FileData
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertSame
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Assume.assumeTrue
import org.junit.Test
import java.io.File
import java.io.IOException

class SteamDepotDownloadTest {
    private fun chunk(offset: Long) = ChunkData(
        chunkID = ByteArray(20), offset = offset, compressedLength = 32, uncompressedLength = 1,
    )

    private fun entry(name: String) = FileData(
        fileName = name, fileHash = ByteArray(20), totalSize = 2,
        chunks = mutableListOf(chunk(1), chunk(0)),
    )

    private fun manifest() = DepotManifest().apply {
        repeat(12) { files.add(entry("GameData\\Root$it.CPK")) }
        repeat(73) { files.add(entry("gamedata/palworld/CombatWorld/M$it.cpk")) }
        files.add(entry("gamedata/common/rpHookNameTable.hnt"))
        files.add(entry("gamedata/CURSOR/default.cur"))
        files.add(entry("gamedata/music/Tune.smp"))
        files.add(entry("gamedata/PALSound/voice.wav"))
    }

    private fun rejects(change: MutableList<FileData>.() -> Unit) {
        val source = manifest()
        source.files.change()
        assertThrows(IOException::class.java) { SteamDepotDownload.selectResources(source) }
    }

    @Test fun normalizesDirectoriesPreservesNestedCaseAndOrdersChunks() {
        val source = manifest()
        source.files.add(entry("save/1.dat"))
        source.files.add(entry("gamedata/Common/tool.exe"))
        source.files.add(entry("mods/gamedata/ui.cpk"))
        source.files.add(entry("gamedata/Music/folder.smp").apply { flags.add(EDepotFileFlag.Directory) })
        val selected = SteamDepotDownload.selectResources(source)
        assertEquals(89, selected.size)
        assertEquals(listOf(0L, 1L), selected.getValue("gamedata/root0.cpk").chunks.map { it.offset })
        assertTrue("gamedata/PALWorld/CombatWorld/M0.cpk" in selected)
        assertTrue("gamedata/Common/rpHookNameTable.hnt" in selected)
        assertTrue("gamedata/cursor/default.cur" in selected)
        assertTrue("gamedata/Music/Tune.smp" in selected)
    }

    @Test fun patchSoundIsFallbackOnly() {
        val source = manifest()
        val original = source.files.last()
        val patch = entry("gamepatch\\gamedata\\PALSound\\voice.wav")
        source.files.add(patch)
        val target = "gamedata/PALSound/voice.wav"
        assertSame(original, SteamDepotDownload.selectResources(source)[target])
        source.files.remove(original)
        assertSame(patch, SteamDepotDownload.selectResources(source)[target])
    }

    @Test fun rejectsUnsafeOrAmbiguousResourcePaths() {
        rejects { add(entry("gamedata/PALSound/../escape.wav")) }
        rejects { add(entry("gamedata\\PALSound\\C:\\escape.wav")) }
        rejects { add(entry("gamedata/PALSound//escape.wav")) }
        rejects { add(entry("gamedata/palsound/VOICE.WAV")) }
        rejects { last().flags.add(EDepotFileFlag.Symlink) }
        rejects { last().linkTarget = "other.wav" }
    }

    @Test fun rejectsIncompleteResourcesAndMalformedChunkLayouts() {
        rejects { removeAt(0) }
        rejects { removeAt(lastIndex) }
        rejects { first().fileHash = ByteArray(19) }
        rejects { first().chunks.first().chunkID = null }
        rejects { first().chunks.first().offset = 0 }
        rejects { first().chunks.first().offset = 2 }
        rejects { first().chunks.first().compressedLength = 0 }
        rejects { first().chunks.first().uncompressedLength = 1048577 }
        rejects { first().totalSize = 3 }
    }

    @Test fun authorizedLocalManifestMatchesSteamResourceInventory() {
        val path = System.getenv("PAL4_TEST_STEAM_MANIFEST").orEmpty()
        assumeTrue("Optional decrypted Steam manifest not configured", path.isNotBlank())
        val source = DepotManifest.deserialize(File(path).readBytes())
        assertEquals(681821, source.depotID)
        assertFalse(source.filenamesEncrypted)
        val selected = SteamDepotDownload.selectResources(source)
        assertEquals(85, selected.keys.count { it.endsWith(".cpk", ignoreCase = true) })
        assertTrue("gamedata/ui.cpk" in selected)
        if (source.manifestGID == 4862411194957062443L) {
            assertEquals(7265, selected.size)
            assertEquals(3307325156L, selected.values.sumOf { it.totalSize })
            assertEquals(7101, selected.keys.count { it.startsWith("gamedata/PALSound/") })
        }
    }
}
