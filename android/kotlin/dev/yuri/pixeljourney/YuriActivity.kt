package dev.yuri.pixeljourney

import android.app.NativeActivity
import android.os.Bundle
import android.system.Os
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.StandardCopyOption

/** 在 NativeActivity 加载应用库前准备工作目录和资源。 */
class YuriActivity : NativeActivity() {
    private companion object {
        var filesPrepared = false
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        if (!filesPrepared) {
            val directory = filesDir.toPath()
            Os.setenv("YURI_FILES_DIR", directory.toString(), true)
            extractResources(directory, "resources")
            filesPrepared = true
        }
        super.onCreate(savedInstanceState)
    }

    /** 保持 APK 内的目录结构，供原生代码按相对路径读取资源。 */
    private fun extractResources(directory: Path, name: String) {
        val children = assets.list(name).orEmpty()
        val target = directory.resolve(name)
        if (children.isNotEmpty()) {
            Files.createDirectories(target)
            for (child in children) {
                extractResources(directory, "$name/$child")
            }
        } else if (name != "resources") {
            assets.open(name).use { Files.copy(it, target, StandardCopyOption.REPLACE_EXISTING) }
        }
    }
}
