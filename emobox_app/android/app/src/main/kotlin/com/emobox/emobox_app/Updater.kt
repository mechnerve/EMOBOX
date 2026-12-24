package com.emobox.emobox_app

import android.Manifest
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.job.JobInfo
import android.app.job.JobParameters
import android.app.job.JobScheduler
import android.app.job.JobService
import android.content.BroadcastReceiver
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.pm.PackageInfo
import android.content.pm.PackageInstaller
import android.content.pm.PackageManager
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.util.Log
import org.json.JSONArray
import java.io.File
import java.io.FileOutputStream
import java.net.HttpURLConnection
import java.net.URL
import java.security.MessageDigest
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicBoolean

/**
 * Automatic app updates from the project's GitHub Releases.
 *
 * When it checks
 *  - every hour from Android's JobScheduler (runs even when the app was never
 *    opened since boot, survives restarts; Android may delay it on battery saver)
 *  - every time the app is opened (at most every 10 minutes)
 *  - from the notification service's hourly tick
 *
 * What it does
 *  - finds the newest "app-<version>-build-<N>" release (N = Android version code)
 *  - downloads only the APK made for this phone's processor (arm64 ~ 1/3 the size
 *    of the all-in-one APK), resumes broken downloads, checks size + SHA-256,
 *    and checks the APK is EMOBOX, the right build and signed with the same key
 *  - installs with PackageInstaller: on Android 12+ without any tap; on older
 *    phones, or phones whose maker insists, it posts a "tap to install"
 *    notification (and shows the system dialog directly if the app is open)
 *  - never replaces the app under the user's finger: while the app is on screen
 *    the update waits as "ready" and installs 2.5 s after the app is left, or at
 *    once when the user taps Install.
 * Android itself refuses any APK not signed with the same key, so only genuine
 * EMOBOX builds can ever be installed this way.
 */
object Updater {
    private const val TAG = "EMOBOX-update"
    private const val REPO = "mechnerve/EMOBOX"
    const val CHECK_EVERY_MS = 60L * 60 * 1000
    const val OPEN_CHECK_MS = 10L * 60 * 1000
    private const val JOB_ID = 4711
    private const val CHANNEL = "emobox_updates"
    private const val NOTE_ID = 4712
    private val worker = Executors.newSingleThreadExecutor()
    private val main = Handler(Looper.getMainLooper())
    private val checking = AtomicBoolean(false)
    private val installing = AtomicBoolean(false)

    /** true while the app's screen is showing (set by MainActivity) */
    @Volatile var appVisible = false

    private fun prefs(c: Context) = c.getSharedPreferences("emobox_update", Context.MODE_PRIVATE)

    fun enabled(c: Context) = prefs(c).getBoolean("enabled", true)
    fun setEnabled(c: Context, on: Boolean) {
        prefs(c).edit().putBoolean("enabled", on).apply()
        schedule(c)
    }
    fun status(c: Context): String = prefs(c).getString("status", "Not checked yet") ?: ""
    fun progress(c: Context): Int = prefs(c).getInt("progress", -1)
    private fun setStatus(c: Context, s: String, progress: Int = -1) {
        if (progress < 0) Log.i(TAG, s)
        prefs(c).edit().putString("status", s).putInt("progress", progress).apply()
    }

    fun canInstall(c: Context): Boolean =
        Build.VERSION.SDK_INT < 26 || c.packageManager.canRequestPackageInstalls()

    fun currentBuild(c: Context): Long = versionCode(c.packageManager.getPackageInfo(c.packageName, 0))

    private fun versionCode(info: PackageInfo): Long =
        if (Build.VERSION.SDK_INT >= 28) info.longVersionCode else {
            @Suppress("DEPRECATION")
            info.versionCode.toLong()
        }

    /** "arm64" / "arm" / "x86_64": which processor-specific APK fits this phone. */
    fun abi(): String {
        for (a in Build.SUPPORTED_ABIS) {
            when (a) {
                "arm64-v8a" -> return "arm64"
                "armeabi-v7a" -> return "arm"
                "x86_64" -> return "x86_64"
            }
        }
        return ""
    }

