package io.github.saitotqr.pexelcamera

import org.junit.Assert.assertEquals
import org.junit.Test
import java.io.File

class ProtocolTest {
    @Test
    fun messageKeysMatchWatchPackageJson() {
        val json = File("../../watch/package.json").readText()
        val keys = Regex("\"([A-Z_]+)\":\\s*(\\d+)").findAll(json).associate { it.groupValues[1] to it.groupValues[2].toUInt() }
        val expected = mapOf(
            "WIDTH" to Protocol.KEY_WIDTH,
            "HEIGHT" to Protocol.KEY_HEIGHT,
            "ROW_BYTES" to Protocol.KEY_ROW_BYTES,
            "CHUNK_SIZE" to Protocol.KEY_CHUNK_SIZE,
            "ROUND" to Protocol.KEY_ROUND,
            "FIT" to Protocol.KEY_FIT,
            "PROTOCOL_VERSION" to Protocol.KEY_PROTOCOL_VERSION,
            "BITS_PER_PIXEL" to Protocol.KEY_BITS_PER_PIXEL,
            "FRAME_OFFSET" to Protocol.KEY_FRAME_OFFSET,
            "FRAME_DATA" to Protocol.KEY_FRAME_DATA,
            "SHUTTER" to Protocol.KEY_SHUTTER,
            "STATUS" to Protocol.KEY_STATUS,
            "ZOOM" to Protocol.KEY_ZOOM,
            "OPEN_CAMERA" to Protocol.KEY_OPEN_CAMERA,
        )
        assertEquals(expected, keys)
    }
}
