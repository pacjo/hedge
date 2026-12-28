package org.pacjo.hedge.meristem

// so, dsl is all nice and pretty - this is the ugly part

private val IDENTIFIER = Regex("^[A-Za-z_][A-Za-z0-9_]*$")

// reserved names used by the generated code
private val RESERVED =
    setOf("setup", "loop", "main", "logger", "wifiManager", "restServer", "esphomeApi", "esphomeSwitches", "Serial", "String", "delay")

// gpio range
// TODO: esp8266 only, fix when adding esp32
private val PINS = 0..16

/** A route path that needs no escaping when it is put into a C++ string literal. */
private val PATH = Regex("^/[A-Za-z0-9/_-]*$")

/** Device name as an mDNS hostname, max 31 chars (ESPHome DeviceInfo name limit). */
private val HOSTNAME = Regex("^[A-Za-z0-9](?:[A-Za-z0-9-]{0,29}[A-Za-z0-9])?$")

/** Stable 32-bit entity key for Home Assistant. */
internal fun esphomeEntityKey(device: String, component: String): Long =
    // quick magic to convert to unsigned long range
    "$device/$component".hashCode().toLong() and 0xffffffffL

// magic for quoting
private const val QUOTE = "\\\""

fun Device.validate(): List<String> = buildList {
    if (name.isBlank()) add("device name must not be blank")
    if (description.any { it == '\n' || it == '\r' }) add("device description must be a single line")

    val components: List<Component> = relays + buttons // TODO: won't hold true for long
    if (components.isEmpty()) add("device '$name' has no components")

    val usedPins = mutableMapOf<Int, MutableList<String>>()
    for (component in components) {
        if (!IDENTIFIER.matches(component.name)) {
            add("component name '${component.name}' is not a valid C++ identifier (letters, digits, underscore)")
        }
        if (component.name in RESERVED) {
            add("component name '${component.name}' is reserved, the generated file uses that name itself")
        }
        if (component.pin !in PINS) {
            add("component '${component.name}' pin ${component.pin} is out of range ${PINS.first}..${PINS.last}")
        }
        usedPins.getOrPut(component.pin) { mutableListOf() } += component.name
    }
    for (relay in relays) {
        val ledPin = relay.led ?: continue
        val ledName = "${relay.name}Led"
        if (ledPin !in PINS) {
            add("component '$ledName' pin $ledPin is out of range ${PINS.first}..${PINS.last}")
        }
        if (components.any { it.name == ledName }) {
            add("component name '$ledName' is taken by the led of relay '${relay.name}'")
        }
        usedPins.getOrPut(ledPin) { mutableListOf() } += ledName
    }
    for ((pin, names) in usedPins) {
        if (names.size > 1) add("pin $pin is used by ${names.joinToString(" and ")}")
    }

    fun expectOwnRelay(owner: String, relay: Relay) {
        if (relay !in relays) add("$owner uses relay '${relay.name}' which is not part of device '$name'")
    }
    for (button in buttons) {
        for (action in button.onPress) {
            (action as? RelayAction)?.let { expectOwnRelay("button '${button.name}'", it.relay) }
        }
    }

    rest?.let { rest ->
        if (wifi == null) add("device '$name' serves a rest api but has no wifi")
        if (rest.routes.isEmpty()) add("device '$name' declares a rest api with no routes")

        val declared = mutableSetOf<String>()
        for (route in rest.routes) {
            if (!PATH.matches(route.path)) {
                add("route '${route.path}' must start with / and use letters, digits, '-', '_' or '/'")
            }
            val method = if (route is PostRoute) "post" else "get"
            if (!declared.add("$method ${route.path}")) {
                add("$method route '${route.path}' is declared twice")
            }
            if (route is GetRoute) {
                if (route.relays.isEmpty()) add("get route '${route.path}' reports no relay")
                route.relays.forEach { expectOwnRelay("get route '${route.path}'", it) }
            }
        }
    }

    esphome?.let { esphome ->
        if (wifi == null) add("device '$name' serves the esphome api but has no wifi")
        if (relays.isEmpty()) add("device '$name' exposes an esphome api but has no relay")
        if (!HOSTNAME.matches(name)) {
            add("device name '$name' must be a hostname (letters, digits, '-', max 31) for the esphome api")
        }
        val friendly = esphome.friendlyName.ifBlank { description.ifBlank { name } }
        if (friendly.any { it == '\n' || it == '\r' }) add("esphome friendly name must be a single line")
        val keys = (relays + buttons).map { esphomeEntityKey(name, it.name) }
        if (keys.size != keys.toSet().size) add("esphome entity keys collide for device '$name'")
    }

    wifi?.let {
        for (value in listOf(it.ssid, it.password)) {
            if (value.any { ch -> ch == '\n' || ch == '\r' }) add("wifi credentials must be a single line")
        }
    }
}