    private fun dir(c: Context) = File(c.cacheDir, "updates").apply { mkdirs() }
    private fun readyFile(c: Context) = File(dir(c), "update.apk")
    fun readyBuild(c: Context) = prefs(c).getLong("readyBuild", 0)
    fun updateReady(c: Context): Boolean {
        val f = readyFile(c)
        return readyBuild(c) > currentBuild(c) && f.exists() && f.length() == prefs(c).getLong("readySize", -1)
    }

    // ------------------------------------------------------------- scheduling
    fun schedule(c: Context) {
        val js = c.getSystemService(Context.JOB_SCHEDULER_SERVICE) as? JobScheduler ?: return
        if (!enabled(c)) { js.cancel(JOB_ID); return }
        if (js.allPendingJobs.any { it.id == JOB_ID }) return
        val info = JobInfo.Builder(JOB_ID, ComponentName(c, UpdateJob::class.java))
            .setRequiredNetworkType(JobInfo.NETWORK_TYPE_ANY)
            .setPeriodic(CHECK_EVERY_MS)
            .setPersisted(true)
            .build()
        try { js.schedule(info) } catch (e: Exception) { Log.w(TAG, "could not schedule checks: $e") }
    }

    /** Checks GitHub if it is time (or [force]); downloads and installs a newer build. */
    fun maybeCheck(context: Context, force: Boolean = false, minGapMs: Long = CHECK_EVERY_MS, done: (() -> Unit)? = null) {
        val c = context.applicationContext
        val finish = { if (done != null) main.post(done) }
        if (!force && !enabled(c)) { finish(); return }
        val now = System.currentTimeMillis()
        if (!force && now - prefs(c).getLong("lastCheck", 0) < minGapMs) {
            // a downloaded update may be waiting for the app to leave the screen
            if (!appVisible && updateReady(c)) worker.execute { install(c) }
            finish(); return
        }
        if (!checking.compareAndSet(false, true)) { finish(); return }
        worker.execute {
            try { check(c) } finally { checking.set(false); finish() }
        }
    }

    /** The app went to the background: install a ready update shortly after. */
    fun onAppHidden(context: Context) {
        val c = context.applicationContext
        main.postDelayed({
            if (!appVisible && enabled(c) && updateReady(c)) worker.execute { install(c) }
        }, 2500)
    }

    /** Called from the app's "Install" button. */
    fun installNow(context: Context) {
        val c = context.applicationContext
        worker.execute { install(c, userAsked = true) }
    }

    // ------------------------------------------------------------------ check
    private class Release(val build: Long, val version: String, val url: String, val size: Long, val sha256: String?)

    private fun check(c: Context) {
        val p = prefs(c)
        p.edit().putLong("lastCheck", System.currentTimeMillis()).apply()
        try {
            setStatus(c, "Checking for updates…")
            val rel = findLatest(c)
            val current = currentBuild(c)
            if (rel == null || rel.build <= current) {
                setStatus(c, "Up to date (build $current)")
                cleanup(c)
                return
            }
            if (!(updateReady(c) && readyBuild(c) == rel.build)) {
                val f = readyFile(c)
                download(c, rel, f)
                verifyApk(c, f, rel.build)
                p.edit().putLong("readyBuild", rel.build).putLong("readySize", f.length())
                    .putString("readyVersion", rel.version).apply()
            }
            when {
                !canInstall(c) -> {
                    setStatus(c, "Version ${rel.version} downloaded – tap \"Allow updates\" once so EMOBOX can install it")
                    notifyUser(c, "EMOBOX ${rel.version} is ready", "Open EMOBOX and allow it to install its updates.", openAppIntent(c))
                }
                appVisible -> setStatus(c, "Update ready: ${rel.version} – tap Install, or it installs when you leave the app")
                else -> install(c)
            }
        } catch (e: Exception) {
            setStatus(c, "Update check failed: ${e.message ?: e.javaClass.simpleName} – will retry")
            resetTimer(c, retryInMs = 20L * 60 * 1000)
        }
    }

