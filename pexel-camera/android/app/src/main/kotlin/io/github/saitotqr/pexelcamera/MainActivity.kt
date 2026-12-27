package io.github.saitotqr.pexelcamera

import android.app.Activity
import android.content.Intent
import android.os.Bundle
import android.provider.Settings
import android.widget.Toast

class MainActivity : Activity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        if (CameraA11yService.instance != null) {
            Toast.makeText(this, R.string.ready, Toast.LENGTH_LONG).show()
        } else {
            Toast.makeText(this, R.string.turn_on, Toast.LENGTH_LONG).show()
            startActivity(Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS))
        }
        finish()
    }
}
