package org.pacjo.hedge.meristem

import java.io.File
import javax.script.ScriptEngineManager

// TODO: figure out a better way to call it then this mess
fun main(args: Array<String>) {
    val scriptPath = args.firstOrNull() ?: error("usage: generate <device.kts> [output.cpp]")
    val script = File(scriptPath)
    if (!script.isFile) error("no such script: $scriptPath")

    val engine = ScriptEngineManager(Meristem::class.java.classLoader).getEngineByExtension("kts")
        ?: error("no Kotlin script engine on the classpath, is kotlin(\"scripting-jsr223\") a dependency?")
    engine.eval(script.readText())

    val devices = Meristem.devices()
    if (devices.isEmpty()) error("script '$scriptPath' declares no device")

    val output = args.getOrNull(1)?.let(::File)
    if (output != null && devices.size > 1) {
        error("script '$scriptPath' declares ${devices.size} devices, but only one main.cpp was asked for")
    }

    for (device in devices) {
        val cpp = device.mainCpp()
        if (output == null) {
            println(cpp)
        } else {
            output.writeText(cpp)
            val counts = "${device.relays.size} relays, ${device.buttons.size} buttons"
            System.err.println("${output.path} <- '${device.name}' ($counts)")
        }
    }
}