    private fun resetTimer(c: Context, retryInMs: Long) {
        // try again after retryInMs instead of waiting the full hour
        prefs(c).edit().putLong("lastCheck", System.currentTimeMillis() - CHECK_EVERY_MS + retryInMs).apply()
    }

    private fun cleanup(c: Context) {
        if (readyBuild(c) <= currentBuild(c)) dir(c).listFiles()?.forEach { it.delete() }
    }

    private fun findLatest(c: Context): Release? {
        val body = getReleases(c)
        val arr = JSONArray(body)
        val abi = abi()
        val tagRe = Regex("^app-([0-9.]+)-build-(\\d+)$")
        var best: Release? = null
        for (i in 0 until arr.length()) {
            val r = arr.getJSONObject(i)
            if (r.optBoolean("draft") || r.optBoolean("prerelease")) continue
            val m = tagRe.find(r.optString("tag_name")) ?: continue
            val build = m.groupValues[2].toLongOrNull() ?: continue
            if (best != null && build <= best.build) continue
            val assets = r.optJSONArray("assets") ?: continue
            var pick: org.json.JSONObject? = null
            var universal: org.json.JSONObject? = null
            for (k in 0 until assets.length()) {
                val a = assets.getJSONObject(k)
                val name = a.optString("name")
                if (!name.endsWith(".apk")) continue
                if (abi.isNotEmpty() && name.endsWith("-$abi.apk")) pick = a
                if (Regex("^EMOBOX-[0-9.]+\\.apk$").matches(name)) universal = a
            }
            val a = pick ?: universal ?: continue
            val digest = a.optString("digest", "")
            best = Release(build, m.groupValues[1], a.optString("browser_download_url"), a.optLong("size"),
                if (digest.startsWith("sha256:")) digest.substring(7).lowercase() else null)
        }
        return best
    }

    /** Release list, with GitHub's ETag so unchanged answers don't use up the hourly allowance. */
    private fun getReleases(c: Context): String {
        val p = prefs(c)
        val cache = File(c.filesDir, "releases.json")
        val etag = if (cache.exists()) p.getString("etag", null) else null
        val conn = open("https://api.github.com/repos/$REPO/releases?per_page=30", etag = etag)
        try {
            if (conn.responseCode == 304 && cache.exists()) return cache.readText()
            val text = conn.inputStream.use { it.readBytes().toString(Charsets.UTF_8) }
            cache.writeText(text)
            p.edit().putString("etag", conn.getHeaderField("ETag")).apply()
            return text
        } finally { conn.disconnect() }
    }

    // --------------------------------------------------------------- download
    private fun download(c: Context, rel: Release, to: File) {
        val p = prefs(c)
        val part = File(to.path + ".part")
        if (p.getLong("partBuild", 0) != rel.build || p.getString("partAbiUrl", "") != rel.url) part.delete()
        p.edit().putLong("partBuild", rel.build).putString("partAbiUrl", rel.url).apply()
        var have = if (part.exists()) part.length() else 0L
        if (rel.size in 1 until have) { part.delete(); have = 0 }

        if (rel.size <= 0 || have < rel.size) {
            val conn = open(rel.url, rangeFrom = have)
            try {
                if (conn.responseCode == 200 && have > 0) { have = 0 }        // server ignored the resume
                val len = conn.getHeaderField("Content-Length")?.toLongOrNull() ?: -1L
                val total = if (rel.size > 0) rel.size else if (len > 0) have + len else -1L
                FileOutputStream(part, have > 0).use { out ->
                    conn.inputStream.use { input ->
                        val buf = ByteArray(64 * 1024)
                        var got = have
                        var lastPct = -1
                        while (true) {
                            val n = input.read(buf)
                            if (n < 0) break
                            out.write(buf, 0, n)
                            got += n
                            val pct = if (total > 0) (got * 100 / total).toInt() else 0
                            if (pct != lastPct) { lastPct = pct; setStatus(c, "Downloading ${rel.version}… $pct %", pct) }
                        }
                    }
                }
            } finally { conn.disconnect() }
        }
        if (rel.size > 0 && part.length() != rel.size) throw Exception("download incomplete (${part.length()} of ${rel.size} bytes)")
        if (rel.sha256 != null && sha256(part) != rel.sha256) { part.delete(); throw Exception("download damaged (SHA-256 mismatch)") }
        if (to.exists()) to.delete()
        if (!part.renameTo(to)) throw Exception("could not save the download")
    }

