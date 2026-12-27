package com.emobox.emobox_app

import android.app.Notification
import android.content.ComponentName
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification
import io.flutter.plugin.common.EventChannel
import org.json.JSONObject

/** Tells the app screen (if it is open) what was just sent to the robot. */
object NotifBridge {
    @Volatile var sink: EventChannel.EventSink? = null
    private val main = Handler(Looper.getMainLooper())
    fun emit(data: Map<String, String>) {
        main.post { sink?.success(data) }
    }
}

/**
 * Android keeps this service running in the background once "Notification access"
 * is switched on for EMOBOX, even when the app is closed or swiped away, and starts
 * it again after a phone restart. It sends notifications straight to the robot
 * over Bluetooth through RobotLink.
 */
class EmoNotifListener : NotificationListenerService() {
    private var lastKey = ""
    private var lastTime = 0L

    private val tick = Handler(Looper.getMainLooper())
    private val hourly = object : Runnable {
        override fun run() {
            Updater.maybeCheck(this@EmoNotifListener)   // checks at most once an hour
            tick.postDelayed(this, 60L * 60 * 1000)
        }
    }

    override fun onListenerConnected() {
        connected = true
        RobotLink.start(this)
        tick.removeCallbacks(hourly)
        tick.postDelayed(hourly, 60_000L)
    }

    override fun onListenerDisconnected() {
        connected = false
        tick.removeCallbacks(hourly)
        RobotLink.stop()
        // Android unbinds the listener after an app update or when memory is short, and on
        // some phones never binds it again by itself: ask for it straight back
        rebind(this)
    }

    override fun onNotificationPosted(sbn: StatusBarNotification) {
        if (sbn.packageName == packageName) return           // ignore our own
        if (!Prefs.enabled(this)) return
        val n = sbn.notification ?: return
        if (n.flags and Notification.FLAG_GROUP_SUMMARY != 0) return
        if (sbn.isOngoing && n.category != Notification.CATEGORY_CALL) return   // skip music players etc.

        val pkg = sbn.packageName
        val labels = Prefs.labels(this)                       // known apps: package -> "Label|Icon"
        val known = labels.has(pkg)
        if (!Prefs.allowed(this).contains(pkg) && !(Prefs.otherApps(this) && !known)) return

        val ex = n.extras
        val title = (ex.getCharSequence(Notification.EXTRA_CONVERSATION_TITLE) ?: ex.getCharSequence(Notification.EXTRA_TITLE))?.toString() ?: ""
        val text = latestMessage(ex, title)
            ?: (ex.getCharSequence(Notification.EXTRA_BIG_TEXT) ?: ex.getCharSequence(Notification.EXTRA_TEXT))?.toString() ?: ""
        if (title.isBlank() && text.isBlank()) return

        // apps often post the same notification several times: skip repeats for 5 s
        val key = "$pkg|$title|$text"
        val now = System.currentTimeMillis()
        if (key == lastKey && now - lastTime < 5000) return
        lastKey = key; lastTime = now

        val label: String
        val icon: String
        if (known) {
            val parts = labels.optString(pkg).split("|")
            label = parts[0]; icon = parts.getOrElse(1) { label.take(1) }
        } else {
            label = try {
                packageManager.getApplicationLabel(packageManager.getApplicationInfo(pkg, 0)).toString()
            } catch (e: Exception) { pkg }
            icon = label.take(1).map { Character.toUpperCase(it) }.joinToString("")
        }

        RobotLink.start(this)                                  // no-op if already linked
        RobotLink.send(buildMessage(label, title, text, icon, 240))
        NotifBridge.emit(mapOf("sent" to "$label: ${ascii(title)}"))
    }

    companion object {
        /** True while Android has the listener running. */
        @Volatile var connected = false

        fun rebind(c: android.content.Context) {
            if (Build.VERSION.SDK_INT >= 24) {
                try { NotificationListenerService.requestRebind(ComponentName(c, EmoNotifListener::class.java)) } catch (_: Exception) {}
            }
        }

        /**
         * Chat apps (WhatsApp, Messages, Telegram...) keep a whole thread in one notification.
         * Its plain text is often a summary ("3 new messages"); the newest line is the real one.
         */
        @Suppress("DEPRECATION")
        fun latestMessage(ex: Bundle, title: String): String? {
            val msgs = try { ex.getParcelableArray(Notification.EXTRA_MESSAGES) } catch (e: Exception) { null } ?: return null
            val last = msgs.lastOrNull() as? Bundle ?: return null
            val text = last.getCharSequence("text")?.toString()?.takeIf { it.isNotBlank() } ?: return null
            val sender = last.getCharSequence("sender")?.toString()
            return if (!sender.isNullOrBlank() && sender != title) "$sender: $text" else text
        }

        /** JSON for the robot, shortened so it fits in one Bluetooth packet. */
        fun buildMessage(app: String, title: String, text: String, icon: String, limit: Int): String {
            var msg = cut(ascii(text), 110)
            fun build() = JSONObject()
                .put("c", "notify")
                .put("app", cut(ascii(app), 22))
                .put("title", cut(ascii(title), 38))
                .put("msg", msg)
                .put("icon", ascii(icon).take(1).ifEmpty { "!" })
                .toString()
            var s = build()
            while (s.toByteArray().size > limit && msg.length > 4) {
                msg = msg.dropLast(8).ifEmpty { msg.take(4) }
                s = build()
            }
            return s
        }

        /** The robot's font has plain English letters only. */
        fun ascii(s: String): String {
            val b = StringBuilder()
            var i = 0
            while (i < s.length) {
                val cp = s.codePointAt(i)
                when {
                    cp == 10 || cp == 13 || cp == 9 -> b.append(' ')
                    cp in 32..126 -> b.appendCodePoint(cp)
                    cp == 0x2018 || cp == 0x2019 -> b.append('\'')
                    cp == 0x201C || cp == 0x201D -> b.append('"')
                    cp >= 0x1F000 || cp in 0xFE00..0xFE0F || cp == 0x200D -> {}   // emoji: drop
                    else -> b.append('?')
                }
                i += Character.charCount(cp)
            }
            return b.toString().replace(Regex("\\s+"), " ").trim()
        }

        fun cut(s: String, n: Int) = if (s.length <= n) s else s.take(n - 2) + ".."
    }
}
