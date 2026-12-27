import groovy.json.JsonSlurper

plugins {
    alias(libs.plugins.android.application)
}

// The APK and the pbw are released together, so the version is kept only in the watchapp's package.json.
val appVersion = (JsonSlurper().parse(rootDir.resolve("../watch/package.json")) as Map<*, *>)["version"] as String
val keystore = providers.environmentVariable("PEXEL_KEYSTORE")

android {
    namespace = "io.github.saitotqr.pexelcamera"
    compileSdk = 37

    defaultConfig {
        applicationId = "io.github.saitotqr.pexelcamera"
        minSdk = 30
        targetSdk = 36
        versionCode = appVersion.split(".").map(String::toInt).let { (major, minor, patch) -> major * 10000 + minor * 100 + patch }
        versionName = appVersion
    }
    if (keystore.isPresent) {
        signingConfigs.create("release") {
            storeFile = file(keystore.get())
            storePassword = providers.environmentVariable("PEXEL_KEYSTORE_PASSWORD").get()
            keyAlias = "release"
            keyPassword = storePassword
        }
        buildTypes.getByName("release").signingConfig = signingConfigs.getByName("release")
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

kotlin {
    jvmToolchain(17)
}

dependencies {
    implementation(libs.pebblekit)
    testImplementation(libs.junit)
}
