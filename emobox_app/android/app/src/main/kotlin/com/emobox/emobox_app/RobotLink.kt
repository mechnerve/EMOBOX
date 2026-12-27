package com.emobox.emobox_app

import android.annotation.SuppressLint
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.util.Log
import org.json.JSONObject
import java.util.TimeZone
import java.util.UUID

/**
 * Background Bluetooth link to the robot, owned by the notification service.
 * Works without the app's screen. If the app screen is connected too, Android
 * shares the same radio link between both.
 *
 * Steps: connect -> find the EMOBOX service -> ask for bigger packets (max 2 s)
 * -> ready. A stuck step is restarted by a watchdog.
 *
 * 2.5.1: when the robot is away, the link no longer retries on a timer (which could
 * leave a minute-long gap after the robot came back): Android waits for the robot in
 * the background and connects the moment it is in range. Notifications older than
 * 2 minutes are dropped instead of shown late, and a link whose writes get stuck is
 * reopened. Rules in LinkPolicy.kt.
 */
@SuppressLint("MissingPermission")   // checked in hasPermission()
object RobotLink {
    private const val TAG = "EMOBOX-link"
    private val SERVICE: UUID = UUID.fromString("6e7b0001-5d1e-4c6a-9a43-454d4f424f58")
    private val CMD: UUID = UUID.fromString("6e7b0002-5d1e-4c6a-9a43-454d4f424f58")

    private enum class St { IDLE, CONNECTING, DISCOVERING, MTU, READY }

    private val main = Handler(Looper.getMainLooper())
    private var ctx: Context? = null
    private var gatt: BluetoothGatt? = null
    private var cmd: BluetoothGattCharacteristic? = null
    private var state = St.IDLE
    private var stepStarted = 0L
    private var failedAttempts = 0
    private var autoConnecting = false
    private var writing = false
    private var writeStarted = 0L
    private var badWrites = 0
    private var retryPending = false
    private val queue = ArrayDeque<LinkPolicy.Item>()

    /** Last status, shown in the app's Alerts tab. */
    @Volatile var status: String = "off"
        private set

    val ready: Boolean get() = state == St.READY

    fun hasPermission(c: Context): Boolean =
        Build.VERSION.SDK_INT < 31 ||
            c.checkSelfPermission("android.permission.BLUETOOTH_CONNECT") == PackageManager.PERMISSION_GRANTED

    /** Start (or keep) the link to the saved robot. Safe to call often. */
    fun start(context: Context) {
        main.post { startNow(context.applicationContext) }
    }

    fun stop() {
        main.post { closeGatt(); state = St.IDLE; queue.clear(); setStatus("off") }
    }

    /** Queue a JSON message; sent now if connected, else when the robot comes back. */
    fun send(json: String, notification: Boolean = true) {
        main.post {
            queue.addLast(LinkPolicy.Item(json.toByteArray(Charsets.UTF_8), System.currentTimeMillis(), notification))
            LinkPolicy.prune(queue, System.currentTimeMillis())
            val c = ctx
            if (state == St.IDLE && c != null) startNow(c)          // try at once
            pump()
        }
    }

    // ------------------------------------------------------------------ internals
    private fun setStatus(s: String) { status = s; Log.i(TAG, s) }

