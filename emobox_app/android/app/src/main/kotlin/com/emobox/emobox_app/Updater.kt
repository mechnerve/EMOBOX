package com.emobox.emobox_app

import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.pm.PackageInstaller
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.util.Log
import org.json.JSONObject
import java.io.File
import java.net.HttpURLConnection
import java.net.URL
import java.util.concurrent.Executors

/**
 * Automatic app updates from the project's GitHub Releases.
 *
 * Every 6 hours (from the always-running notification service, or when the app
 * opens) it asks GitHub for the latest release. Releases are tagged
 * "app-<version>-build-<N>"; N is the Android version code. If N is newer than
 * the installed build, the APK is downloaded and installed with Android's
 * PackageInstaller. On Android 12+ an app may update itself without a tap.
 * Android itself refuses any APK not signed with the same key, so only genuine
 * EMOBOX builds can ever be installed this way.
 *
 * If the app is on screen, the update waits ("ready") so it never closes under
 * the user's finger; it installs when they tap Install or leave the app.
 */
object Updater {
    private const val TAG = "EMOBOX-update"
    private const val REPO = "mechnerve/EMOBOX"
    private const val CHECK_EVERY_MS = 6L * 60 * 60 * 1000
    private val worker = Executors.newSingleThreadExecutor()
    private val main = Handler(Looper.getMainLooper())

    /** true while the app's screen is showing (set by MainActivity) */
    @Volatile var appVisible = false

    private fun prefs(c: Context) = c.getSharedPreferences("emobox_update", Context.MODE_PRIVATE)

    fun enabled(c: Context) = prefs(c).getBoolean("enabled", true)
    fun setEnabled(c: Context, on: Boolean) { prefs(c).edit().putBoolean("enabled", on).apply() }
    fun status(c: Context): String = prefs(c).getString("status", "Not checked yet") ?: ""
    private fun setStatus(c: Context, s: String) { Log.i(TAG, s); prefs(c).edit().putString("status", s).apply() }

    fun canInstall(c: Context): Boolean =
        Build.VERSION.SDK_INT < 26 || c.packageManager.canRequestPackageInstalls()

    fun currentBuild(c: Context): Long {
        val info = c.packageManager.getPackageInfo(c.packageName, 0)
        return if (Build.VERSION.SDK_INT >= 28) info.longVersionCode else {
            @Suppress("DEPRECATION")
            info.versionCode.toLong()
        }
    }

    private fun readyFile(c: Context) = File(c.cacheDir, "update.apk")
    fun updateReady(c: Context) = prefs(c).getLong("readyBuild", 0) > currentBuild(c) && readyFile(c).exists()

    /** Checks GitHub if it is time (or [force]); downloads and installs a newer build. */
    fun maybeCheck(context: Context, force: Boolean = false) {
        val c = context.applicationContext
        if (!force && !enabled(c)) return
        val p = prefs(c)
        val now = System.currentTimeMillis()
        if (!force && now - p.getLong("lastCheck", 0) < CHECK_EVERY_MS) {
            // a downloaded update may be waiting for the app to leave the screen
            if (!appVisible && updateReady(c)) worker.execute { install(c) }
            return
        }
        p.edit().putLong("lastCheck", now).apply()
        worker.execute { check(c) }
    }

    /** Called from the app's "Install" button. */
    fun installNow(context: Context) {
        val c = context.applicationContext
        worker.execute { install(c, userAsked = true) }
    }

    private fun check(c: Context) {
        try {
            setStatus(c, "Checking for updates…")
            val json = JSONObject(httpGet("https://api.github.com/repos/$REPO/releases/latest"))
            val tag = json.optString("tag_name")
            val latest = Regex("build-(\\d+)").find(tag)?.groupValues?.get(1)?.toLongOrNull() ?: 0L
            val current = currentBuild(c)
            if (latest <= current) { setStatus(c, "Up to date (build $current)"); return }

            var apkUrl = ""
            var apkSize = 0L
            val assets = json.optJSONArray("assets")
            if (assets != null) for (i in 0 until assets.length()) {
                val a = assets.getJSONObject(i)
                if (a.optString("name").endsWith(".apk")) { apkUrl = a.optString("browser_download_url"); apkSize = a.optLong("size") }
            }
            if (apkUrl.isEmpty()) { setStatus(c, "Build $latest has no APK yet"); return }
            if (!canInstall(c)) { setStatus(c, "Build $latest available – allow EMOBOX to install apps"); return }

            setStatus(c, "Downloading build $latest…")
            val f = readyFile(c)
            download(apkUrl, f)
            if (apkSize > 0 && f.length() != apkSize) { f.delete(); setStatus(c, "Download incomplete – will retry"); resetTimer(c); return }
            prefs(c).edit().putLong("readyBuild", latest).apply()

            if (appVisible) setStatus(c, "Update ready: build $latest")    // the app shows an Install button
            else install(c)
        } catch (e: Exception) {
            setStatus(c, "Update check failed: ${e.message ?: e.javaClass.simpleName}")
            resetTimer(c, retryInMs = 30L * 60 * 1000)
        }
    }

