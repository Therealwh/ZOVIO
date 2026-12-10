package app.zovio.android

import android.annotation.SuppressLint
import android.content.Intent
import android.content.pm.ActivityInfo
import android.graphics.Color
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.Message
import android.view.View
import android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
import android.webkit.CookieManager
import android.webkit.RenderProcessGoneDetail
import android.webkit.WebChromeClient
import android.webkit.WebResourceError
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebSettings
import android.webkit.WebView
import android.webkit.WebViewClient
import android.widget.Button
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.ProgressBar
import android.widget.TextView
import android.widget.Toast
import androidx.core.net.toUri
import androidx.core.view.ViewCompat
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import androidx.core.view.isVisible
import androidx.webkit.WebMessageCompat
import androidx.webkit.WebViewCompat
import androidx.webkit.WebViewFeature
import app.zovio.android.WebNavigation.Destination.BLOCK
import app.zovio.android.WebNavigation.Destination.EXTERNAL_APP
import app.zovio.android.WebNavigation.Destination.WEB_VIEW

internal class SiteWebView(
    private val activity: MainActivity,
    private val navigation: WebNavigation,
    private val tv: Boolean,
) {
    val view = FrameLayout(activity).apply { setBackgroundColor(SURFACE) }
    private val content = LinearLayout(activity).apply { orientation = LinearLayout.VERTICAL }
    private val loading = ProgressBar(activity, null, android.R.attr.progressBarStyleHorizontal).apply {
        max = 100
        visibility = View.INVISIBLE
    }
    private val browserHolder = FrameLayout(activity)
    private val startup = activity.layoutInflater.inflate(R.layout.zovio_startup, browserHolder, false)
    private var firstPageVisible = false
    private val startupTimeout = Runnable {
        if (startup.isVisible) {
            web?.stopLoading()
            showError("Не удалось открыть ZOVIO. Проверьте подключение к интернету.")
        }
    }
    private val errorMessage = TextView(activity).apply { setTextColor(Color.WHITE) }
    private val retry = Button(activity).apply {
        text = "Повторить"
        setOnClickListener { open(lastPage) }
    }
    private val errorPanel = LinearLayout(activity).apply {
        orientation = LinearLayout.VERTICAL
        gravity = android.view.Gravity.CENTER
        setPadding(dp(24), dp(24), dp(24), dp(24))
        setBackgroundColor(SURFACE)
        isVisible = false
        addView(errorMessage)
        addView(retry)
    }
    private var web: WebView? = null
    private var lastPage = navigation.startPage(tv)
    private var fullscreen: Fullscreen? = null
    private val cookies = CookieManager.getInstance()
    private val playbackHandler = Handler(Looper.getMainLooper())
    private val playback = PlaybackLease(
        schedule = { task, delay -> playbackHandler.postDelayed(task, delay) },
        cancel = playbackHandler::removeCallbacks,
        keepScreenOn = { keepOn ->
            if (keepOn) activity.window.addFlags(FLAG_KEEP_SCREEN_ON)
            else activity.window.clearFlags(FLAG_KEEP_SCREEN_ON)
        },
    )
    private var playbackPage = PlaybackPage.LOADING

    init {
        view.addView(content, FrameLayout.LayoutParams(-1, -1))
        ViewCompat.setOnApplyWindowInsetsListener(content) { target, insets ->
            val safe = insets.getInsets(WindowInsetsCompat.Type.systemBars() or WindowInsetsCompat.Type.displayCutout())
            val ime = insets.getInsets(WindowInsetsCompat.Type.ime())
            target.setPadding(safe.left, safe.top, safe.right, maxOf(safe.bottom, ime.bottom))
            insets
        }
        content.addView(loading, LinearLayout.LayoutParams(-1, dp(3)))
        content.addView(browserHolder, LinearLayout.LayoutParams(-1, 0, 1f))
        browserHolder.addView(startup)
        browserHolder.addView(errorPanel, FrameLayout.LayoutParams(-1, -1))
    }

    fun start(state: Bundle?) {
        val browser = createWebView()
        showStartup()
        val restored = state?.let(browser::restoreState)?.currentItem?.url
        if (restored != null && navigation.isSite(restored)) {
            lastPage = restored
        } else {
            if (restored != null) disposeWebView(browser)
            open(lastPage)
        }
        if (tv) web?.requestFocus()
    }

    fun back(): Boolean {
        if (hideFullscreen()) return true
        val browser = web ?: return false
        val history = browser.copyBackForwardList()
        val previous = (history.currentIndex - 1 downTo 0).firstOrNull { navigation.isSite(history.getItemAtIndex(it)?.url) }
            ?: return false
        playback.clear()
        hideError()
        browser.goBackOrForward(previous - history.currentIndex)
        return true
    }

    fun resume() {
        playback.onWindowFocusChanged(activity.hasWindowFocus())
        playback.onResumeChanged(true)
        web?.onResume()
    }

    fun onWindowFocusChanged(focused: Boolean) {
        playback.onWindowFocusChanged(focused)
    }

    fun pause() {
        playback.onResumeChanged(false)
        web?.onPause()
        cookies.flush()
    }

    fun save(): Bundle? = web?.let { browser -> Bundle().takeIf { browser.saveState(it) != null } }

    fun destroy() {
        playback.onResumeChanged(false)
        startup.removeCallbacks(startupTimeout)
        hideFullscreen()
        web?.let(::disposeWebView)
    }

    private fun disposeWebView(browser: WebView) {
        web = null
        playback.clear()
        browserHolder.removeView(browser)
        browser.destroy()
    }

    private fun open(url: String) {
        if (!navigation.isSite(url)) return
        val browser = web ?: createWebView()
        val retrying = errorPanel.isVisible
        startPlaybackNavigation()
        hideError()
        if (!firstPageVisible) showStartup()
        if (retrying && browser.url == url) browser.reload() else browser.loadUrl(url)
    }

    private fun startPlaybackNavigation() {
        playbackPage = PlaybackPage.LOADING
        playback.clear()
    }

    private fun failPlaybackNavigation() {
        playbackPage = PlaybackPage.FAILED
        playback.clear()
    }

    @SuppressLint("SetJavaScriptEnabled")
    private fun createWebView(): WebView = WebView(activity).also { browser ->
        web = browser
        browser.setBackgroundColor(SURFACE)
        browser.isFocusableInTouchMode = true
        browser.settings.apply {
            javaScriptEnabled = true
            domStorageEnabled = true
            useWideViewPort = true
            allowFileAccess = false
            allowContentAccess = false
            mixedContentMode = WebSettings.MIXED_CONTENT_NEVER_ALLOW
            setSupportMultipleWindows(true)
        }
        cookies.setAcceptCookie(true)
        cookies.setAcceptThirdPartyCookies(browser, false)
        browser.webViewClient = SiteClient()
        browser.webChromeClient = SiteChrome()
        if (WebViewFeature.isFeatureSupported(WebViewFeature.WEB_MESSAGE_LISTENER)) {
            WebViewCompat.addWebMessageListener(browser, "zovioPlayback", setOf(navigation.siteOrigin)) {
                sourceView, message, sourceOrigin, isMainFrame, _ ->
                if (sourceView === web && isMainFrame && sourceOrigin.toString() == navigation.siteOrigin &&
                    playbackPage == PlaybackPage.READY && message.type == WebMessageCompat.TYPE_STRING
                ) {
                    playback.onMessage(message.data)
                }
            }
        }
        browserHolder.addView(browser, 0, FrameLayout.LayoutParams(-1, -1))
    }

    private inner class SiteClient : WebViewClient() {
        override fun shouldInterceptRequest(view: WebView, request: WebResourceRequest): WebResourceResponse? {
            if (!request.isForMainFrame || navigation.isSite(request.url.toString())) return null
            return WebResourceResponse("text/plain", "UTF-8", 403, "Forbidden", emptyMap(), null)
        }

        override fun shouldOverrideUrlLoading(view: WebView, request: WebResourceRequest): Boolean {
            if (view != web) return true
            val url = request.url.toString()
            val userGesture = request.hasGesture() && !request.isRedirect && navigation.isSite(view.url)
            return when (navigation.forRequest(url, request.isForMainFrame, userGesture)) {
                WEB_VIEW -> false
                EXTERNAL_APP -> {
                    openExternal(url)
                    true
                }
                BLOCK -> true
            }
        }

        override fun onPageStarted(view: WebView, url: String, favicon: android.graphics.Bitmap?) {
            if (view != web) return
            startPlaybackNavigation()
            if (!navigation.isSite(url)) {
                view.stopLoading()
                showError("Страница находится за пределами сайта ZOVIO.")
                return
            }
            lastPage = url
            hideError()
        }

        override fun onPageCommitVisible(view: WebView, url: String) {
            if (view == web && navigation.isSite(url) && playbackPage == PlaybackPage.LOADING) {
                playbackPage = PlaybackPage.READY
            }
        }

        override fun onPageFinished(view: WebView, url: String) {
            if (view != web || !navigation.isSite(url)) return
            cookies.flush()
            if (view.url != url || errorPanel.isVisible || firstPageVisible) return
            view.postVisualStateCallback(0, object : WebView.VisualStateCallback() {
                override fun onComplete(requestId: Long) {
                    if (view == web && view.url == url && !errorPanel.isVisible && !firstPageVisible) {
                        firstPageVisible = true
                        hideStartup()
                        if (tv) view.requestFocus()
                    }
                }
            })
        }

        override fun doUpdateVisitedHistory(view: WebView, url: String, isReload: Boolean) {
            // The website may also navigate via history.pushState without a page-start callback.
            if (view == web && !errorPanel.isVisible && navigation.isSite(url)) {
                if (url != lastPage) playback.clear()
                lastPage = url
            }
        }

        override fun onReceivedError(view: WebView, request: WebResourceRequest, error: WebResourceError) {
            if (view != web || !request.isForMainFrame) return
            val url = request.url.toString()
            if (navigation.isSite(url)) {
                lastPage = url
                showError("Не удалось загрузить страницу. Проверьте подключение к интернету.")
            } else {
                failPlaybackNavigation()
            }
        }

        override fun onReceivedHttpError(view: WebView, request: WebResourceRequest, response: WebResourceResponse) {
            if (view != web || !request.isForMainFrame) return
            val url = request.url.toString()
            if (navigation.isSite(url) && response.statusCode >= 500) {
                lastPage = url
                showError("Сайт временно недоступен.")
            } else {
                failPlaybackNavigation()
            }
        }

        override fun onRenderProcessGone(view: WebView, detail: RenderProcessGoneDetail): Boolean {
            if (view == web) {
                failPlaybackNavigation()
                hideFullscreen()
                disposeWebView(view)
                showError("Страница закрылась. Откройте её снова.")
            }
            return true
        }
    }

    private inner class SiteChrome : WebChromeClient() {
        override fun onProgressChanged(view: WebView, newProgress: Int) {
            if (view != web) return
            loading.progress = newProgress
            loading.visibility = if (firstPageVisible && newProgress < 100 && !errorPanel.isVisible) View.VISIBLE else View.INVISIBLE
        }

        override fun onCreateWindow(view: WebView, isDialog: Boolean, isUserGesture: Boolean, resultMsg: Message): Boolean {
            if (view != web || !isUserGesture || !navigation.isSite(view.url)) return false
            // Forward an explicit anchor click without creating an unrestricted popup WebView.
            val hit = view.hitTestResult
            if (hit.type != WebView.HitTestResult.SRC_ANCHOR_TYPE) return false
            val url = hit.extra ?: return false
            when (navigation.forRequest(url, mainFrame = true, userGesture = true)) {
                WEB_VIEW -> open(url)
                EXTERNAL_APP -> openExternal(url)
                BLOCK -> Unit
            }
            return false
        }

        override fun onShowCustomView(video: View, callback: CustomViewCallback) {
            if (fullscreen != null || video.parent != null) {
                callback.onCustomViewHidden()
                return
            }
            val insets = WindowCompat.getInsetsController(activity.window, view)
            val bars = ViewCompat.getRootWindowInsets(view)
            fullscreen = Fullscreen(video, callback, activity.requestedOrientation, insets.systemBarsBehavior,
                bars?.isVisible(WindowInsetsCompat.Type.statusBars()) ?: true,
                bars?.isVisible(WindowInsetsCompat.Type.navigationBars()) ?: true)
            view.addView(video, FrameLayout.LayoutParams(-1, -1))
            content.visibility = View.INVISIBLE
            if (!tv) activity.requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
            insets.systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            insets.hide(WindowInsetsCompat.Type.systemBars())
            video.requestFocus()
        }

        override fun onHideCustomView() { hideFullscreen() }
    }

    private fun hideFullscreen(): Boolean {
        val previous = fullscreen ?: return false
        fullscreen = null
        view.removeView(previous.video)
        content.visibility = View.VISIBLE
        if (!tv) activity.requestedOrientation = previous.orientation
        val insets = WindowCompat.getInsetsController(activity.window, view)
        insets.systemBarsBehavior = previous.barsBehavior
        restoreBar(insets, WindowInsetsCompat.Type.statusBars(), previous.statusVisible)
        restoreBar(insets, WindowInsetsCompat.Type.navigationBars(), previous.navigationVisible)
        previous.callback.onCustomViewHidden()
        web?.requestFocus()
        return true
    }

    private fun restoreBar(insets: WindowInsetsControllerCompat, bar: Int, visible: Boolean) {
        if (visible) insets.show(bar) else insets.hide(bar)
    }

    private fun showStartup() {
        startup.isVisible = true
        startup.removeCallbacks(startupTimeout)
        startup.postDelayed(startupTimeout, 25_000L)
    }

    private fun hideStartup() {
        startup.removeCallbacks(startupTimeout)
        startup.isVisible = false
    }

    private fun showError(message: String) {
        failPlaybackNavigation()
        hideStartup()
        errorMessage.text = message
        loading.visibility = View.INVISIBLE
        web?.visibility = View.INVISIBLE
        errorPanel.isVisible = true
        retry.requestFocus()
    }

    private fun hideError() {
        val wasVisible = errorPanel.isVisible
        errorPanel.isVisible = false
        web?.isVisible = true
        if (wasVisible) web?.requestFocus()
    }

    private fun openExternal(url: String) {
        try {
            activity.startActivity(Intent(Intent.ACTION_VIEW, url.toUri()).addCategory(Intent.CATEGORY_BROWSABLE))
        } catch (_: android.content.ActivityNotFoundException) {
            Toast.makeText(activity, "Не удалось открыть ссылку", Toast.LENGTH_SHORT).show()
        } catch (_: SecurityException) {
            Toast.makeText(activity, "Не удалось открыть ссылку", Toast.LENGTH_SHORT).show()
        }
    }

    private fun dp(value: Int) = (value * activity.resources.displayMetrics.density).toInt()

    private data class Fullscreen(
        val video: View,
        val callback: WebChromeClient.CustomViewCallback,
        val orientation: Int,
        val barsBehavior: Int,
        val statusVisible: Boolean,
        val navigationVisible: Boolean,
    )

    private enum class PlaybackPage { LOADING, READY, FAILED }

    private companion object {
        const val SURFACE = 0xFF0C1119.toInt()
    }
}
