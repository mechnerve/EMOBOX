package com.emobox.emobox_app

// Checks the background link's rules (LinkPolicy.kt) on a computer. Run in CI:
//   kotlinc LinkPolicy.kt LinkPolicyTest.kt -include-runtime -d t.jar && java -jar t.jar

private var fails = 0
private fun check(ok: Boolean, what: String) {
    println((if (ok) "  PASS  " else "  FAIL  ") + what)
    if (!ok) fails++
}

private fun item(at: Long, notif: Boolean = true) = LinkPolicy.Item("{}".toByteArray(), at, notif)

fun main() {
    val now = 10_000_000L

    // robot away for 5 minutes: old notifications are not shown late
    val q = ArrayDeque<LinkPolicy.Item>()
    q.addLast(item(now - 5 * 60_000L))
    q.addLast(item(now - 3 * 60_000L))
    q.addLast(item(now - 60_000L))
    q.addLast(item(now - 1_000L))
    q.addLast(item(now - 10 * 60_000L, notif = false))     // time sync: never "stale"
    LinkPolicy.prune(q, now)
    check(q.size == 3, "notifications older than 2 minutes dropped, newer kept (${q.size} left)")
    check(q.none { it.notification && now - it.at > LinkPolicy.MAX_AGE_MS }, "nothing stale left")

    // a burst while away: only the newest few wait
    val b = ArrayDeque<LinkPolicy.Item>()
    for (i in 0 until 50) b.addLast(item(now - 50 + i))
    LinkPolicy.prune(b, now)
    check(b.size == LinkPolicy.QUEUE_MAX, "50 notifications while away: newest ${LinkPolicy.QUEUE_MAX} kept")
    check(b.last().at == now - 1, "the newest one is among them")

    // connection strategy
    check(!LinkPolicy.useAutoConnect(0), "first try is a fast direct connection")
    check(LinkPolicy.useAutoConnect(1) && LinkPolicy.useAutoConnect(9), "after a failure Android waits for the robot in the background")
    check(LinkPolicy.connectTimeout(false) in 30_000L..40_000L, "direct attempt gives up after ~35 s")
    check(LinkPolicy.connectTimeout(true) >= 5 * 60_000L, "background wait has no short time limit")

    // retry gaps: short at first, never more than 30 s
    val gaps = (1..12).map { LinkPolicy.retryDelay(it) }
    check(gaps.first() <= 2_000L, "first retry within 2 s")
    check(gaps.all { it <= 30_000L }, "never more than 30 s between retries (was up to 60 s)")
    check(gaps.zipWithNext().all { (a, c) -> c >= a }, "gaps grow, never shrink")
    check(LinkPolicy.retryDelay(0) > 0 && LinkPolicy.retryDelay(-3) > 0, "odd counts still give a sane delay")

    check(LinkPolicy.BAD_WRITES_BEFORE_RECONNECT in 2..3, "a stuck link is reopened after 2-3 bad writes")

    println(if (fails == 0) "all passed" else "$fails FAILED")
    if (fails != 0) kotlin.system.exitProcess(1)
}
