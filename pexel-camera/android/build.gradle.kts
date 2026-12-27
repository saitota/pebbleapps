plugins {
    alias(libs.plugins.android.application) apply false
    // AGP compiles Kotlin itself; this only pins the Kotlin version, which PebbleKit 2 requires to be 2.4+.
    alias(libs.plugins.kotlin.android) apply false
}