    private fun startNow(c: Context) {
        ctx = c
        main.removeCallbacks(watchdog)
        main.postDelayed(watchdog, 3_000L)
        val addr = Prefs.address(c)
        if (state != St.IDLE) {
            // already working on it - unless the robot changed or forwarding was switched off
            val cur = try { gatt?.device?.address } catch (e: Exception) { null }
            if (Prefs.enabled(c) && addr.equals(cur, ignoreCase = true)) return
            closeGatt(); state = St.IDLE
        }
        if (addr.isEmpty()) { setStatus("no robot saved - connect once from the app"); return }
        if (!Prefs.enabled(c)) { setStatus("forwarding is off"); return }
        if (!hasPermission(c)) { setStatus("no Bluetooth permission"); return }
        val mgr = c.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager?
        val adapter: BluetoothAdapter? = mgr?.adapter
        if (adapter == null || !adapter.isEnabled) { failedAttempts++; setStatus("phone Bluetooth is off"); retryLater(); return }
        if (!BluetoothAdapter.checkBluetoothAddress(addr)) { setStatus("bad robot address"); return }
        try {
            val dev = adapter.getRemoteDevice(addr)
            closeGatt()
            autoConnecting = LinkPolicy.useAutoConnect(failedAttempts)
            state = St.CONNECTING
            stepStarted = System.currentTimeMillis()
            setStatus(if (autoConnecting) "waiting for the robot to be in range..." else "connecting...")
            gatt = if (Build.VERSION.SDK_INT >= 23) dev.connectGatt(c, autoConnecting, callback, BluetoothDevice.TRANSPORT_LE)
                   else dev.connectGatt(c, autoConnecting, callback)
        } catch (e: SecurityException) {
            setStatus("no Bluetooth permission"); state = St.IDLE
        } catch (e: Exception) {
            setStatus("connect error: ${e.message}"); state = St.IDLE; retryLater()
        }
    }

    private fun retryLater() {
        val c = ctx ?: return
        if (retryPending) return
        retryPending = true
        main.postDelayed({ retryPending = false; if (state == St.IDLE) startNow(c) }, LinkPolicy.retryDelay(failedAttempts))
    }

    private fun closeGatt() {
        val g = gatt
        gatt = null; cmd = null; writing = false; badWrites = 0
        if (g != null) {
            try { g.disconnect() } catch (_: Exception) {}
            try { g.close() } catch (_: Exception) {}
        }
    }

    private fun fail(why: String) {
        setStatus(why)
        failedAttempts++
        closeGatt()
        state = St.IDLE
        retryLater()
    }

    /** Runs every 3 s while active: restarts any step that is stuck. */
    private val watchdog: Runnable = object : Runnable {
        override fun run() {
            val now = System.currentTimeMillis()
            val age = now - stepStarted
            when (state) {
                St.CONNECTING -> if (age > LinkPolicy.connectTimeout(autoConnecting)) {
                    if (autoConnecting) { failedAttempts = maxOf(failedAttempts, 1); closeGatt(); state = St.IDLE; ctx?.let { startNow(it) } }
                    else fail("robot not found - waiting for it in the background")
                }
                St.DISCOVERING -> if (age > 10_000L) fail("service search stuck - retrying")
                St.MTU -> if (age > 2_000L) becomeReady()          // carry on with small packets
                St.READY -> {
                    if (writing && now - writeStarted > LinkPolicy.WRITE_TIMEOUT_MS) {
                        writing = false
                        if (++badWrites >= LinkPolicy.BAD_WRITES_BEFORE_RECONNECT) fail("link stuck - reconnecting")
                        else pump()
                    }
                    LinkPolicy.prune(queue, now)
                }
                St.IDLE -> {}
            }
            if (state != St.IDLE) main.postDelayed(this, 3_000L)
        }
    }

    private fun becomeReady() {
        if (state == St.READY) return
        state = St.READY
        failedAttempts = 0
        badWrites = 0
        setStatus("connected")
        LinkPolicy.prune(queue, System.currentTimeMillis())
        syncTime()
        pump()
    }

    private fun pump() {
        if (state != St.READY || writing || queue.isEmpty()) return
        val g = gatt ?: return
        val ch = cmd ?: return
        val item = queue.removeFirst()
        val ok = try {
            @Suppress("DEPRECATION")
            ch.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT   // with reply; Android splits long ones
            @Suppress("DEPRECATION")
            ch.setValue(item.data)
            @Suppress("DEPRECATION")
            g.writeCharacteristic(ch)
        } catch (e: Exception) { false }
        if (ok) {
            writing = true
            writeStarted = System.currentTimeMillis()
        } else {
            queue.addFirst(item)
            main.postDelayed({ pump() }, 300L)
        }
    }

