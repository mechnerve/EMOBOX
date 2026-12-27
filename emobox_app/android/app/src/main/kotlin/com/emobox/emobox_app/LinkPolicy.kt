package com.emobox.emobox_app

/**
 * Rules for the background Bluetooth link (RobotLink), kept free of Android classes so
 * they can be tested on a computer (tools/kotlin_test/LinkPolicyTest.kt, run in CI).
 */
object LinkPolicy {
    /** A notification older than this is dropped instead of shown late on the robot. */
    const val MAX_AGE_MS = 120_000L

    /** At most this many messages wait while the robot is away (oldest dropped first). */
    const val QUEUE_MAX = 8

    /** A write that gets no answer for this long counts as stuck. */
    const val WRITE_TIMEOUT_MS = 5_000L

    /** Stuck or failed writes in a row before the link is closed and opened again. */
    const val BAD_WRITES_BEFORE_RECONNECT = 2

    /** How long a direct connection attempt may take (Android gives up near 30 s itself). */
    const val DIRECT_CONNECT_MS = 35_000L

    /**
     * A background ("auto") connection waits for the robot to come into range without
     * a time limit; it is renewed every 10 minutes in case Android forgot it.
     */
    const val AUTO_CONNECT_MS = 10 * 60_000L

    class Item(val data: ByteArray, val at: Long, val notification: Boolean)

    /** Drops stale notifications and keeps the newest [QUEUE_MAX]. */
    fun prune(queue: ArrayDeque<Item>, now: Long) {
        queue.removeAll { it.notification && now - it.at > MAX_AGE_MS }
        while (queue.size > QUEUE_MAX) queue.removeFirst()
    }

    /**
     * First try a direct connection (fast when the robot is near). After a failure, or
     * when a ready link drops, let Android wait for the robot in the background: it then
     * connects by itself the moment the robot is in range, with no retry gaps.
     */
    fun useAutoConnect(failedAttempts: Int): Boolean = failedAttempts >= 1

    fun connectTimeout(auto: Boolean): Long = if (auto) AUTO_CONNECT_MS else DIRECT_CONNECT_MS

    /** Wait before the next attempt after an error: 2 s, 4 s, 8 s ... at most 30 s. */
    fun retryDelay(failedAttempts: Int): Long {
        val n = failedAttempts.coerceIn(1, 5)
        return (1_000L shl n).coerceAtMost(30_000L)
    }
}