    private fun sha256(f: File): String {
        val md = MessageDigest.getInstance("SHA-256")
        f.inputStream().use { s ->
            val buf = ByteArray(64 * 1024)
            while (true) { val n = s.read(buf); if (n < 0) break; md.update(buf, 0, n) }
        }
        return md.digest().joinToString("") { "%02x".format(it) }
    }

    /** The file must be EMOBOX, the announced build, and signed like this app. */
    private fun verifyApk(c: Context, f: File, build: Long) {
        val pm = c.packageManager
        val flag = sigFlag()
        val info: PackageInfo? = archiveInfo(pm, f, flag)
        if (info == null) { f.delete(); throw Exception("the downloaded file is not a valid app") }
        if (info.packageName != c.packageName) { f.delete(); throw Exception("the download is a different app") }
        if (versionCode(info) != build) { f.delete(); throw Exception("the download is build ${versionCode(info)}, expected $build") }
        val mine = signers(installedInfo(pm, c.packageName, flag))
        val theirs = signers(info)
        if (mine.isNotEmpty() && theirs.isNotEmpty() && mine != theirs) {
            f.delete()
            throw Exception("this installed copy has an old signature and can't take updates. " +
                "Uninstall EMOBOX once and install the latest from GitHub; after that updates are automatic")
        }
    }

    @Suppress("DEPRECATION")
    private fun sigFlag(): Int =
        if (Build.VERSION.SDK_INT >= 28) PackageManager.GET_SIGNING_CERTIFICATES else PackageManager.GET_SIGNATURES

    @Suppress("DEPRECATION")
    private fun archiveInfo(pm: PackageManager, f: File, flag: Int): PackageInfo? =
        if (Build.VERSION.SDK_INT >= 33) pm.getPackageArchiveInfo(f.path, PackageManager.PackageInfoFlags.of(flag.toLong()))
        else pm.getPackageArchiveInfo(f.path, flag)

    @Suppress("DEPRECATION")
    private fun installedInfo(pm: PackageManager, pkg: String, flag: Int): PackageInfo =
        if (Build.VERSION.SDK_INT >= 33) pm.getPackageInfo(pkg, PackageManager.PackageInfoFlags.of(flag.toLong()))
        else pm.getPackageInfo(pkg, flag)

    @Suppress("DEPRECATION")
    private fun signers(info: PackageInfo): Set<String> {
        val sigs = if (Build.VERSION.SDK_INT >= 28) {
            val si = info.signingInfo ?: return emptySet()
            if (si.hasMultipleSigners()) si.apkContentsSigners else si.signingCertificateHistory
        } else {
            info.signatures
        } ?: return emptySet()
        return sigs.map { it.toCharsString() }.toSet()
    }

