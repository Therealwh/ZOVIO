import java.net.URI

plugins {
    id("com.android.application") version "8.13.2"
    id("org.jetbrains.kotlin.android") version "2.3.21"
}

val configuredOrigin = providers.gradleProperty("zovio.siteOrigin").orElse("https://telegram-news.top").get()
val siteOrigin = URI(configuredOrigin)
val updateVersion = "0.1.3"
val releaseCode = providers.gradleProperty("zovio.versionCode").map(String::toInt).orElse(10)
val releaseSigning = listOf("ZOVIO_KEYSTORE", "ZOVIO_STORE_PASSWORD", "ZOVIO_KEY_ALIAS", "ZOVIO_KEY_PASSWORD")
    .map { providers.environmentVariable(it).orNull?.takeIf(String::isNotEmpty) }
require(releaseSigning.all { it == null } || releaseSigning.none { it == null }) {
    "Set all four ZOVIO signing variables to build a signed release."
}
require(siteOrigin.scheme == "https" && siteOrigin.host != null && siteOrigin.userInfo == null &&
    siteOrigin.rawQuery == null && siteOrigin.rawFragment == null && siteOrigin.path in listOf("", "/")) {
    "zovio.siteOrigin must be an HTTPS origin"
}

android {
    namespace = "app.zovio.android"
    compileSdk = 36

    defaultConfig {
        applicationId = "app.zovio.android"
        minSdk = 24
        targetSdk = 36
        versionCode = releaseCode.get()
        versionName = updateVersion
        buildConfigField("String", "UPDATE_VERSION", "\"$updateVersion\"")
        buildConfigField("String", "SITE_ORIGIN", "\"${siteOrigin.toASCIIString().trimEnd('/')}\"")
    }

    if (releaseSigning.none { it == null }) {
        val (path, password, alias, keyPassword) = releaseSigning
        val releaseKey = signingConfigs.create("production") {
            storeFile = file(requireNotNull(path))
            storeType = "PKCS12"
            storePassword = password
            keyAlias = alias
            this.keyPassword = keyPassword
        }
        buildTypes.getByName("release").signingConfig = releaseKey
    }

    buildTypes {
        debug {
            applicationIdSuffix = ".debug"
            versionNameSuffix = "-debug"
        }
    }

    buildFeatures {
        buildConfig = true
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

kotlin { jvmToolchain(21); compilerOptions { jvmTarget.set(org.jetbrains.kotlin.gradle.dsl.JvmTarget.JVM_17) } }

// Оболочка — только WebView в окне: интерфейс каталога, вход и плееры показывает сайт.
dependencies {
    implementation("androidx.activity:activity-ktx:1.13.0")
    implementation("androidx.core:core-ktx:1.18.0")
    implementation("androidx.webkit:webkit:1.17.1")
    implementation("com.squareup.okhttp3:okhttp:4.12.0")
    testImplementation("junit:junit:4.13.2")
}