private fun Device.statements(actions: Actions): List<String> = actions.flatMap { action ->
    val relayAction = action as? RelayAction
    action.statements + (relayAction?.takeIf { it.relay.led != null }?.let {
        listOf("${it.relay.name}Led.${it.method}();")
    } ?: emptyList())
}

fun Device.mainCpp(): String {
    val errors = validate()
    require(errors.isEmpty()) {
        "device '$name' is invalid:\n" + errors.joinToString("\n") { "  - $it" }
    }

    return listOf(header(), declarations(), stomaDeclarations(), setup(), loop())
        .joinToString("\n\n") { it.joinToString("\n").trimEnd() }
        .trimEnd() + "\n"
}

private fun Device.header(): List<String> = buildList {
    add("// Generated by Meristem from '$name' - do not edit by hand.")
    if (description.isNotBlank()) add("// $description")
    add("")
    add("#include <Arduino.h>")
    add("#include <Cellular.h>")
    add("#include <Xylem.h>")
    if (wifi != null || rest != null || esphome != null) add("#include <Stoma.h>")
}

private fun Device.stomaDeclarations(): List<String> = buildList {
    wifi?.let {
        add("// wifi")
        add("Stoma::WiFiManager wifiManager(\"${it.ssid.cppString()}\", \"${it.password.cppString()}\");")
        add("")
    }
    if (rest != null) {
        add("// rest api")
        add("Stoma::RestServer restServer(80);")
        add("")
    }
    if (esphome != null) {
        add("// esphome api")
        add("Stoma::EsphomeApi esphomeApi;")
        add("const Stoma::SwitchEntity esphomeSwitches[] = {")
        for (relay in relays) {
            val key = esphomeEntityKey(name, relay.name)
            add("    // relay '${relay.name}'")
            add("    {")
            add("        \"${relay.name}\",")
            add("        \"${relay.name}\",")
            add("        " + java.lang.String.format("0x%08Xu", key) + ",")
            add("        []() -> bool { return ${relay.name}.isOn(); },")
            if (relay.led == null) {
                add("        [](bool state) { if (state) ${relay.name}.turnOn(); else ${relay.name}.turnOff(); },")
            } else {
                val on = "${relay.name}.turnOn(); ${relay.name}Led.turnOn();"
                val off = "${relay.name}.turnOff(); ${relay.name}Led.turnOff();"
                add("        [](bool state) { if (state) { $on } else { $off } },")
            }
            add("    },")
        }
        add("};")
        if (buttons.isNotEmpty()) {
            add("")
            add("const Stoma::BinarySensorEntity esphomeBinarySensors[] = {")
            for (button in buttons) {
                val key = esphomeEntityKey(name, button.name)
                add("    // button '${button.name}'")
                add("    {")
                add("        \"${button.name}\",")
                add("        \"${button.name}\",")
                add("        " + java.lang.String.format("0x%08Xu", key) + ",")
                add("        []() -> bool { return ${button.name}.isPressed(); },")
                add("    },")
            }
            add("};")
        }
        add("")
    }
}

