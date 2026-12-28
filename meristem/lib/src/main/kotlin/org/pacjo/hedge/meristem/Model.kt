package org.pacjo.hedge.meristem

@DslMarker
annotation class Hedge

sealed interface Action {
    // list of C++ statement(s) run on the device
    val statements: List<String>
}

typealias Actions = List<Action>

internal data class RelayAction(val relay: Relay, val method: String) : Action {
    override val statements get() = listOf("${relay.name}.$method();")
}

fun toggle(vararg relays: Relay): Actions = relays.map { RelayAction(it, "toggle") }

fun turnOn(vararg relays: Relay): Actions = relays.map { RelayAction(it, "turnOn") }

fun turnOff(vararg relays: Relay): Actions = relays.map { RelayAction(it, "turnOff") }

@Hedge
sealed interface Component {
    val name: String
    val pin: Int

    // free text for the comment above declaration
    val note: String
}

// Cellular::SwitchedBinaryOutput
@Hedge
class Relay internal constructor(
    override val name: String,
    override val pin: Int,
    /** State the relay has after power on / reset. */
    val defaultOn: Boolean = false,
    /** The output is active-low. */
    val inverted: Boolean = false,
    /** GPIO of this socket's indicator LED, if it has one. */
    val led: Int? = null,
    val ledInverted: Boolean = true,
    override val note: String = "",
) : Component

// Cellular::MomentaryBinaryInput
@Hedge
class Button internal constructor(
    override val name: String,
    override val pin: Int,
    override val note: String = "",
) : Component {
    var onPress: Actions = emptyList()
}

// Stoma::RestServer
sealed interface Route {
    val path: String
}

internal data class PostRoute(override val path: String, val actions: Actions) : Route

internal data class GetRoute(override val path: String, val relays: List<Relay>) : Route

@Hedge
class Rest internal constructor() {
    val routes = mutableListOf<Route>()

    fun post(path: String, actions: Actions) {
        routes += PostRoute(path, actions)
    }

    fun get(path: String, vararg relays: Relay) {
        routes += GetRoute(path, relays.toList())
    }
}

// Stoma::WiFiManager
data class Wifi(val ssid: String, val password: String)

// Stoma::EsphomeApi
@Hedge
class Esphome internal constructor() {
    /** Defaults to the device description, then the device name. */
    var friendlyName: String = ""
}

@Hedge
class Device internal constructor(
    val name: String,
    val description: String = "",
) {
    val relays = mutableListOf<Relay>()
    val buttons = mutableListOf<Button>()
    var wifi: Wifi? = null
    var rest: Rest? = null
    var esphome: Esphome? = null

    fun relay(name: String, pin: Int, defaultOn: Boolean = false, inverted: Boolean = false,
              led: Int? = null, ledInverted: Boolean = true, note: String = ""): Relay =
        Relay(name, pin, defaultOn, inverted, led, ledInverted, note).also { relays += it }

    fun button(name: String, pin: Int, note: String = "", block: Button.() -> Unit = {}): Button =
        Button(name, pin, note).apply(block).also { buttons += it }

    // wifi config as dsl block
    fun wifi(ssid: String, password: String) {
        wifi = Wifi(ssid, password)
    }

    // REST API server, needs [wifi]
    fun rest(block: Rest.() -> Unit) {
        rest = Rest().apply(block)
    }

    // ESPHome native API for Home Assistant, needs [wifi] and relays
    fun esphome(block: Esphome.() -> Unit = {}) {
        esphome = Esphome().apply(block)
    }
}

// internal device registry
object Meristem {

    private val declared = mutableListOf<Device>()

    internal fun register(device: Device) {
        declared += device
    }

    fun devices(): List<Device> = declared.toList()

    // some workarounds required for testing
    fun clear() {
        declared.clear()
    }
}

// and finally - dsl entrypoint
fun device(name: String, description: String = "", block: Device.() -> Unit): Device =
    Device(name, description).apply(block).also { Meristem.register(it) }
