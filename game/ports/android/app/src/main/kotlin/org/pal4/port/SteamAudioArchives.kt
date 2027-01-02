package org.pal4.port

import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive
import java.io.File
import java.io.IOException
import java.nio.file.Files
import java.nio.file.LinkOption
import java.nio.file.Path
import java.security.MessageDigest
import java.util.function.BooleanSupplier

/** Android-only lifecycle and install validation for the two shared Steam audio archives. */
internal object SteamAudioArchives {
    internal enum class Kind(val native: Int, val leaf: String, val directory: String) {
        SOUND(0, "PALSound.cpk", "PALSound/"), MUSIC(1, "Music.cpk", "Music/")
    }

    private fun expected(kind: Kind) = AudioCpk.expectedDigest(kind.native)
    private fun archive(root: File, kind: Kind) = File(File(root, "gamedata"), kind.leaf)

    suspend fun validFamilies(root: File, progress: SteamProgress? = null): Set<String> {
        val valid = linkedSetOf<String>()
        for (kind in Kind.entries) {
            currentCoroutineContext().ensureActive()
            val target = archive(root, kind)
            if (Files.notExists(target.toPath(), LinkOption.NOFOLLOW_LINKS)) continue
            progress?.status("正在校验已安装的 " + kind.leaf + "…")
            if (Files.isSymbolicLink(target.toPath()) || !target.isFile || digest(target.toPath()) != expected(kind))
                throw IOException("已有音频归档与 Steam 原版不同，未覆盖：${kind.leaf}")
            valid += kind.directory.removeSuffix("/")
        }
        return valid
    }

    suspend fun stageMissing(root: File, destination: File, resources: SteamResourcePlan,
                             progress: SteamProgress? = null): Map<Kind, File> {
        val installed = Kind.entries.associateWith { kind -> archive(destination, kind) }
        // The download plan already hashed installed archives. SteamPackage
        // rechecks them before publication; avoid a third full read here.
        val missing = Kind.entries.filter { kind ->
            val target = installed.getValue(kind)
            if (kind.directory.removeSuffix("/") in resources.archivedAudio) {
                if (!Files.isRegularFile(target.toPath(), LinkOption.NOFOLLOW_LINKS))
                    throw IOException("已校验的音频归档已变化：" + kind.leaf)
                false
            } else {
                if (!Files.notExists(target.toPath(), LinkOption.NOFOLLOW_LINKS))
                    throw IOException("已有同名音频归档，未覆盖：" + kind.leaf)
                true
            }
        }
        if (missing.isEmpty()) return installed

        val sourceByName = resources.names.associateWith { name ->
            val sourceRoot = if (name in resources.installed) destination else root
            File(sourceRoot, name)
        }
        val stage = File(root, ".audio-cpk-stage")
        if (Files.isSymbolicLink(stage.toPath()) || (!stage.exists() && !stage.mkdir()) || !stage.isDirectory)
            throw IOException("无法创建音频归档暂存目录")
        val result = installed.toMutableMap()
        for (kind in missing) {
            currentCoroutineContext().ensureActive()
            progress?.status("正在打包并校验 " + kind.leaf + "…")
            val inputs = resources.names.asSequence()
                .filter { it.startsWith("gamedata/${kind.directory}", ignoreCase = true) }
                .sorted().map { sourceByName.getValue(it).toPath() }.toList()
            if (inputs.isEmpty()) throw IOException("Steam 清单缺少音频资源：${kind.directory}")
            val output = File(stage, kind.leaf)
            if (!Files.notExists(output.toPath(), LinkOption.NOFOLLOW_LINKS)) {
                if (Files.isSymbolicLink(output.toPath()) || !output.isFile)
                    throw IOException("音频归档暂存文件无效：${kind.leaf}")
                if (digest(output.toPath()) != expected(kind)) Files.delete(output.toPath())
            }
            if (Files.notExists(output.toPath(), LinkOption.NOFOLLOW_LINKS)) {
                val context = currentCoroutineContext()
                val hash = AudioCpk.build(kind.native, inputs, output.toPath(), BooleanSupplier {
                    context.ensureActive()
                    true
                })
                if (hash != expected(kind)) throw IOException("打包音频归档校验失败：" + kind.leaf)
            }
            result[kind] = output
        }
        return result
    }

    private suspend fun digest(path: Path): String {
        val sha = MessageDigest.getInstance("SHA-256")
        val buffer = ByteArray(256 * 1024)
        Files.newInputStream(path).use { input ->
            while (true) {
                currentCoroutineContext().ensureActive()
                val count = input.read(buffer)
                if (count < 0) break
                if (count > 0) sha.update(buffer, 0, count)
            }
        }
        return SteamPackage.hex(sha.digest())
    }
}
