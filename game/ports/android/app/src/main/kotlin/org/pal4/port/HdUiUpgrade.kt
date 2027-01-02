package org.pal4.port

import android.content.Context
import android.util.Log
import kotlinx.coroutines.runBlocking
import org.json.JSONObject
import java.io.File
import java.nio.file.Files
import java.nio.file.LinkOption
import java.security.MessageDigest
import java.util.zip.CRC32

/** Migrate only an unmodified 1.0.0 installation. Never import game or save data on launch. */
internal object HdUiUpgrade {
    private const val DEPLOYMENT = "2abee513ea915afd55017db879b57e5335ea3c29a7675f3c673ec60ae4d75c34"
    private const val DEPLOYMENT_BYTES = 148125L
    private const val RETRY_MS = 24 * 60 * 60 * 1000L
    private const val TAG = "PAL4HdUi"

    // Called on the launcher's serialized storage worker, not the Activity thread.
    @JvmStatic fun beforeLaunch(context: Context, location: String) {
        try {
            val destination = GameDataDirectory.root(context, location)
            val ui = uiDirectory(destination)
            val deployment = File(ui, "deployment.json")
            if (!deployment.isFile || deployment.length() != DEPLOYMENT_BYTES ||
                Files.isSymbolicLink(deployment.toPath())) return
            val prefs = context.getSharedPreferences("hd_ui_upgrade", Context.MODE_PRIVATE)
            val key = "${BuildConfig.VERSION_CODE}:${ui.path}:${ui.lastModified()}:${deployment.lastModified()}"
            val now = System.currentTimeMillis()
            // Do not rescan a custom tree on every play, or block each launch if offline.
            val last = prefs.getLong(key, 0)
            if (last == -1L || now - last in 0L until RETRY_MS) return
            prefs.edit().putLong(key, now).apply()
            if (!matches(ui, DEPLOYMENT)) {
                prefs.edit().putLong(key, -1L).apply()
                return
            }
            val progress = SteamProgress { _, _, _ -> }
            val stage = File(destination.parentFile, ".openpal4-hd-ui")
            require(!Files.isSymbolicLink(stage.toPath()) && (stage.isDirectory || stage.mkdir()))
            val plan = runBlocking { HdUiResources.prepare(context, destination, stage, progress) }
            if (plan != null) {
                val backup = publish(destination, plan, stage, progress)
                Log.i(TAG, "HD UI upgraded; backup: ${backup.name}")
            }
            progress.cleanup(stage, "")
            prefs.edit().remove(key).apply()
        } catch (error: Exception) {
            Log.w(TAG, "HD UI upgrade skipped; continuing launch", error)
        }
    }

    private fun uiDirectory(destination: File): File {
        require(!Files.isSymbolicLink(destination.toPath()))
        return HdUiResources.checkedFile(destination.canonicalFile, SteamPackage.UI)
    }

    fun isStock(destination: File): Boolean {
        val ui = uiDirectory(destination)
        val file = File(ui, "deployment.json")
        return file.length() == DEPLOYMENT_BYTES && matches(ui, DEPLOYMENT)
    }

    // The authenticated deployment lists every original member except itself.
    fun matches(ui: File, expectedHash: String): Boolean {
        val metadata = File(ui, "deployment.json")
        if (!metadata.isFile || Files.isSymbolicLink(metadata.toPath())) return false
        val bytes = metadata.readBytes()
        val digest = MessageDigest.getInstance("SHA-256")
        if (SteamPackage.hex(digest.digest(bytes)) != expectedHash) return false
        val members = JSONObject(String(bytes, Charsets.UTF_8)).getJSONObject("members")
        val buffer = ByteArray(128 * 1024)
        var count = 0
        Files.walk(ui.toPath()).use { paths ->
            for (path in paths.iterator()) {
                if (Files.isSymbolicLink(path)) return false
                if (Files.isDirectory(path) || path == metadata.toPath()) continue
                val name = path.toFile().relativeTo(ui).invariantSeparatorsPath
                if (!members.has(name) || !Files.isRegularFile(path)) return false
                Files.newInputStream(path).use { input ->
                    while (true) {
                        val n = input.read(buffer)
                        if (n < 0) break
                        digest.update(buffer, 0, n)
                    }
                }
                if (SteamPackage.hex(digest.digest()) != members.getString(name)) return false
                count++
            }
        }
        return count == members.length()
    }

    private fun pending(ui: File) = File(ui.parentFile, ".openpal4-ui-previous")

    // The native readiness check requires UI markers, so recover even before
    // enabling the Play button. No scan, network or upgrade on a passive check.
    @JvmStatic fun recoverBeforeCheck(destination: File) {
        try {
            recover(uiDirectory(destination))
        } catch (error: Exception) {
            Log.w(TAG, "Could not recover previous UI; deferring to readiness check", error)
        }
    }

    // A process kill between the two renames must not strand a missing UI.
    fun recover(ui: File) {
        val previous = pending(ui)
        require(!Files.isSymbolicLink(previous.toPath()))
        if (previous.isDirectory && Files.notExists(ui.toPath(), LinkOption.NOFOLLOW_LINKS))
            Files.move(previous.toPath(), ui.toPath())
    }

    fun publish(destination: File, plan: HdUiResources, stage: File, progress: SteamProgress): File {
        val ui = uiDirectory(destination)
        val previous = pending(ui)
        val fresh = File(stage, "next")
        require(progress.cleanup(fresh, "") && fresh.mkdir())
        val digest = MessageDigest.getInstance("SHA-256")
        val buffer = ByteArray(128 * 1024)
        try {
            plan.forEachMember { item, input ->
                val target = File(fresh, item.name.removePrefix(SteamPackage.UI))
                require(target.canonicalFile.toPath().startsWith(fresh.canonicalFile.toPath()))
                Files.createDirectories(target.parentFile!!.toPath())
                val crc = CRC32()
                var count = 0L
                target.outputStream().buffered().use { output ->
                    while (true) {
                        val n = input.read(buffer)
                        if (n < 0) break
                        count += n
                        require(count <= item.size)
                        output.write(buffer, 0, n)
                        digest.update(buffer, 0, n)
                        crc.update(buffer, 0, n)
                    }
                }
                require(count == item.size && crc.value == item.crc &&
                    SteamPackage.hex(digest.digest()) == item.digest) { "高清界面文件校验失败：${item.name}" }
            }
            val backup = Files.createTempDirectory(destination.parentFile!!.toPath(), "OpenPAL4-UI-backup-")
            Files.move(ui.toPath(), previous.toPath())
            try {
                Files.move(fresh.toPath(), ui.toPath())
            } catch (failure: Throwable) {
                recover(ui)
                throw failure
            }
            // A failure archiving the backup must not turn a committed upgrade into a failed import.
            return try {
                Files.move(previous.toPath(), backup.resolve("ui")).parent.toFile()
            } catch (_: java.io.IOException) {
                previous
            }
        } finally {
            progress.cleanup(fresh, "")
        }
    }
}
