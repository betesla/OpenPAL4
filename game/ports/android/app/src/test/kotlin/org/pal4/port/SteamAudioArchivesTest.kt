package org.pal4.port

import java.io.File
import java.io.IOException
import kotlinx.coroutines.runBlocking
import org.junit.Assert.*
import org.junit.Assume.assumeTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

/** Optional host JNI check: a read-only original installation, never a live Steam session. */
class SteamAudioArchivesTest {
    @get:Rule val temp = TemporaryFolder()

    @Test fun packResumeAndReuse() {
        val source = System.getenv("PAL4_TEST_STEAM_AUDIO_ROOT")
        assumeTrue(!source.isNullOrEmpty())
        val original = File(checkNotNull(source)).canonicalFile
        val names = listOf("Music", "PALSound").flatMap { dir ->
            File(original, "gamedata/$dir").listFiles()!!.map { "gamedata/$dir/" + it.name }
        }.toSet()
        assertEquals(7174, names.size)
        val stage = temp.newFolder("download")
        val destination = temp.newFolder("installed")
        val plan = SteamResourcePlan(names, names, emptySet(), false)
        runBlocking {
            val partial = File(stage, ".audio-cpk-stage/Music.cpk")
            val stageDir = checkNotNull(partial.parentFile).canonicalFile
            stageDir.mkdirs()
            partial.writeText("interrupted")
            val built = SteamAudioArchives.stageMissing(stage, original, plan)
            assertEquals(2, built.size)
            File(destination, "gamedata").mkdirs()
            for ((kind, file) in built) {
                assertEquals(stageDir, file.canonicalFile.parentFile)
                assertEquals(kind.leaf, file.name)
                assertTrue(file.renameTo(File(destination, "gamedata/" + kind.leaf)))
            }
            val families = SteamAudioArchives.validFamilies(destination)
            assertEquals(setOf("Music", "PALSound"), families)
            val reusable = SteamResourcePlan(names, emptySet(), families, true)
            assertTrue(SteamAudioArchives.stageMissing(stage, destination, reusable).values.all {
                it.parentFile == File(destination, "gamedata")
            })
            val changed = File(destination, "gamedata/Music.cpk")
            changed.writeText("keep")
            try {
                SteamAudioArchives.validFamilies(destination)
                fail("modified archive accepted")
            } catch (_: IOException) {
                assertEquals("keep", changed.readText())
            }
        }
    }
}
