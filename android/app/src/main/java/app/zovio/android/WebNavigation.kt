package app.zovio.android

import okhttp3.HttpUrl
import okhttp3.HttpUrl.Companion.toHttpUrl
import okhttp3.HttpUrl.Companion.toHttpUrlOrNull

internal class WebNavigation(origin: String, private val updateVersion: String) {
    private val site = origin.toHttpUrl().also {
        require(it.isHttps && it.username.isEmpty() && it.password.isEmpty() &&
            it.encodedPath == "/" && it.query == null && it.fragment == null)
    }

    // HttpUrl serializes the HTTPS default port implicitly, as WebView does for sourceOrigin.
    val siteOrigin: String = site.toString().removeSuffix("/")

    fun startPage(tv: Boolean): String = site.newBuilder().apply {
        if (tv) addQueryParameter("zovio", "tv")
        addQueryParameter("zovio_platform", if (tv) "android-tv" else "android")
        addQueryParameter("zovio_version", updateVersion)
    }.build().toString()

    fun isSite(url: String?): Boolean = httpsUrl(url)?.let {
        it.host == site.host && it.port == site.port
    } == true

    fun forRequest(url: String, mainFrame: Boolean, userGesture: Boolean): Destination {
        if (!mainFrame) {
            val safeFrame = httpsUrl(url) != null || url == "about:blank" || url == "about:srcdoc" ||
                url.startsWith("blob:", ignoreCase = true)
            return if (safeFrame) Destination.WEB_VIEW else Destination.BLOCK
        }
        if (isSite(url)) return Destination.WEB_VIEW
        if (userGesture && isExternalLink(url)) return Destination.EXTERNAL_APP
        return Destination.BLOCK
    }

    private fun isExternalLink(url: String): Boolean {
        val link = httpsUrl(url) ?: return false
        val path = url.substring(8).dropWhile { it !in "/?#" }.takeWhile { it !in "?#" }
        if (link.port != 443 || path != link.encodedPath) return false
        return if (link.host == "github.com") {
            link.query == null && link.fragment == null && githubReleasePath.matches(link.encodedPath)
        } else {
            link.encodedPath == externalPaths[link.host]
        }
    }

    private fun httpsUrl(url: String?): HttpUrl? {
        if (url == null || !url.startsWith("https://", ignoreCase = true) ||
            url.any { it == '\\' || it.isWhitespace() || it.isISOControl() }) return null
        val authority = url.substring(8).takeWhile { it !in "/?#" }
        if (authority.isEmpty() || '@' in authority) return null
        return url.toHttpUrlOrNull()
    }

    enum class Destination { WEB_VIEW, EXTERNAL_APP, BLOCK }

    private companion object {
        val externalPaths = mapOf(
            "vk.com" to "/share.php",
            "t.me" to "/share/url",
            "api.whatsapp.com" to "/send",
            "twitter.com" to "/intent/tweet",
            "www.liveinternet.ru" to "/stat/telegram-news.top/",
        )
        const val RELEASE_TAG = "v(?:0|[1-9][0-9]*)\\.(?:0|[1-9][0-9]*)\\.(?:0|[1-9][0-9]*)"
        val githubReleasePath = Regex(
            "/Therealwh/ZOVIO/releases(?:/latest|/tag/$RELEASE_TAG|/(?:latest/download|download/$RELEASE_TAG)/ZOVIO(?:-debug)?\\.apk)?",
        )
    }
}
