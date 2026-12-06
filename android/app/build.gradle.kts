import java.net.URI

plugins {
    id("com.android.application") version "8.13.2"
    id("org.jetbrains.kotlin.android") version "2.3.21"
}

val configuredOrigin = providers.gradleProperty("zovio.siteOrigin").orElse("https://telegram-news.top").get()
val siteOrigin = URI(configuredOrigin)
val updateVersion = "0.1.0"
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
        versionCode = 1
        versionName = updateVersion
        buildConfigField("String", "UPDATE_VERSION", "\"$updateVersion\"")
        buildConfigField("String", "SITE_ORIGIN", "\"${siteOrigin.toASCIIString().trimEnd('/')}\"")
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
    implementation("com.squareup.okhttp3:okhttp:4.12.0")
    testImplementation("junit:junit:4.13.2")
}
