package com.emobox.emobox_app

import android.content.ComponentName
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.PowerManager
import android.provider.Settings
import android.view.WindowManager
import android.service.notification.NotificationListenerService
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.EventChannel
import io.flutter.plugin.common.MethodChannel

class MainActivity : FlutterActivity() {
    override fun onResume() {
        super.onResume()
        Updater.appVisible = true
        Updater.schedule(this)                                   // hourly checks, even after a reboot
        Updater.maybeCheck(this, minGapMs = Updater.OPEN_CHECK_MS) // and whenever the app is opened
        // notification access is on but Android stopped the listener (after an update, or to
        // save memory): bring it back, else notifications silently stop reaching the robot
        if (notifAccessOn() && !EmoNotifListener.connected) EmoNotifListener.rebind(this)
    }

    private fun notifAccessOn(): Boolean =
        (Settings.Secure.getString(contentResolver, "enabled_notification_listeners") ?: "").contains(packageName)

    // onStop (not onPause): a permission pop-up pauses the app but it is still in use
    override fun onStop() {
        Updater.appVisible = false
        Updater.onAppHidden(this)        // installs a ready update shortly after the app is left
        super.onStop()
    }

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
                    if (!EmoNotifListener.connected) EmoNotifListener.rebind(this)
                    result.success(true)
                }
                "linkReady" -> result.success(RobotLink.ready)
                "linkStatus" -> {
                    RobotLink.start(this)
                    if (notifAccessOn() && !EmoNotifListener.connected && Prefs.enabled(this)) {
                        EmoNotifListener.rebind(this)
                        result.success("Android paused notification reading - restarting it")
                    } else result.success(RobotLink.status)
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
                // ---- automatic updates ----
                "updateInfo" -> result.success(
                    mapOf(
                        "enabled" to Updater.enabled(this),
                        "status" to Updater.status(this),
                        "canInstall" to Updater.canInstall(this),
                        "build" to Updater.currentBuild(this),
                        "ready" to Updater.updateReady(this),
                        "progress" to Updater.progress(this),
                        "abi" to Updater.abi()
                    )
                )
                "setAutoUpdate" -> {
                    Updater.setEnabled(this, call.arguments as? Boolean ?: true)
                    result.success(true)
                }
                "checkUpdate" -> {
                    Updater.maybeCheck(this, force = true)
                    result.success(true)
                }
                "installUpdate" -> {
                    Updater.installNow(this)
                    result.success(true)
                }
                // robot firmware update: keep the phone awake while sending
                "keepScreenOn" -> {
                    if (call.arguments as? Boolean == true) window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
                    else window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
                    result.success(true)
                }
                "openInstallPermission" -> {
                    if (Build.VERSION.SDK_INT >= 26) {
                        startActivity(
                            Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:$packageName"))
                                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                        )
                    }
                    result.success(true)
                }
                else -> result.notImplemented()
            }
        }
    }
}
