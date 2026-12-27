package io.github.saitotqr.pexelcamera

import java.util.UUID

object Protocol {
    val WATCHAPP_UUID: UUID = UUID.fromString("6f7de2a1-dd80-4668-a9fb-0f2e9a7581d7")

    const val KEY_WIDTH = 1u
    const val KEY_HEIGHT = 2u
    const val KEY_ROW_BYTES = 3u
    const val KEY_CHUNK_SIZE = 4u
    const val KEY_ROUND = 6u
    const val KEY_FIT = 7u
    const val KEY_PROTOCOL_VERSION = 8u
    const val KEY_BITS_PER_PIXEL = 9u
    const val KEY_FRAME_OFFSET = 10u
    const val KEY_FRAME_DATA = 11u
    const val KEY_SHUTTER = 20u
    const val KEY_STATUS = 21u
    const val KEY_ZOOM = 22u
    const val KEY_OPEN_CAMERA = 23u

    const val STATUS_OK = 0
    const val STATUS_CAMERA_NOT_OPEN = 1
    const val STATUS_SHUTTER_NOT_FOUND = 2
    const val STATUS_INCOMPATIBLE = 3
    const val STATUS_ACCESSIBILITY_OFF = 4
    const val STATUS_ZOOM_UNAVAILABLE = 5
    const val STATUS_CAMERA_GONE = 6

    const val PROTOCOL_VERSION = 1
}
