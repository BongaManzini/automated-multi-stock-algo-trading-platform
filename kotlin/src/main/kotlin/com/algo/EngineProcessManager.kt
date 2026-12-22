package com.algo

import java.io.File
import java.net.URI
import java.net.http.HttpClient
import java.net.http.HttpRequest
import java.net.http.HttpResponse
import java.time.Duration

object EngineProcessManager {
    private var process: Process? = null
    private val http = HttpClient.newBuilder()
        .connectTimeout(Duration.ofMillis(500))
        .build()

    private fun isHealthy(port: Int): Boolean {
        return try {
            val req = HttpRequest.newBuilder()
                .uri(URI.create("http://127.0.0.1:$port/health"))
                .timeout(Duration.ofMillis(500))
                .GET()
                .build()
            val resp = http.send(req, HttpResponse.BodyHandlers.ofString())
            resp.statusCode() == 200
        } catch (_: Exception) {
            false
        }
    }

    private fun locateEngineBinary(): File? {
        val isWin = System.getProperty("os.name").lowercase().contains("win")
        val exeName = if (isWin) "algo_engine.exe" else "algo_engine"

        val candidates = mutableListOf<File>()
        System.getenv("ALGO_ENGINE_BIN")?.let { candidates.add(File(it)) }
        System.getProperty("compose.application.resources.dir")?.let {
            candidates.add(File(it, exeName))
        }
        candidates.add(File("cpp/build/$exeName"))
        candidates.add(File("../cpp/build/$exeName"))
        candidates.add(File(exeName))

        return candidates.firstOrNull { it.exists() && it.isFile }
    }

    fun ensureRunning(port: Int = 8080) {
        if (isHealthy(port)) return

        val bin = locateEngineBinary() ?: return
        if (!bin.canExecute()) bin.setExecutable(true)

        val dataDir = File(System.getProperty("user.home"), ".algo-trading-terminal")
        if (!dataDir.exists()) dataDir.mkdirs()

        val cmd = listOf(
            bin.absolutePath,
            "--port", port.toString(),
            "--accounts", File(dataDir, "accounts.vault").absolutePath,
            "--telemetry", File(dataDir, "telemetry_audit.jsonl").absolutePath,
            "--universe", File(dataDir, "universe.json").absolutePath
        )

        val pb = ProcessBuilder(cmd)
            .directory(dataDir)
            .redirectErrorStream(true)
            .redirectOutput(File(dataDir, "engine.log"))

        process = pb.start()

        Runtime.getRuntime().addShutdownHook(Thread {
            stop()
        })

        // Wait up to 4 seconds for engine HTTP server to bind
        repeat(20) {
            if (isHealthy(port)) return
            Thread.sleep(200)
        }
    }

    fun stop() {
        process?.let { p ->
            if (p.isAlive) {
                p.destroy()
                if (!p.waitFor(2, java.util.concurrent.TimeUnit.SECONDS)) {
                    p.destroyForcibly()
                }
            }
        }
        process = null
    }
}
