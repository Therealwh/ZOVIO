package app.zovio.android

internal class PlaybackLease(
    private val schedule: (Runnable, Long) -> Unit,
    private val cancel: (Runnable) -> Unit,
    private val keepScreenOn: (Boolean) -> Unit,
) {
    private var resumed = false
    private var windowFocused = false
    private var active = false
    private val expiry = Runnable { clear() }

    fun onResumeChanged(resumed: Boolean) {
        this.resumed = resumed
        if (!resumed) clear()
    }

    fun onWindowFocusChanged(focused: Boolean) {
        windowFocused = focused
        if (!focused) clear()
    }

    fun onMessage(data: String?) {
        when (data) {
            "zovio:video:tick" -> {
                if (!resumed || !windowFocused) return
                if (active) {
                    cancel(expiry)
                } else {
                    active = true
                    keepScreenOn(true)
                }
                schedule(expiry, TIMEOUT_MS)
            }
            "zovio:video:stop" -> clear()
        }
    }

    fun clear() {
        if (!active) return
        cancel(expiry)
        active = false
        keepScreenOn(false)
    }

    private companion object {
        const val TIMEOUT_MS = 8_000L
    }
}