private fun Device.declarations(): List<String> = buildList {
    for (relay in relays) {
        val default = if (relay.defaultOn) "on" else "off"
        add(comment("relay '${relay.name}' on GPIO${relay.pin}, default $default", relay.note))
        add("Cellular::SwitchedBinaryOutput ${relay.name}(${relay.pin}, ${if (relay.defaultOn) "true" else "false"}, ${if (relay.inverted) "true" else "false"});")
        add("")
    }
    for (relay in relays) {
        val ledPin = relay.led ?: continue
        add(comment("led '${relay.name}Led' on GPIO$ledPin (mirrors '${relay.name}', not exposed)", ""))
        add("Cellular::SwitchedBinaryOutput ${relay.name}Led($ledPin, ${if (relay.defaultOn) "true" else "false"}, ${if (relay.ledInverted) "true" else "false"});")
        add("")
    }
    for (button in buttons) {
        add(comment("button '${button.name}' on GPIO${button.pin}", button.note))
        add("Cellular::MomentaryBinaryInput ${button.name}(${button.pin});")
        add("")
    }
}

private fun Device.setup(): List<String> = buildList {
    add("void setup() {")
    add("    delay(1000);") // TODO: remove
    add("")
    add("    logger.init(9600);")
    if (wifi != null) add("    wifiManager.init();")

    val wiredButtons = buttons.filter { it.onPress.isNotEmpty() }
    if (wiredButtons.isNotEmpty()) {
        add("")
        add("    // logic")
        for (button in wiredButtons) {
            add("    ${button.name}.onClick([]() {")
            for (statement in statements(button.onPress)) {
                add("        $statement")
            }
            add("    });")
        }
    }

    add("")
    add("    // cellular init")
    for (relay in relays) add("    ${relay.name}.init();")
    for (relay in relays) if (relay.led != null) add("    ${relay.name}Led.init();")
    for (button in buttons) add("    ${button.name}.init();")
    add("    logger.i(\"Main\", \"Cellular init done\");")

    if (rest != null || esphome != null) {
        add("")
        add("    // stoma init")
        if (rest != null) add("    restServer.init();")
        esphome?.let {
            val friendly = it.friendlyName.ifBlank { description.ifBlank { name } }
            val binarySensors = if (buttons.isNotEmpty()) ", esphomeBinarySensors, ${buttons.size}" else ""
            add("    esphomeApi.begin(\"${name.cppString()}\", \"${friendly.cppString()}\", esphomeSwitches, ${relays.size}$binarySensors);")
        }
        add("    logger.i(\"Main\", \"Stoma init done\");")
    }
    rest?.let {
        add("")
        add("    // api")
        it.routes.forEachIndexed { index, route ->
            if (index > 0) add("")
            addAll(route.render(this@setup).map { line -> "    $line" })
        }
    }
    add("}")
}

private fun Route.render(device: Device): List<String> = when (this) {
    is PostRoute -> buildList {
        add("restServer.onPost(\"$path\", []() {")
        for (statement in device.statements(actions)) {
            add("    $statement")
        }
        add("});")
    }

    is GetRoute -> buildList {
        add("restServer.onGet(\"$path\", []() -> String {")
        add("""    String body = "{";""")
        relays.forEachIndexed { index, relay ->
            val separator = if (index > 0) "," else ""
            add("""    body += "$separator$QUOTE${relay.name}$QUOTE:";""")
            add("    body += (${relay.name}.isOn() ? \"true\" : \"false\");")
        }
        add("""    body += "}";""")
        add("    return body;")
        add("});")
    }
}

private fun Device.loop(): List<String> = buildList {
    add("void loop() {")
    if (buttons.isNotEmpty()) {
        add("    // cellular ticks")
        for (b in buttons) add("    ${b.name}.tick();")
        add("")
    }
    if (rest != null || esphome != null) {
        add("    // stoma ticks")
        if (rest != null) add("    restServer.tick();")
        if (esphome != null) add("    esphomeApi.tick();")
        add("")
    }
    add("    delay(10); // yield to background tasks")
    add("}")
}

private fun comment(summary: String, note: String) =
    if (note.isBlank()) "// $summary" else "// $summary - $note"

private fun String.cppString() =
    replace("\\", "\\\\").replace("\"", "\\\"")
