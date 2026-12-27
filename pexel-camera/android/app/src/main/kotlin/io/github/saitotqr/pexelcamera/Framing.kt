package io.github.saitotqr.pexelcamera

import kotlin.math.roundToInt
import kotlin.math.sqrt

object Framing {
    data class Box(val left: Int, val top: Int, val width: Int, val height: Int)

    class Plan(val source: Box, val target: Box)

    fun plan(viewfinder: Box, width: Int, height: Int, fit: Boolean, round: Boolean): Plan =
        if (fit) fitWhole(viewfinder, width, height, round) else fillScreen(viewfinder, width, height)

    private fun fillScreen(viewfinder: Box, width: Int, height: Int): Plan {
        val scale = maxOf(width.toFloat() / viewfinder.width, height.toFloat() / viewfinder.height)
        val cropWidth = minOf(viewfinder.width, (width / scale).roundToInt())
        val cropHeight = minOf(viewfinder.height, (height / scale).roundToInt())
        val source = Box(
            viewfinder.left + (viewfinder.width - cropWidth) / 2,
            viewfinder.top + (viewfinder.height - cropHeight) / 2,
            cropWidth,
            cropHeight,
        )
        return Plan(source, Box(0, 0, width, height))
    }

    private fun fitWhole(viewfinder: Box, width: Int, height: Int, round: Boolean): Plan {
        val aspect = viewfinder.width.toFloat() / viewfinder.height
        val (targetWidth, targetHeight) = if (round) {
            val diameter = minOf(width, height)
            val h = diameter / sqrt(1 + aspect * aspect)
            (aspect * h).toInt() to h.toInt()
        } else {
            val scale = minOf(width.toFloat() / viewfinder.width, height.toFloat() / viewfinder.height)
            (viewfinder.width * scale).toInt() to (viewfinder.height * scale).toInt()
        }
        val target = Box((width - targetWidth) / 2, (height - targetHeight) / 2, targetWidth, targetHeight)
        return Plan(viewfinder, target)
    }
}
