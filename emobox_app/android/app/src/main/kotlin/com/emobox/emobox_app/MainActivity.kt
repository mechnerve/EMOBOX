package com.emobox.emobox_app

import android.content.ComponentName
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.PowerManager
import android.provider.Settings
import android.service.notification.NotificationListenerService
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.EventChannel
import io.flutter.plugin.common.MethodChannel

class MainActivity : FlutterActivity() {
    override fun configureFlutterEngine(flutterEngine: FlutterEngine) {
        super.configureFlutterEngine(flutterEngine)
        val messenger = flutterEngine.dartExecutor.binaryMessenger

        // "just sent to robot" events -> app screen
        EventChannel(messenger, "emobox/notifications").setStreamHandler(object : EventChannel.StreamHandler {
            override fun onListen(arguments: Any?, events: EventChannel.EventSink) { NotifBridge.sink = events }
            override fun onCancel(arguments: Any?) { NotifBridge.sink = null }
        })

        MethodChannel(messenger, "emobox/notif_control").setMethodCallHandler { call, result ->
            when (call.method) {
                "isEnabled" -> {
                    val list = Settings.Secure.getString(contentResolver, "enabled_notification_listeners") ?: ""
                    result.success(list.contains(packageName))
                }
                "openSettings" -> {
                    startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
                    result.success(true)
                }
                // settings for the background service (robot address, on/off, which apps)
                "setConfig" -> {
                    Prefs.save(this, call.arguments as? Map<*, *> ?: emptyMap<String, Any>())
                    RobotLink.start(this)
                    // ask Android to (re)bind the listener in case it was stopped
                    if (Build.VERSION.SDK_INT >= 24) {
                        try {
                            NotificationListenerService.requestRebind(ComponentName(this, EmoNotifListener::class.java))
                        } catch (_: Exception) {}
                    }
                    result.success(true)
                }
                "linkReady" -> result.success(RobotLink.ready)
                "linkStatus" -> {
                    RobotLink.start(this)
                    result.success(RobotLink.status)
                }
                // test the background path itself (the same way real notifications go)
                "testNative" -> {
                    RobotLink.start(this)
                    RobotLink.send(EmoNotifListener.buildMessage("EMOBOX", "Background test",
                        "If you see this, notifications work even when the app is closed.", "E", 240))
                    result.success(true)
                }
                "batteryUnrestricted" -> {
                    val pm = getSystemService(POWER_SERVICE) as PowerManager
                    result.success(Build.VERSION.SDK_INT < 23 || pm.isIgnoringBatteryOptimizations(packageName))
                }
                "openBatterySettings" -> {
                    try {
                        startActivity(
                            Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS, Uri.parse("package:$packageName"))
                                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                        )
                    } catch (_: Exception) {
                        startActivity(Intent(Settings.ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
                    }
                    result.success(true)
                }
                else -> result.notImplemented()
            }
        }
    }
}