    private fun resetTimer(c: Context, retryInMs: Long = 0) {
        // try again after retryInMs instead of waiting the full 6 hours
        prefs(c).edit().putLong("lastCheck", System.currentTimeMillis() - CHECK_EVERY_MS + retryInMs).apply()
    }

    private fun install(c: Context, userAsked: Boolean = false) {
        val f = readyFile(c)
        val build = prefs(c).getLong("readyBuild", 0)
        if (!f.exists() || build <= currentBuild(c)) return
        try {
            setStatus(c, "Installing build $build…")
            val installer = c.packageManager.packageInstaller
            val params = PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL)
            params.setAppPackageName(c.packageName)
            if (Build.VERSION.SDK_INT >= 31) {
                params.setRequireUserAction(PackageInstaller.SessionParams.USER_ACTION_NOT_REQUIRED)
            }
            val id = installer.createSession(params)
            installer.openSession(id).use { s ->
                s.openWrite("emobox.apk", 0, f.length()).use { out ->
                    f.inputStream().use { it.copyTo(out) }
                    s.fsync(out)
                }
                val intent = Intent(c, UpdateReceiver::class.java).putExtra("userAsked", userAsked)
                var flags = PendingIntent.FLAG_UPDATE_CURRENT
                if (Build.VERSION.SDK_INT >= 31) flags = flags or PendingIntent.FLAG_MUTABLE
                val pi = PendingIntent.getBroadcast(c, 7, intent, flags)
                s.commit(pi.intentSender)
            }
        } catch (e: Exception) {
            setStatus(c, "Install failed: ${e.message ?: e.javaClass.simpleName}")
        }
    }

    internal fun onResult(c: Context, status: Int, message: String?, confirm: Intent?, userAsked: Boolean) {
        when (status) {
            PackageInstaller.STATUS_SUCCESS -> {
                readyFile(c).delete()
                setStatus(c, "Updated to build ${currentBuild(c)}")
            }
            PackageInstaller.STATUS_PENDING_USER_ACTION -> {
                // this phone wants a confirmation tap: show it now if the user is here,
                // otherwise keep the update ready for the next time the app opens
                if (confirm != null && (appVisible || userAsked)) {
                    confirm.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                    main.post { try { c.startActivity(confirm) } catch (_: Exception) {} }
                    setStatus(c, "Confirm the update on screen")
                } else {
                    setStatus(c, "Update ready – open EMOBOX and tap Install")
                }
            }
            else -> {
                val why = message ?: "error $status"
                setStatus(c, if (why.contains("signatures", true) || why.contains("INCOMPATIBLE", true))
                    "Can't update: this build was signed with a different key. Uninstall once and install the latest."
                else "Install failed: $why")
            }
        }
    }

    // ------------------------------------------------------------------ network
    private fun open(url: String): HttpURLConnection {
        var u = URL(url)
        repeat(6) {
            val conn = u.openConnection() as HttpURLConnection
            conn.connectTimeout = 15000
            conn.readTimeout = 30000
            conn.instanceFollowRedirects = false
            conn.setRequestProperty("User-Agent", "EMOBOX-app")
            conn.setRequestProperty("Accept", "application/vnd.github+json, application/octet-stream")
            val code = conn.responseCode
            if (code in 300..399) {
                val loc = conn.getHeaderField("Location") ?: throw Exception("redirect without location")
                conn.disconnect()
                u = URL(u, loc)
                if (u.protocol != "https") throw Exception("refusing non-https download")
            } else if (code == 200) {
                return conn
            } else {
                conn.disconnect()
                throw Exception("HTTP $code")
            }
        }
        throw Exception("too many redirects")
    }

    private fun httpGet(url: String): String = open(url).let { c -> c.inputStream.use { it.readBytes().toString(Charsets.UTF_8) } }

    private fun download(url: String, to: File) {
        val tmp = File(to.path + ".part")
        open(url).let { c -> c.inputStream.use { input -> tmp.outputStream().use { input.copyTo(it) } } }
        if (to.exists()) to.delete()
        if (!tmp.renameTo(to)) throw Exception("could not save the download")
    }
}

/** Receives the result of an update install from Android. */
class UpdateReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        val status = intent.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE)
        val msg = intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE)
        val confirm: Intent? = if (Build.VERSION.SDK_INT >= 33) {
            intent.getParcelableExtra(Intent.EXTRA_INTENT, Intent::class.java)
        } else {
            @Suppress("DEPRECATION")
            intent.getParcelableExtra(Intent.EXTRA_INTENT)
        }
        Updater.onResult(context.applicationContext, status, msg, confirm, intent.getBooleanExtra("userAsked", false))
    }
}
