package io.github.saitotqr.pexelcamera

import org.junit.Assert.assertArrayEquals
import org.junit.Test

class FrameEncoderTest {
    private val black = 0xFF000000.toInt()
    private val white = 0xFFFFFFFF.toInt()

    @Test
    fun blackIsAllZero() {
        val out = FrameEncoder.encodeGray(IntArray(8) { black }, 4, 2, 1, 2)
        assertArrayEquals(byteArrayOf(0, 0), out)
    }

    @Test
    fun whiteFillsPixelsAndLeavesRowPaddingZero() {
        val out = FrameEncoder.encodeGray(IntArray(10) { white }, 5, 2, 2, 2)
        assertArrayEquals(byteArrayOf(0xFF.toByte(), 0xC0.toByte(), 0xFF.toByte(), 0xC0.toByte()), out)
    }

    @Test
    fun twoBitPutsLeftmostPixelInHighBits() {
        val pixels = intArrayOf(white, black, black, black)
        val out = FrameEncoder.encodeGray(pixels, 4, 1, 1, 2)
        assertArrayEquals(byteArrayOf(0xC0.toByte()), out)
    }

    @Test
    fun oneBitPutsLeftmostPixelInLowBit() {
        val pixels = intArrayOf(white, black, black, black, black, black, black, black, white)
        val out = FrameEncoder.encodeGray(pixels, 9, 1, 4, 1)
        assertArrayEquals(byteArrayOf(0x01, 0x01, 0, 0), out)
    }

    @Test
    fun midGrayDithersBetweenTwoLevels() {
        val gray = 0xFF808080.toInt()
        val out = FrameEncoder.encodeGray(IntArray(16) { gray }, 4, 4, 1, 2)
        val levels = out.flatMap { byte -> (0 until 4).map { (byte.toInt() shr (6 - 2 * it)) and 3 } }.toSet()
        assertArrayEquals(intArrayOf(1, 2), levels.sorted().toIntArray())
    }

    @Test
    fun midGrayOnOneBitMixesBlackAndWhite() {
        val gray = 0xFF808080.toInt()
        val out = FrameEncoder.encodeGray(IntArray(32) { gray }, 8, 4, 1, 1)
        val bits = out.sumOf { Integer.bitCount(it.toInt() and 0xFF) }
        assert(bits in 12..20) { "expected about half white, got $bits of 32" }
    }
}