    private fun syncTime() {
        val now = System.currentTimeMillis()
        val tz = TimeZone.getDefault().getOffset(now) / 60000
        val j = JSONObject().put("c", "time").put("t", now / 1000).put("tz", tz).toString()
        queue.addFirst(LinkPolicy.Item(j.toByteArray(Charsets.UTF_8), now, false))
    }

    private val callback: BluetoothGattCallback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            main.post {
                if (g != gatt) return@post
                if (newState == BluetoothProfile.STATE_CONNECTED) {
                    state = St.DISCOVERING
                    stepStarted = System.currentTimeMillis()
                    setStatus("finding EMOBOX service...")
                    // small pause helps on some phones before service discovery
                    main.postDelayed({
                        try { if (gatt == g && !g.discoverServices()) fail("service search failed") }
                        catch (e: Exception) { fail("service search error") }
                    }, 400L)
                } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                    // robot switched off or carried away: wait for it in the background
                    if (state == St.READY) failedAttempts = 0
                    fail(if (state == St.CONNECTING) "robot not reachable ($status) - waiting for it"
                         else "disconnected ($status) - waiting for the robot")
                }
            }
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            main.post {
                if (g != gatt) return@post
                val ch = g.getService(SERVICE)?.getCharacteristic(CMD)
                if (ch == null) { fail("EMOBOX service not found (status $status)"); return@post }
                cmd = ch
                // ask for bigger packets; if the phone never answers, the watchdog continues after 2 s
                state = St.MTU
                stepStarted = System.currentTimeMillis()
                val asked = try { g.requestMtu(247) } catch (e: Exception) { false }
                if (!asked) becomeReady()
            }
        }

        override fun onMtuChanged(g: BluetoothGatt, mtu: Int, status: Int) {
            main.post {
                if (g != gatt) return@post
                Log.i(TAG, "mtu $mtu (status $status)")
                becomeReady()
            }
        }

        override fun onCharacteristicWrite(g: BluetoothGatt, ch: BluetoothGattCharacteristic, status: Int) {
            main.post {
                if (g != gatt) return@post
                writing = false
                if (status != BluetoothGatt.GATT_SUCCESS) {
                    Log.w(TAG, "write status $status")
                    if (++badWrites >= LinkPolicy.BAD_WRITES_BEFORE_RECONNECT) { fail("writes failing ($status) - reconnecting"); return@post }
                } else badWrites = 0
                pump()
            }
        }
    }
}

/** Settings the Flutter app saves for the background service. */
object Prefs {
    private fun p(c: Context) = c.getSharedPreferences("emobox_native", Context.MODE_PRIVATE)
    fun address(c: Context): String = p(c).getString("addr", "") ?: ""
    fun enabled(c: Context): Boolean = p(c).getBoolean("enabled", false)
    fun otherApps(c: Context): Boolean = p(c).getBoolean("other", false)
    fun allowed(c: Context): Set<String> = p(c).getStringSet("allowed", emptySet()) ?: emptySet()
    fun labels(c: Context): JSONObject =
        try { JSONObject(p(c).getString("labels", "{}") ?: "{}") } catch (e: Exception) { JSONObject() }

    fun save(c: Context, m: Map<*, *>) {
        val e = p(c).edit()
        (m["addr"] as? String)?.let { e.putString("addr", it) }
        (m["enabled"] as? Boolean)?.let { e.putBoolean("enabled", it) }
        (m["other"] as? Boolean)?.let { e.putBoolean("other", it) }
        (m["allowed"] as? List<*>)?.let { l -> e.putStringSet("allowed", l.filterIsInstance<String>().toSet()) }
        (m["labels"] as? Map<*, *>)?.let { l ->
            val o = JSONObject()
            l.forEach { (k, v) -> o.put(k.toString(), v.toString()) }
            e.putString("labels", o.toString())
        }
        e.apply()
    }
}
