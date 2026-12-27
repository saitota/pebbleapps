package io.github.saitotqr.pexelcamera

import io.github.saitotqr.pexelcamera.Framing.Box
import org.junit.Assert.assertEquals
import org.junit.Test

class FramingTest {
    private val pixelViewfinder = Box(0, 159, 960, 1280)

    @Test
    fun fillCropsCenterSquareOfViewfinder() {
        val plan = Framing.plan(pixelViewfinder, 260, 260, fit = false, round = true)
        assertEquals(Box(0, 159 + 160, 960, 960), plan.source)
        assertEquals(Box(0, 0, 260, 260), plan.target)
    }

    @Test
    fun fitOnRoundPutsWholePhotoInsideCircle() {
        val plan = Framing.plan(pixelViewfinder, 260, 260, fit = true, round = true)
        assertEquals(pixelViewfinder, plan.source)
        assertEquals(Box(52, 26, 156, 208), plan.target)
    }

    @Test
    fun fillOnRectangleCropsToScreenAspect() {
        val plan = Framing.plan(pixelViewfinder, 200, 228, fit = false, round = false)
        assertEquals(Box(0, 159 + 93, 960, 1094), plan.source)
        assertEquals(Box(0, 0, 200, 228), plan.target)
    }

    @Test
    fun fitOnRectangleLetterboxes() {
        val plan = Framing.plan(pixelViewfinder, 200, 228, fit = true, round = false)
        assertEquals(Box(14, 0, 171, 228), plan.target)
    }
}
