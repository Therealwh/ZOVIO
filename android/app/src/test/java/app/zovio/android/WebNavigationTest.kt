package app.zovio.android

import org.junit.Assert.*
import org.junit.Test

class WebNavigationTest {
    private val navigation = WebNavigation("https://staging.example.org:8443", "0.2.3")

    @Test fun `message bridge uses the canonical origin and keeps nondefault ports`() {
        assertEquals("https://staging.example.org:8443", navigation.siteOrigin)
        assertEquals("https://staging.example.org",
            WebNavigation("https://STAGING.example.org:443/", "0.2.3").siteOrigin)
    }

    @Test fun `fresh launches open the homepage with the shell version and TV mode`() {
        assertEquals("https://staging.example.org:8443/?zovio=tv&zovio_platform=android-tv&zovio_version=0.2.3",
            navigation.startPage(tv = true))
        assertEquals("https://staging.example.org:8443/?zovio_platform=android&zovio_version=0.2.3",
            navigation.startPage(tv = false))
    }

    @Test fun `site mode switch and its redirect stay in the WebView`() {
        val urls = listOf("/zovio/display?mode=tv", "/zovio/display?mode=web", "/catalog", "/movie/348")
        for (path in urls) {
            assertEquals(WebNavigation.Destination.WEB_VIEW,
                navigation.forRequest("https://staging.example.org:8443$path", mainFrame = true, userGesture = false))
        }
    }

    @Test fun `main frame rejects other origins and non-HTTPS navigation`() {
        val rejected = listOf(
            "https://staging.example.org/catalog", "https://staging.example.org:8443.evil.example/catalog",
            "https://staging.example.org.evil.example:8443/catalog", "https://@staging.example.org:8443/catalog",
            "http://staging.example.org:8443/catalog", "https:///staging.example.org:8443/catalog",
            "file:///data/example", "content://provider/example", "intent://example", "javascript:void(0)", "about:blank"
        )
        for (url in rejected) {
            assertEquals(url, WebNavigation.Destination.BLOCK,
                navigation.forRequest(url, mainFrame = true, userGesture = true))
        }
    }

    @Test fun `HTTPS player frames and in-page media URLs never launch apps`() {
        for (url in listOf("https://player.example/iframe", "https://t.me/share/url", "about:blank", "about:srcdoc", "blob:https://player.example/123")) {
            assertEquals(url, WebNavigation.Destination.WEB_VIEW,
                navigation.forRequest(url, mainFrame = false, userGesture = true))
        }
        for (url in listOf("http://player.example/iframe", "file:///data/example", "content://provider/example", "intent://example", "about:config")) {
            assertEquals(url, WebNavigation.Destination.BLOCK,
                navigation.forRequest(url, mainFrame = false, userGesture = true))
        }
    }

    @Test fun `only a user gesture can open an allowlisted HTTPS app link`() {
        val link = "https://t.me/share/url"
        assertEquals(WebNavigation.Destination.EXTERNAL_APP,
            navigation.forRequest(link, mainFrame = true, userGesture = true))
        assertEquals(WebNavigation.Destination.BLOCK,
            navigation.forRequest(link, mainFrame = true, userGesture = false))
        for (url in listOf("http://t.me/share/url", "https://t.me:8443/share/url", "https://t.me.example/share/url", "https://x@t.me/share/url", "https://t.me/other")) {
            assertEquals(url, WebNavigation.Destination.BLOCK,
                navigation.forRequest(url, mainFrame = true, userGesture = true))
        }
    }

    @Test fun `GitHub handoff requires a click on a ZOVIO release page or APK`() {
        val github = "https://github.com/Therealwh/ZOVIO/releases"
        val allowed = listOf(github, "$github/latest", "$github/tag/v0.1.0",
            "$github/download/v0.1.0/ZOVIO-debug.apk", "$github/latest/download/ZOVIO-debug.apk",
            "$github/download/v0.1.2/ZOVIO.apk", "$github/latest/download/ZOVIO.apk")
        for (url in allowed) {
            assertEquals(url, WebNavigation.Destination.EXTERNAL_APP,
                navigation.forRequest(url, mainFrame = true, userGesture = true))
            assertEquals(url, WebNavigation.Destination.BLOCK,
                navigation.forRequest(url, mainFrame = true, userGesture = false))
            assertEquals(url, WebNavigation.Destination.WEB_VIEW,
                navigation.forRequest(url, mainFrame = false, userGesture = true))
        }

        val rejected = listOf(
            "https://github.com/other/ZOVIO/releases", "https://github.com/Therealwh/ZOVIO/issues",
            "https://github.com.evil.example/Therealwh/ZOVIO/releases",
            "https://github.com:8443/Therealwh/ZOVIO/releases", "$github/latest?redirect=https://evil.example",
            "$github/tag/not-a-version", "$github/tag/v00.1.0", "$github/download/v0.1.0/other.apk",
            "$github/download/v0.1.0/ZOVIO-debug.apk/extra", "$github/../releases", "$github/latest%2fdownload/ZOVIO-debug.apk",
        )
        for (url in rejected) {
            assertEquals(url, WebNavigation.Destination.BLOCK,
                navigation.forRequest(url, mainFrame = true, userGesture = true))
        }
    }
}