    // ---------------------------------------------------------------- install
    private fun install(c: Context, userAsked: Boolean = false) {
        if (!updateReady(c)) return
        if (!canInstall(c)) {
            setStatus(c, "Tap \"Allow updates\" once so EMOBOX can install its updates")
            return
        }
        // one install at a time (a stuck one is given 3 minutes)
        val since = prefs(c).getLong("installSince", 0)
        if (!installing.compareAndSet(false, true)) {
            if (System.currentTimeMillis() - since < 3 * 60 * 1000) return
        }
        val f = readyFile(c)
        val build = readyBuild(c)
        try {
            setStatus(c, "Installing ${prefs(c).getString("readyVersion", "")} (build $build)…")
            prefs(c).edit().putLong("installSince", System.currentTimeMillis()).apply()
            val installer = c.packageManager.packageInstaller
            for (s in installer.mySessions) {                     // leftovers from an interrupted try
                try { installer.abandonSession(s.sessionId) } catch (_: Exception) {}
            }
            val params = PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL)
            params.setAppPackageName(c.packageName)
            params.setSize(f.length())
            if (Build.VERSION.SDK_INT >= 26) params.setInstallReason(PackageManager.INSTALL_REASON_USER)
            if (Build.VERSION.SDK_INT >= 31) params.setRequireUserAction(PackageInstaller.SessionParams.USER_ACTION_NOT_REQUIRED)
            val id = installer.createSession(params)
            installer.openSession(id).use { s ->
                s.openWrite("emobox.apk", 0, f.length()).use { out ->
                    f.inputStream().use { it.copyTo(out, 64 * 1024) }
                    s.fsync(out)
                }
                val intent = Intent(c, UpdateReceiver::class.java)
                    .setAction("com.emobox.UPDATE_RESULT")
                    .putExtra("userAsked", userAsked)
                var flags = PendingIntent.FLAG_UPDATE_CURRENT
                if (Build.VERSION.SDK_INT >= 31) flags = flags or PendingIntent.FLAG_MUTABLE
                val pi = PendingIntent.getBroadcast(c, 7, intent, flags)
                s.commit(pi.intentSender)
            }
        } catch (e: Exception) {
            installing.set(false)
            setStatus(c, "Install failed: ${e.message ?: e.javaClass.simpleName} – will retry")
            resetTimer(c, retryInMs = 20L * 60 * 1000)
        }
    }

    internal fun onResult(c: Context, status: Int, message: String?, confirm: Intent?, userAsked: Boolean) {
        installing.set(false)
        val v = prefs(c).getString("readyVersion", "") ?: ""
        when (status) {
            PackageInstaller.STATUS_SUCCESS -> {
                setStatus(c, "Updated to $v (build ${currentBuild(c)})")
                cleanup(c)
            }
            PackageInstaller.STATUS_PENDING_USER_ACTION -> {
                if (confirm == null) { setStatus(c, "Update ready – open EMOBOX and tap Install"); return }
                confirm.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                if (appVisible || userAsked) {
                    main.post { try { c.startActivity(confirm) } catch (_: Exception) {} }
                    setStatus(c, "Confirm the update on screen")
                } else {
                    // older Android, or the phone maker wants a tap: ask with a notification
                    var f = PendingIntent.FLAG_UPDATE_CURRENT
                    if (Build.VERSION.SDK_INT >= 23) f = f or PendingIntent.FLAG_IMMUTABLE
                    val pi = PendingIntent.getActivity(c, 8, confirm, f)
                    notifyUser(c, "EMOBOX $v is ready", "Tap to install the update.", pi)
                    setStatus(c, "Update ready – tap the notification (or Install here) to finish")
                }
            }
            PackageInstaller.STATUS_FAILURE_ABORTED ->
                setStatus(c, "Update not installed (cancelled). Tap Install to try again.")
            PackageInstaller.STATUS_FAILURE_STORAGE ->
                setStatus(c, "Not enough free space on the phone to install the update.")
            PackageInstaller.STATUS_FAILURE_INVALID -> {
                readyFile(c).delete()
                setStatus(c, "The downloaded update was damaged – it will be downloaded again.")
                resetTimer(c, retryInMs = 5L * 60 * 1000)
            }
            PackageInstaller.STATUS_FAILURE_CONFLICT, PackageInstaller.STATUS_FAILURE_INCOMPATIBLE ->
                setStatus(c, if ((message ?: "").contains("signature", true))
                    "Can't update: this build was signed with a different key. Uninstall once and install the latest."
                else "Install failed: ${message ?: "conflict"}")
            PackageInstaller.STATUS_FAILURE_BLOCKED -> {
                setStatus(c, "This phone blocked the automatic install. Open EMOBOX and tap Install.")
                notifyUser(c, "EMOBOX $v is ready", "Open EMOBOX and tap Install.", openAppIntent(c))
            }
            else -> {
                setStatus(c, "Install failed: ${message ?: "error $status"} – will retry")
                resetTimer(c, retryInMs = 20L * 60 * 1000)
            }
        }
    }

    /** Runs in the NEW version right after an update was installed. */
    internal fun onUpdated(c: Context) {
        installing.set(false)
        val now = currentBuild(c)
        val v = prefs(c).getString("readyVersion", "") ?: ""
        if (readyBuild(c) <= now) {
            setStatus(c, "Updated to ${if (v.isNotEmpty()) "$v " else ""}(build $now)")
            cleanup(c)
            if (!appVisible) notifyUser(c, "EMOBOX was updated", "Now on ${if (v.isNotEmpty()) v else "build $now"}.", openAppIntent(c))
        }
        schedule(c)
    }

    // ----------------------------------------------------------- notifications
    private fun openAppIntent(c: Context): PendingIntent {
        val i = c.packageManager.getLaunchIntentForPackage(c.packageName) ?: Intent(c, MainActivity::class.java)
        i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        var f = PendingIntent.FLAG_UPDATE_CURRENT
        if (Build.VERSION.SDK_INT >= 23) f = f or PendingIntent.FLAG_IMMUTABLE
        return PendingIntent.getActivity(c, 9, i, f)
    }

    private fun notifyUser(c: Context, title: String, text: String, tap: PendingIntent) {
        try {
            if (Build.VERSION.SDK_INT >= 33 &&
                c.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) return
            val nm = c.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
            val b = if (Build.VERSION.SDK_INT >= 26) {
                if (nm.getNotificationChannel(CHANNEL) == null) {
                    nm.createNotificationChannel(NotificationChannel(CHANNEL, "App updates", NotificationManager.IMPORTANCE_DEFAULT))
                }
                Notification.Builder(c, CHANNEL)
            } else {
                legacyBuilder(c)
            }
            val n = b.setSmallIcon(android.R.drawable.stat_sys_download_done)
                .setContentTitle(title)
                .setContentText(text)
                .setContentIntent(tap)
                .setAutoCancel(true)
                .build()
            nm.notify(NOTE_ID, n)
        } catch (e: Exception) { Log.w(TAG, "notification failed: $e") }
    }

    @Suppress("DEPRECATION")
    private fun legacyBuilder(c: Context) = Notification.Builder(c)

    // ------------------------------------------------------------------ network
    private fun open(url: String, rangeFrom: Long = 0, etag: String? = null): HttpURLConnection {
        var u = URL(url)
        repeat(8) {
            val conn = u.openConnection() as HttpURLConnection
            conn.connectTimeout = 15000
            conn.readTimeout = 30000
            conn.instanceFollowRedirects = false
            conn.setRequestProperty("User-Agent", "EMOBOX-app")
            conn.setRequestProperty("Accept", "application/vnd.github+json, application/octet-stream")
            if (rangeFrom > 0) conn.setRequestProperty("Range", "bytes=$rangeFrom-")
            if (etag != null) conn.setRequestProperty("If-None-Match", etag)
            val code = conn.responseCode
            when {
                code in 300..399 && code != 304 -> {
                    val loc = conn.getHeaderField("Location") ?: throw Exception("redirect without location")
                    conn.disconnect()
                    u = URL(u, loc)
                    if (u.protocol != "https") throw Exception("refusing non-https download")
                }
                code == 200 || code == 206 || code == 304 -> return conn
                code == 416 && rangeFrom > 0 -> { conn.disconnect(); return open(url) }   // nothing left to resume
                code == 403 || code == 429 -> { conn.disconnect(); throw Exception("GitHub is busy (HTTP $code)") }
                else -> { conn.disconnect(); throw Exception("HTTP $code") }
            }
        }
        throw Exception("too many redirects")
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

/** App was just updated, or the phone restarted: keep the hourly checks going. */
class UpdateEvents : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        val c = context.applicationContext
        when (intent.action) {
            Intent.ACTION_MY_PACKAGE_REPLACED -> Updater.onUpdated(c)
            else -> Updater.schedule(c)
        }
    }
}

/** Hourly background check (Android JobScheduler). */
class UpdateJob : JobService() {
    override fun onStartJob(params: JobParameters): Boolean {
        Updater.maybeCheck(applicationContext, minGapMs = 50L * 60 * 1000) { jobFinished(params, false) }
        return true
    }
    override fun onStopJob(params: JobParameters): Boolean = true
}
