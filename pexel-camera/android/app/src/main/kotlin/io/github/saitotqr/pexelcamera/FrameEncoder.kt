package io.github.saitotqr.pexelcamera

object FrameEncoder {
    private val BAYER_4X4 = intArrayOf(
        0, 8, 2, 10,
        12, 4, 14, 6,
        3, 11, 1, 9,
        15, 7, 13, 5,
    )

    // Pebble packs 1-bit bitmaps with the leftmost pixel in the lowest bit, but palette
    // bitmaps (2-bit) with the leftmost pixel in the highest bits.
    fun encodeGray(argb: IntArray, width: Int, height: Int, rowBytes: Int, bitsPerPixel: Int): ByteArray {
        require(bitsPerPixel == 1 || bitsPerPixel == 2) { "bitsPerPixel must be 1 or 2: $bitsPerPixel" }
        val pixelsPerByte = 8 / bitsPerPixel
        val maxLevel = (1 shl bitsPerPixel) - 1
        val out = ByteArray(rowBytes * height)
        for (y in 0 until height) {
            for (x in 0 until width) {
                val level = ditheredLevel(gray(argb[y * width + x]), x, y, maxLevel)
                val slot = x % pixelsPerByte
                val shift = if (bitsPerPixel == 1) slot else 8 - bitsPerPixel * (slot + 1)
                val index = y * rowBytes + x / pixelsPerByte
                out[index] = (out[index].toInt() or (level shl shift)).toByte()
            }
        }
        return out
    }

    private fun gray(argb: Int): Int {
        val r = (argb shr 16) and 0xFF
        val g = (argb shr 8) and 0xFF
        val b = argb and 0xFF
        return (299 * r + 587 * g + 114 * b) / 1000
    }

    private fun ditheredLevel(gray: Int, x: Int, y: Int, maxLevel: Int): Int {
        val scaled = gray * maxLevel
        val base = scaled / 255
        val remainder = scaled % 255
        val threshold = (2 * BAYER_4X4[(y % 4) * 4 + x % 4] + 1) * 255 / 32
        return minOf(maxLevel, if (remainder > threshold) base + 1 else base)
    }
}
