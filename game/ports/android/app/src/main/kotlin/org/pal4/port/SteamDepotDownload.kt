package org.pal4.port

import `in`.dragonbra.javasteam.enums.EDepotFileFlag
import `in`.dragonbra.javasteam.enums.EResult
import `in`.dragonbra.javasteam.steam.cdn.DepotChunk
import `in`.dragonbra.javasteam.steam.cdn.Server
import `in`.dragonbra.javasteam.steam.handlers.steamapps.PICSRequest
import `in`.dragonbra.javasteam.steam.handlers.steamapps.SteamApps
import `in`.dragonbra.javasteam.steam.handlers.steamcontent.SteamContent
import `in`.dragonbra.javasteam.steam.steamclient.SteamClient
import `in`.dragonbra.javasteam.types.ChunkData
import `in`.dragonbra.javasteam.types.DepotManifest
import `in`.dragonbra.javasteam.types.FileData
import `in`.dragonbra.javasteam.util.Strings
import kotlinx.coroutines.asCoroutineDispatcher
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.delay
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import okhttp3.Call
import okhttp3.Callback
import okhttp3.HttpUrl
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.Response
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.nio.file.Files
import java.security.MessageDigest
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicInteger
import java.util.zip.ZipInputStream
import kotlin.coroutines.resume
import kotlin.coroutines.resumeWithException

/** Obtain the current authorized manifest before inspecting installed files or partial downloads. */
internal object SteamDepotDownload {
    private const val APP = 681820
    private const val DEPOT = 681821
    private const val WORKERS = 3
    private const val MAX_MANIFEST = 8 * 1024 * 1024

    suspend fun download(client: SteamClient, root: File, other: File?, destination: File,
                         cpks: Map<String, String>, progress: SteamProgress): SteamResourcePlan {
        progress.status("正在获取 Steam 游戏授权和资源清单…")
        // JavaSteam keeps a large LZMA window per decoder thread. Bound its lifetime and count.
        return Executors.newFixedThreadPool(WORKERS).asCoroutineDispatcher().use { dispatcher ->
            withContext(dispatcher) {
                val apps = client.getHandler<SteamApps>() ?: throw IOException("Steam 应用服务不可用")
                val content = client.getHandler<SteamContent>() ?: throw IOException("Steam 内容服务不可用")
                val license = attempt("获取 Steam 游戏授权失败") {
                    apps.getDepotDecryptionKey(DEPOT, APP).await()
                }
                if (license.result != EResult.OK || license.depotID != DEPOT || license.depotKey.size != 32) {
                    throw IOException("Steam 未授予下载权限，请确认当前账号拥有《仙剑奇侠传四》")
                }
                try {
                    val gid = attempt("读取 Steam 公开版本失败") {
                        val token = apps.picsGetAccessTokens(APP).await().appTokens[APP] ?: 0L
                        val info = apps.picsGetProductInfo(PICSRequest(APP, token)).await()
                        val app = info.results.firstNotNullOf { it.apps[APP] }
                        val branch = app.keyValues["depots"][DEPOT.toString()]["manifests"]["public"]
                        (branch["gid"].value ?: branch.value)!!.toULong().also { check(it != 0uL) }
                    }
                    val hosts = attempt("无法获取 Steam 内容服务器") {
                        content.getServersForSteamPipe(parentScope = this).await()
                            .filter { !it.useAsProxy && it.type in setOf("CDN", "SteamCache") &&
                                (it.allowedAppIds.isEmpty() || APP in it.allowedAppIds) }
                            .sortedWith(compareByDescending<Server> {
                                it.protocol == Server.ConnectionProtocol.HTTPS
                            }.thenBy { it.weightedLoad })
                            .mapNotNull { it.vHost?.takeIf(String::isNotBlank) ?: it.host }
                            .filter { it.isNotBlank() }.distinct().take(6).also { check(it.isNotEmpty()) }
                    }
                    val code = attempt("Steam 未授予资源清单访问权限") {
                        content.getManifestRequestCode(DEPOT, APP, gid.toLong(), "public", parentScope = this)
                            .await().toULong().also { check(it != 0uL) }
                    }
                    val cdn = SteamCdn(client.configuration.httpClient, content, hosts, license.depotKey)
                    val files = selectResources(cdn.manifest(gid, code))
                    SteamResourcePlan.prepare(destination, files, cpks, progress,
                        ready = { UserDataPackage.readinessError(destination.toPath()).isEmpty() }
                    ) { missing ->
                        try {
                            progress.downloading("正在下载并核验游戏数据", "正在确认下载结果…",
                                missing.values.sumOf { it.totalSize }) { stats ->
                                transfer(root.canonicalFile, other, missing, cdn, stats)
                            }
                        } catch (e: IOException) {
                            if (e is DownloadFailure) throw e
                            throw IOException("写入 Steam 资源失败，请检查存储空间和目录权限")
                        }
                    }
                } finally {
                    license.depotKey.fill(0)
                }
            }
        }
    }

