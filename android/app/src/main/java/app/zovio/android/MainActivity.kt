package app.zovio.android

import android.app.UiModeManager
import android.content.res.Configuration
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.OnBackPressedCallback
import androidx.activity.SystemBarStyle
import androidx.activity.enableEdgeToEdge
import android.graphics.Color
import android.webkit.WebView

open class MainActivity : ComponentActivity() {
    protected open val tvLauncher = false
    private var shell: SiteWebView? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge(SystemBarStyle.dark(Color.TRANSPARENT), SystemBarStyle.dark(Color.TRANSPARENT))
        // Отладочная сборка отдаёт свою страницу инструментам проверки. В релизе это выключено.
        if (BuildConfig.DEBUG) WebView.setWebContentsDebuggingEnabled(true)
        val modeType = getSystemService(UiModeManager::class.java)?.currentModeType
        val useTvEntry = tvLauncher || modeType == Configuration.UI_MODE_TYPE_TELEVISION
        val browser = SiteWebView(this, WebNavigation(BuildConfig.SITE_ORIGIN, BuildConfig.UPDATE_VERSION), useTvEntry)
        shell = browser
        setContentView(browser.view)
        browser.start(savedInstanceState?.getBundle(WEB_STATE))
        onBackPressedDispatcher.addCallback(this, object : OnBackPressedCallback(true) {
            override fun handleOnBackPressed() {
                if (!browser.back()) finish()
            }
        })
    }

    override fun onResume() {
        super.onResume()
        shell?.resume()
    }

    override fun onPause() {
        shell?.pause()
        super.onPause()
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        shell?.onWindowFocusChanged(hasFocus)
    }

    override fun onSaveInstanceState(outState: Bundle) {
        shell?.save()?.let { outState.putBundle(WEB_STATE, it) }
        super.onSaveInstanceState(outState)
    }

    override fun onDestroy() {
        shell?.destroy()
        shell = null
        super.onDestroy()
    }

    private companion object {
        const val WEB_STATE = "site_web_state"
    }
}

class TvActivity : MainActivity() {
    override val tvLauncher = true
}
