package app.zovio.android

import okhttp3.HttpUrl
import okhttp3.HttpUrl.Companion.toHttpUrl
import okhttp3.HttpUrl.Companion.toHttpUrlOrNull

internal class WebNavigation(origin: String) {
    private val site = origin.toHttpUrl().also {
        require(it.isHttps && it.username.isEmpty() && it.password.isEmpty() &&
            it.encodedPath == "/" && it.query == null && it.fragment == null)
    }

    fun startPage(tv: Boolean): String = site.newBuilder().encodedPath("/catalog").apply {
        if (tv) addQueryParameter("zovio", "tv")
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

    private fun isExternalLink(url: String): Boolean = httpsUrl(url)?.let {
        it.port == 443 && it.host in externalLinks
    } == true

    private fun httpsUrl(url: String?): HttpUrl? {
        if (url == null || !url.startsWith("https://", ignoreCase = true) ||
            url.any { it == '\\' || it.isWhitespace() || it.isISOControl() }) return null
        val authority = url.substring(8).takeWhile { it !in "/?#" }
        if (authority.isEmpty() || '@' in authority) return null
        return url.toHttpUrlOrNull()
    }

    enum class Destination { WEB_VIEW, EXTERNAL_APP, BLOCK }

    private companion object {
        val externalLinks = setOf("vk.com", "t.me", "api.whatsapp.com", "twitter.com", "www.liveinternet.ru")
    }
}
