package com.emobox.emobox_app

import android.Manifest
import android.annotation.SuppressLint
import android.bluetooth.*
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.util.Log
import org.json.JSONObject
import java.util.ArrayDeque
import java.util.TimeZone
import java.util.UUID

/**
 * Background Bluetooth link to the robot, owned by the notification service.
 * It runs without the app's screen: Android keeps the notification service alive
 * and reconnects by itself (autoConnect) whenever the robot is in range.
 * If the app screen is also connected, Android shares the same radio link.
 */
@SuppressLint("MissingPermission")   // checked in hasPermission()
object RobotLink {
    private const val TAG = "EMOBOX-link"
    private val SERVICE = UUID.fromString("6e7b0001-5d1e-4c6a-9a43-454d4f424f58")
    private val CMD = UUID.fromString("6e7b0002-5d1e-4c6a-9a43-454d4f424f58")

    private val main = Handler(Looper.getMainLooper())
    private var ctx: Context? = null
    private var gatt: BluetoothGatt? = null
    private var cmd: BluetoothGattCharacteristic? = null
    private var address: String = ""
    private var mtu = 23
    private var writing = false
    private val queue = ArrayDeque<ByteArray>()

    val ready: Boolean get() = cmd != null

    /** Biggest message to build (Android splits longer writes itself if the link is still small). */
    val maxPayload: Int get() = if (cmd == null) 240 else (mtu - 3).coerceIn(20, 240)

    fun hasPermission(c: Context): Boolean =
        Build.VERSION.SDK_INT < 31 ||
            c.checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) == PackageManager.PERMISSION_GRANTED

    /** Start (or keep) a link to the saved robot. Safe to call often. */
    fun start(context: Context): Boolean = main.post {
        val c = context.applicationContext
        ctx = c
        val addr = Prefs.address(c)
        if (addr.isEmpty() || !Prefs.enabled(c) || !hasPermission(c)) { stop(); return@post }
        if (gatt != null && addr == address) return@post          // already running
        stop()
        val adapter = (c.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager).adapter ?: return@post
        if (!adapter.isEnabled || !BluetoothAdapter.checkBluetoothAddress(addr)) return@post
        address = addr
        Log.i(TAG, "linking to $addr")
        try {
            // autoConnect = true: Android connects whenever the robot shows up, without scanning
            val dev = adapter.getRemoteDevice(addr)
            gatt = if (Build.VERSION.SDK_INT >= 23) dev.connectGatt(c, true, callback, BluetoothDevice.TRANSPORT_LE)
                   else dev.connectGatt(c, true, callback)
        } catch (e: SecurityException) {
            Log.w(TAG, "no permission", e)
        }
    }

    fun stop() {
        try { gatt?.disconnect(); gatt?.close() } catch (_: SecurityException) {}
        gatt = null; cmd = null; writing = false; queue.clear(); address = ""
    }

    /** Queue a JSON message; sent now if connected, else when the robot comes back (max 5 kept). */
    fun send(json: String): Boolean = main.post {
        val bytes = json.toByteArray(Charsets.UTF_8)
        while (queue.size >= 5) queue.removeFirst()
        queue.addLast(bytes)
        pump()
    }

    private fun pump() {
        val g = gatt ?: return
        val ch = cmd ?: return
        if (writing || queue.isEmpty()) return
        val data = queue.removeFirst()
        writing = try {
            if (Build.VERSION.SDK_INT >= 33) {
                g.writeCharacteristic(ch, data, BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT) == BluetoothStatusCodes.SUCCESS
            } else {
                @Suppress("DEPRECATION")
                ch.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
                @Suppress("DEPRECATION")
                ch.value = data
                @Suppress("DEPRECATION")
                g.writeCharacteristic(ch)
            }
        } catch (e: SecurityException) { false }
        if (!writing) { queue.addFirst(data); main.postDelayed(Runnable { pump() }, 300L) }
    }

    private fun syncTime() {
        val now = System.currentTimeMillis()
        val tz = TimeZone.getDefault().getOffset(now) / 60000
        send(JSONObject().put("c", "time").put("t", now / 1000).put("tz", tz).toString())
    }

    private val callback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            main.post {
                if (g != gatt) return@post
                if (newState == BluetoothProfile.STATE_CONNECTED) {
                    Log.i(TAG, "connected")
                    try { if (!g.requestMtu(247)) g.discoverServices() } catch (_: SecurityException) {}
                } else {
                    Log.i(TAG, "disconnected ($status)")
                    cmd = null; writing = false; mtu = 23
                    if (status != BluetoothGatt.GATT_SUCCESS && status != 8 /*timeout*/ && status != 19 /*robot off*/) {
                        // odd error (e.g. 133): start over in 10 s
                        val c = ctx
                        stop()
                        if (c != null) main.postDelayed(Runnable { start(c) }, 10_000L)
                    }
                    // otherwise autoConnect keeps waiting for the robot
                }
            }
        }

        override fun onMtuChanged(g: BluetoothGatt, newMtu: Int, status: Int) {
            main.post {
                if (status == BluetoothGatt.GATT_SUCCESS) mtu = newMtu
                try { g.discoverServices() } catch (_: SecurityException) {}
            }
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            main.post {
                cmd = g.getService(SERVICE)?.getCharacteristic(CMD)
                Log.i(TAG, if (cmd != null) "ready (mtu $mtu)" else "EMOBOX service not found")
                if (cmd != null) { syncTime(); pump() }
            }
        }

        override fun onCharacteristicWrite(g: BluetoothGatt, ch: BluetoothGattCharacteristic, status: Int) {
            main.post { writing = false; pump() }
        }
    }
}

/** Settings the Flutter app saves for the background service. */
object Prefs {
    private fun p(c: Context) = c.getSharedPreferences("emobox_native", Context.MODE_PRIVATE)
    fun address(c: Context) = p(c).getString("addr", "") ?: ""
    fun enabled(c: Context) = p(c).getBoolean("enabled", false)
    fun otherApps(c: Context) = p(c).getBoolean("other", false)
    fun allowed(c: Context): Set<String> = p(c).getStringSet("allowed", emptySet()) ?: emptySet()
    fun labels(c: Context): JSONObject = try { JSONObject(p(c).getString("labels", "{}") ?: "{}") } catch (_: Exception) { JSONObject() }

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
