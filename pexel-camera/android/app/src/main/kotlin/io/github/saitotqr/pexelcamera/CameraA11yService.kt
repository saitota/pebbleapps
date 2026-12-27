package io.github.saitotqr.pexelcamera

import android.accessibilityservice.AccessibilityService
import android.accessibilityservice.GestureDescription
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Path
import android.graphics.Rect
import android.util.Log
import android.view.Display
import android.view.accessibility.AccessibilityEvent
import android.view.accessibility.AccessibilityNodeInfo
import kotlinx.coroutines.delay
import kotlinx.coroutines.suspendCancellableCoroutine
import java.util.concurrent.Executors
import kotlin.coroutines.resume

class Viewfinder(val screen: Bitmap, val area: Framing.Box)

class CameraA11yService : AccessibilityService() {
    private val screenshotExecutor = Executors.newSingleThreadExecutor()

    override fun onServiceConnected() {
        instance = this
    }

    override fun onUnbind(intent: Intent?): Boolean {
        instance = null
        return super.onUnbind(intent)
    }

    override fun onDestroy() {
        screenshotExecutor.shutdown()
        super.onDestroy()
    }

    override fun onAccessibilityEvent(event: AccessibilityEvent?) {}

    override fun onInterrupt() {}

    fun isCameraOnScreen(): Boolean = cameraRoot() != null

    fun openCamera() {
        if (cameraRoot() != null) return
        val intent = packageManager.getLaunchIntentForPackage(PIXEL_CAMERA) ?: return
        startActivity(intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
    }

    fun pressShutter(): Int {
        val root = cameraRoot() ?: return Protocol.STATUS_CAMERA_NOT_OPEN
        val shutter = firstVisibleById(root, SHUTTER_IDS)
            ?: firstMatch(root) { it.contentDescription?.toString()?.lowercase() in SHUTTER_LABELS }
            ?: return Protocol.STATUS_SHUTTER_NOT_FOUND
        val target = if (shutter.isClickable) shutter else firstMatch(shutter) { it != shutter && it.isClickable } ?: shutter
        return if (target.performAction(AccessibilityNodeInfo.ACTION_CLICK) || tap(target.screenBounds())) {
            Protocol.STATUS_OK
        } else {
            Protocol.STATUS_SHUTTER_NOT_FOUND
        }
    }

    fun stepZoom(direction: Int): Boolean {
        val root = cameraRoot() ?: return false
        val toggles = allMatching(root) { zoomValue(it) != null }.sortedBy { zoomValue(it) }
        val current = toggles.indexOfFirst { it.viewIdResourceName.endsWith(SELECTED_ZOOM_SUFFIX) }
        if (current < 0) return false
        val next = toggles.getOrNull(current + direction) ?: return false
        return tap(next.screenBounds())
    }

    suspend fun captureViewfinder(): Viewfinder? {
        val root = cameraRoot() ?: return null
        val screen = screenshot() ?: return null
        val area = (firstVisibleById(root, VIEWFINDER_IDS) ?: root).screenBounds()
        if (!area.intersect(0, 0, screen.width, screen.height) || area.isEmpty) {
            screen.recycle()
            return null
        }
        return Viewfinder(screen, Framing.Box(area.left, area.top, area.width(), area.height()))
    }

    private suspend fun screenshot(): Bitmap? {
        while (true) {
            val result = takeScreenshotOnce()
            if (result.bitmap != null || result.errorCode != ERROR_TAKE_SCREENSHOT_INTERVAL_TIME_SHORT) {
                return result.bitmap
            }
            delay(SCREENSHOT_RETRY_MS)
        }
    }

    private class ScreenshotAttempt(val bitmap: Bitmap?, val errorCode: Int)

    private suspend fun takeScreenshotOnce(): ScreenshotAttempt = suspendCancellableCoroutine { cont ->
        takeScreenshot(Display.DEFAULT_DISPLAY, screenshotExecutor, object : TakeScreenshotCallback {
            override fun onSuccess(result: ScreenshotResult) {
                val bitmap = result.hardwareBuffer.use { buffer ->
                    Bitmap.wrapHardwareBuffer(buffer, result.colorSpace)?.let { hardware ->
                        hardware.copy(Bitmap.Config.ARGB_8888, false).also { hardware.recycle() }
                    }
                }
                cont.resume(ScreenshotAttempt(bitmap, 0))
            }

            override fun onFailure(errorCode: Int) {
                if (errorCode != ERROR_TAKE_SCREENSHOT_INTERVAL_TIME_SHORT) {
                    Log.w(TAG, "takeScreenshot failed: $errorCode")
                }
                cont.resume(ScreenshotAttempt(null, errorCode))
            }
        })
    }

    private fun cameraRoot(): AccessibilityNodeInfo? =
        windows.asSequence().mapNotNull { it.root }.firstOrNull { it.packageName == PIXEL_CAMERA }

    private fun firstVisibleById(root: AccessibilityNodeInfo, ids: List<String>): AccessibilityNodeInfo? =
        ids.firstNotNullOfOrNull { id -> root.findAccessibilityNodeInfosByViewId(id).firstOrNull { it.isVisibleToUser } }

    private fun firstMatch(root: AccessibilityNodeInfo, matches: (AccessibilityNodeInfo) -> Boolean) =
        allMatching(root, matches).firstOrNull()

    private fun allMatching(
        node: AccessibilityNodeInfo,
        matches: (AccessibilityNodeInfo) -> Boolean,
    ): List<AccessibilityNodeInfo> {
        val out = mutableListOf<AccessibilityNodeInfo>()
        fun visit(n: AccessibilityNodeInfo) {
            if (n.isVisibleToUser && matches(n)) out.add(n)
            for (i in 0 until n.childCount) n.getChild(i)?.let(::visit)
        }
        visit(node)
        return out
    }

    private fun zoomValue(node: AccessibilityNodeInfo): Float? =
        node.viewIdResourceName?.substringAfterLast('/')
            ?.takeIf { it.startsWith(ZOOM_TOGGLE_PREFIX) }
            ?.removePrefix(ZOOM_TOGGLE_PREFIX)
            ?.removeSuffix(SELECTED_ZOOM_SUFFIX)
            ?.toFloatOrNull()

    private fun AccessibilityNodeInfo.screenBounds() = Rect().also(::getBoundsInScreen)

    private fun tap(bounds: Rect): Boolean {
        val path = Path().apply { moveTo(bounds.exactCenterX(), bounds.exactCenterY()) }
        val stroke = GestureDescription.StrokeDescription(path, 0, TAP_MS)
        return dispatchGesture(GestureDescription.Builder().addStroke(stroke).build(), null, null)
    }

    companion object {
        private const val TAG = "CameraA11y"
        private const val PIXEL_CAMERA = "com.google.android.GoogleCamera"
        private const val SCREENSHOT_RETRY_MS = 50L
        private const val TAP_MS = 60L
        private const val ZOOM_TOGGLE_PREFIX = "zoom_toggle_"
        private const val SELECTED_ZOOM_SUFFIX = "×"
        private val SHUTTER_IDS = listOf(
            "$PIXEL_CAMERA:id/shutter_button",
            "$PIXEL_CAMERA:id/shutter",
        )
        private val SHUTTER_LABELS = setOf("写真を撮影", "シャッター", "take photo", "shutter")
        private val VIEWFINDER_IDS = listOf("$PIXEL_CAMERA:id/viewfinder_ui")

        @Volatile
        var instance: CameraA11yService? = null
            private set
    }
}