    private class DownloadFailure(message: String) : IOException(message)

    private suspend fun <T : Any> attempt(
        message: String,
        block: suspend kotlinx.coroutines.CoroutineScope.(Int) -> T,
    ): T {
        repeat(4) { n ->
            currentCoroutineContext().ensureActive()
            if (n > 0) delay(500L shl (n - 1))
            try {
                withTimeoutOrNull(45_000) { block(n) }?.let { return it }
            } catch (_: Exception) {
                // Preserve caller cancellation, but never propagate URLs, request codes or tokens.
                currentCoroutineContext().ensureActive()
            }
        }
        throw DownloadFailure(message)
    }

    private val extensions = mapOf(
        "Common" to setOf("hnt"), "cursor" to setOf("cur", "curx", "ani", "ico"),
        "Music" to setOf("smp"), "PALSound" to setOf("mp3", "wav"), "PALWorld" to setOf("cpk"),
    )
    private val part = Regex("[a-zA-Z0-9_-][a-zA-Z0-9_.-]{0,254}")

    internal fun selectResources(manifest: DepotManifest): Map<String, FileData> {
        val files = manifest.files.filterNot { EDepotFileFlag.Directory in it.flags }
        val hasSound = files.any { it.fileName.replace('\\', '/').startsWith("gamedata/PALSound/", true) }
        val seen = hashSetOf<String>()
        val result = mutableMapOf<String, FileData>()
        fun invalid(): Nothing = throw IOException("Steam 游戏资源清单不完整或路径异常")
        for (file in files) {
            val path = file.fileName.replace('\\', '/')
            val parts = when {
                path.startsWith("gamedata/", true) -> path.split('/').drop(1)
                !hasSound && path.startsWith("gamepatch/gamedata/PALSound/", true) -> path.split('/').drop(2)
                else -> continue
            }
            val ext = parts.last().substringAfterLast('.', "").lowercase()
            val name = if (parts.size == 1 && ext == "cpk") {
                parts.first().lowercase()
            } else {
                val dir = extensions.keys.find { it.equals(parts.first(), true) } ?: continue
                if (parts.size < 2 || ext !in extensions.getValue(dir)) continue
                dir + "/" + parts.drop(1).joinToString("/")
            }
            if (!file.linkTarget.isNullOrEmpty() || EDepotFileFlag.Symlink in file.flags ||
                parts.any { !part.matches(it) || it.endsWith('.') } || path.length > 1024 ||
                !seen.add(name.lowercase()) || file.fileHash.size != 20 || file.totalSize !in 1L..Int.MAX_VALUE.toLong()
            ) invalid()
            file.chunks.sortBy { it.offset }
            var offset = 0L
            for (chunk in file.chunks) {
                if (chunk.offset != offset || chunk.chunkID?.size != 20 ||
                    chunk.compressedLength !in 1..2097152 || chunk.uncompressedLength !in 1..1048576
                ) invalid()
                offset += chunk.uncompressedLength
            }
            if (offset != file.totalSize) invalid()
            result["gamedata/$name"] = file
        }
        if (seen.count { it.endsWith(".cpk") } != 85 ||
            extensions.keys.any { dir -> seen.none { it.startsWith("${dir.lowercase()}/") } }
        ) invalid()
        return result
    }

    private suspend fun transfer(
        root: File, other: File?, files: Map<String, FileData>, cdn: SteamCdn, stats: SteamDownloadStats,
    ) = coroutineScope {
        val cache = SteamDownloadCache(root, other, files.values)
        val queue = files.entries.sortedByDescending { it.value.totalSize }
        val index = AtomicInteger()
        repeat(WORKERS) {
            launch {
                while (true) {
                    currentCoroutineContext().ensureActive()
                    val (path, file) = queue.getOrNull(index.getAndIncrement()) ?: break
                    val target = File(root, path)
                    if (target.canonicalFile != target || Files.isSymbolicLink(target.toPath())) {
                        throw DownloadFailure("Steam 临时目录存在不安全的路径")
                    }
                    if (target.isFile && target.length() == file.totalSize && matches(target, file.fileHash)) {
                        stats.advance(file.totalSize, false)
                        continue
                    }
                    Files.createDirectories(target.parentFile!!.toPath())
                    cache.receive(path, file, stats::advance) { cdn.chunk(it, stats) }
                }
            }
        }
    }

