package app.zovio.android

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class PlaybackLeaseTest {
    private val clock = TestScheduler()
    private val flagChanges = mutableListOf<Boolean>()
    private val lease = PlaybackLease(clock::schedule, clock::cancel) { flagChanges.add(it) }
    private val screenOn get() = flagChanges.lastOrNull() == true

    @Test fun `ticks renew the lease for eight seconds from the last tick`() {
        foreground()
        lease.onMessage(TICK)
        repeat(3) {
            clock.advanceBy(2_000)
            lease.onMessage(TICK)
        }
        clock.advanceBy(7_999)
        assertTrue(screenOn)
        assertEquals(listOf(true), flagChanges)
        clock.advanceBy(1)
        assertFalse(screenOn)
        assertEquals(listOf(true, false), flagChanges)
    }

    @Test fun `only exact playback strings affect the lease`() {
        foreground()
        listOf(null, "$TICK\n", TICK.uppercase(), "\"$TICK\"").forEach(lease::onMessage)
        assertFalse(screenOn)
        lease.onMessage(TICK)
        lease.onMessage("$STOP ")
        assertTrue(screenOn)
        lease.onMessage(STOP)
        assertFalse(screenOn)
        assertEquals(0, clock.pendingCount)
    }

    @Test fun `both foreground conditions and a fresh tick are required after interruption`() {
        lease.onResumeChanged(true)
        lease.onMessage(TICK)
        assertFalse(screenOn)
        lease.onWindowFocusChanged(true)
        assertFalse(screenOn)
        lease.onMessage(TICK)
        assertTrue(screenOn)
        lease.onWindowFocusChanged(false)
        lease.onMessage(TICK)
        assertFalse(screenOn)
        lease.onWindowFocusChanged(true)
        assertFalse(screenOn)
        lease.onMessage(TICK)
        lease.onResumeChanged(false)
        lease.onMessage(TICK)
        assertFalse(screenOn)
        lease.onResumeChanged(true)
        assertFalse(screenOn)
        lease.onMessage(TICK)
        assertEquals(listOf(true, false, true, false, true), flagChanges)
    }

    @Test fun `clearing cancels expiry before a later lease begins`() {
        foreground()
        lease.onMessage(TICK)
        clock.advanceBy(5_000)
        lease.clear()
        assertFalse(screenOn)
        assertEquals(0, clock.pendingCount)
        lease.onMessage(TICK)
        clock.advanceBy(3_000)
        assertTrue(screenOn)
        clock.advanceBy(5_000)
        assertFalse(screenOn)
    }

    private fun foreground() {
        lease.onResumeChanged(true)
        lease.onWindowFocusChanged(true)
    }

    private class TestScheduler {
        private var time = 0L
        private val tasks = mutableListOf<Pair<Runnable, Long>>()
        val pendingCount get() = tasks.size

        fun schedule(task: Runnable, delay: Long) {
            tasks.add(task to (time + delay))
        }

        fun cancel(task: Runnable) {
            tasks.removeAll { it.first === task }
        }

        fun advanceBy(duration: Long) {
            time += duration
            val due = tasks.filter { it.second <= time }
            tasks.removeAll(due.toSet())
            due.forEach { it.first.run() }
        }
    }

    private companion object {
        const val TICK = "zovio:video:tick"
        const val STOP = "zovio:video:stop"
    }
}
