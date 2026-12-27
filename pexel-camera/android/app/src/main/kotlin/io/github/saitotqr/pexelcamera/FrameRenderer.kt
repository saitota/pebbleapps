package io.github.saitotqr.pexelcamera

import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Rect

class WatchScreen(
    val width: Int,
    val height: Int,
    val rowBytes: Int,
    val bitsPerPixel: Int,
    val round: Boolean,
)

object FrameRenderer {
    private val paint = Paint(Paint.FILTER_BITMAP_FLAG)

    fun render(viewfinder: Viewfinder, screen: WatchScreen, fit: Boolean): ByteArray {
        val plan = Framing.plan(viewfinder.area, screen.width, screen.height, fit, screen.round)
        val frame = Bitmap.createBitmap(screen.width, screen.height, Bitmap.Config.ARGB_8888)
        Canvas(frame).apply {
            drawColor(Color.BLACK)
            drawBitmap(viewfinder.screen, plan.source.toRect(), plan.target.toRect(), paint)
        }
        val pixels = IntArray(screen.width * screen.height)
        frame.getPixels(pixels, 0, screen.width, 0, 0, screen.width, screen.height)
        frame.recycle()
        return FrameEncoder.encodeGray(pixels, screen.width, screen.height, screen.rowBytes, screen.bitsPerPixel)
    }

    private fun Framing.Box.toRect() = Rect(left, top, left + width, top + height)
}