    private suspend fun matches(file: File, expected: ByteArray): Boolean {
        val digest = MessageDigest.getInstance("SHA-1")
        file.inputStream().use { input ->
            val buffer = ByteArray(65536)
            while (true) {
                currentCoroutineContext().ensureActive()
                val n = input.read(buffer)
                if (n < 0) break
                digest.update(buffer, 0, n)
            }
        }
        return digest.digest().contentEquals(expected)
    }

    // JavaSteam 1.8's CDN client logs signed URLs and formats unsigned manifest IDs as signed.
    // Use the session HTTP pool directly, with HTTPS only, bounded reads and cancellable calls.
    private class SteamCdn(
        client: OkHttpClient, val content: SteamContent, val hosts: List<String>, val key: ByteArray,
    ) {
        private val http = client.newBuilder().followRedirects(false).cache(null)
            .callTimeout(30, TimeUnit.SECONDS).build()
        private val tokens = ConcurrentHashMap<String, String>()
        private val next = AtomicInteger()

        suspend fun manifest(gid: ULong, code: ULong): DepotManifest =
            attempt("下载或校验 Steam 资源清单失败") { n ->
                val zip = fetch(hosts[n % hosts.size], "manifest/$gid/5/$code", MAX_MANIFEST)
                val manifest = ZipInputStream(zip.inputStream()).use {
                    check(it.nextEntry != null)
                    DepotManifest.deserialize(it.bounded(MAX_MANIFEST))
                }
                check(manifest.depotID == DEPOT && manifest.manifestGID.toULong() == gid)
                check(!manifest.filenamesEncrypted || manifest.decryptFilenames(key))
                manifest
            }

        suspend fun chunk(info: ChunkData, stats: SteamDownloadStats): ByteArray {
            val first = next.getAndIncrement()
            val id = Strings.toHex(info.chunkID!!).lowercase()
            return attempt("Steam 资源分块下载或校验失败，请检查网络后重试") { n ->
                val data = fetch(hosts[(first + n) % hosts.size], "chunk/$id", info.compressedLength, stats)
                check(data.size == info.compressedLength)
                val plain = ByteArray(info.uncompressedLength)
                check(DepotChunk.process(info, data, plain, key) == plain.size)
                check(MessageDigest.getInstance("SHA-1").digest(plain).contentEquals(info.chunkID))
                plain
            }
        }

        private suspend fun fetch(
            host: String, path: String, limit: Int, stats: SteamDownloadStats? = null,
        ): ByteArray = coroutineScope {
            val url = HttpUrl.Builder().scheme("https").host(host).addPathSegments("depot/$DEPOT/$path")
            request(url.encodedQuery(tokens[host]).build(), limit, stats)?.let { return@coroutineScope it }
            val auth = content.getCDNAuthToken(APP, DEPOT, host, parentScope = this).await()
            check(auth.result == EResult.OK && auth.token.isNotBlank())
            val token = auth.token.removePrefix("?")
            tokens[host] = token
            checkNotNull(request(url.encodedQuery(token).build(), limit, stats))
        }

        private suspend fun request(
            url: HttpUrl, limit: Int, stats: SteamDownloadStats?,
        ): ByteArray? = suspendCancellableCoroutine { wait ->
            val call = http.newCall(Request.Builder().url(url).build())
            wait.invokeOnCancellation { call.cancel() }
            call.enqueue(object : Callback {
                override fun onFailure(call: Call, e: IOException) = wait.resumeWithException(e)
                override fun onResponse(call: Call, response: Response) {
                    val data = try {
                        response.use {
                            if (it.code == 403 || it.code == 401) null else {
                                check(it.isSuccessful)
                                val input = it.body.byteStream()
                                (stats?.network(input) ?: input).bounded(limit)
                            }
                        }
                    } catch (e: Exception) {
                        wait.resumeWithException(e)
                        return
                    }
                    wait.resume(data)
                }
            })
        }

        private fun InputStream.bounded(limit: Int): ByteArray {
            val data = ByteArray(limit)
            var size = 0
            while (size < limit) {
                val n = read(data, size, limit - size)
                if (n < 0) return data.copyOf(size)
                size += n
            }
            check(read() == -1)
            return data
        }
    }
}
