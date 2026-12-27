package io.github.saitotqr.pexelcamera

import android.util.Log
import io.rebble.pebblekit2.client.BasePebbleListenerService
import io.rebble.pebblekit2.client.DefaultPebbleSender
import io.rebble.pebblekit2.common.model.PebbleDictionary
import io.rebble.pebblekit2.common.model.PebbleDictionaryItem
import io.rebble.pebblekit2.common.model.ReceiveResult
import io.rebble.pebblekit2.common.model.TransmissionResult
import io.rebble.pebblekit2.common.model.WatchIdentifier
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlin.time.Duration.Companion.seconds
import kotlin.time.TimeSource
import java.util.UUID

class WatchListenerService : BasePebbleListenerService() {
    private val sender by lazy { DefaultPebbleSender(applicationContext) }
    private var stream: Job? = null

    // Kept outside the stream because the watch restarts the stream with a new HELLO every 5 seconds
    // without images, and that must not trigger another alert.
    @Volatile private var goneNotified = false
    @Volatile private var missingSince: TimeSource.Monotonic.ValueTimeMark? = null

    override suspend fun onMessageReceived(
        watchappUUID: UUID,
        data: PebbleDictionary,
        watch: WatchIdentifier,
    ): ReceiveResult {
        if (watchappUUID != Protocol.WATCHAPP_UUID) return ReceiveResult.Nack
        if (data.containsKey(Protocol.KEY_WIDTH)) {
            receiveHello(data, watch)
        }
        if (data.containsKey(Protocol.KEY_SHUTTER)) {
            coroutineScope.launch {
                sendStatus(watch, CameraA11yService.instance?.pressShutter() ?: Protocol.STATUS_ACCESSIBILITY_OFF)
            }
        }
        if (data.containsKey(Protocol.KEY_ZOOM) && CameraA11yService.instance?.stepZoom(data.int(Protocol.KEY_ZOOM)) != true) {
            coroutineScope.launch { sendStatus(watch, Protocol.STATUS_ZOOM_UNAVAILABLE) }
        }
        if (data.containsKey(Protocol.KEY_OPEN_CAMERA)) {
            val service = CameraA11yService.instance
            if (service == null) {
                coroutineScope.launch { sendStatus(watch, Protocol.STATUS_ACCESSIBILITY_OFF) }
            } else {
                openCamera(service)
            }
        }
        return ReceiveResult.Ack
    }

    override fun onAppOpened(watchappUUID: UUID, watch: WatchIdentifier) {
        if (watchappUUID != Protocol.WATCHAPP_UUID) return
        resetCameraTracking()
        CameraA11yService.instance?.let(::openCamera)
    }

    override fun onAppClosed(watchappUUID: UUID, watch: WatchIdentifier) {
        if (watchappUUID != Protocol.WATCHAPP_UUID) return
        stream?.cancel()
        resetCameraTracking()
    }

    override fun onDestroy() {
        stream?.cancel()
        sender.close()
        super.onDestroy()
    }

    private fun receiveHello(data: PebbleDictionary, watch: WatchIdentifier) {
        stream?.cancel()
        val screen = WatchScreen(
            width = data.int(Protocol.KEY_WIDTH),
            height = data.int(Protocol.KEY_HEIGHT),
            rowBytes = data.int(Protocol.KEY_ROW_BYTES),
            bitsPerPixel = data.int(Protocol.KEY_BITS_PER_PIXEL),
            round = data.int(Protocol.KEY_ROUND) == 1,
        )
        val chunkSize = data.int(Protocol.KEY_CHUNK_SIZE)
        val compatible = data.int(Protocol.KEY_PROTOCOL_VERSION) == Protocol.PROTOCOL_VERSION &&
            screen.bitsPerPixel in 1..2 && screen.width > 0 && screen.height > 0 && screen.rowBytes > 0 && chunkSize > 0
        val status = when {
            !compatible -> Protocol.STATUS_INCOMPATIBLE
            CameraA11yService.instance == null -> Protocol.STATUS_ACCESSIBILITY_OFF
            else -> null
        }
        if (status != null) {
            coroutineScope.launch { sendStatus(watch, status) }
            return
        }
        stream = coroutineScope.launch { streamFrames(watch, screen, data.int(Protocol.KEY_FIT) == 1, chunkSize) }
    }

    private suspend fun streamFrames(watch: WatchIdentifier, screen: WatchScreen, fit: Boolean, chunkSize: Int) {
        while (currentCoroutineContext().isActive) {
            val viewfinder = CameraA11yService.instance?.captureViewfinder()
            if (viewfinder == null) {
                handleMissingViewfinder(watch)
                delay(IDLE_MS)
                continue
            }
            resetCameraTracking()
            val frame = withContext(Dispatchers.Default) {
                try {
                    FrameRenderer.render(viewfinder, screen, fit)
                } finally {
                    viewfinder.screen.recycle()
                }
            }
            if (!sendFrame(watch, frame, chunkSize)) return
        }
    }

    // Pixel Camera is never reopened on its own: it would cover Photos or an incoming call.
    // The watch asks for it with OPEN_CAMERA instead.
    private fun openCamera(service: CameraA11yService) {
        // Pixel Camera takes a moment to start, and that must not count as leaving the screen.
        missingSince = TimeSource.Monotonic.markNow() + LAUNCH_WAIT
        service.openCamera()
    }

    // A failed capture while Pixel Camera is on screen is not "gone": only a missing window counts.
    private suspend fun handleMissingViewfinder(watch: WatchIdentifier) {
        val service = CameraA11yService.instance
        if (service == null || service.isCameraOnScreen()) {
            missingSince = null
            return
        }
        val since = missingSince ?: TimeSource.Monotonic.markNow().also { missingSince = it }
        if (!goneNotified && since.elapsedNow() >= GONE_WAIT) {
            goneNotified = sendStatus(watch, Protocol.STATUS_CAMERA_GONE) == TransmissionResult.Success
        }
    }

    private fun resetCameraTracking() {
        goneNotified = false
        missingSince = null
    }

    private suspend fun sendFrame(watch: WatchIdentifier, frame: ByteArray, chunkSize: Int): Boolean {
        for (offset in frame.indices step chunkSize) {
            val chunk = frame.copyOfRange(offset, minOf(offset + chunkSize, frame.size))
            val result = send(
                watch,
                mapOf(
                    Protocol.KEY_FRAME_OFFSET to PebbleDictionaryItem.UInt32(offset.toUInt()),
                    Protocol.KEY_FRAME_DATA to PebbleDictionaryItem.Bytes(chunk),
                ),
            )
            if (result == TransmissionResult.Success) continue
            Log.w(TAG, "frame send failed at offset=$offset: $result")
            return result !in STOPPING_RESULTS
        }
        return true
    }

    private suspend fun sendStatus(watch: WatchIdentifier, status: Int): TransmissionResult? =
        send(watch, mapOf(Protocol.KEY_STATUS to PebbleDictionaryItem.UInt8(status.toUByte())))

    private suspend fun send(watch: WatchIdentifier, data: PebbleDictionary): TransmissionResult? =
        sender.sendDataToPebble(Protocol.WATCHAPP_UUID, data, listOf(watch))?.get(watch)

    private fun PebbleDictionary.int(key: UInt): Int = when (val item = get(key)) {
        is PebbleDictionaryItem.UInt32 -> item.value.toInt()
        is PebbleDictionaryItem.Int32 -> item.value
        is PebbleDictionaryItem.UInt16 -> item.value.toInt()
        is PebbleDictionaryItem.UInt8 -> item.value.toInt()
        is PebbleDictionaryItem.Int8 -> item.value.toInt()
        else -> 0
    }

    private companion object {
        const val TAG = "WatchListener"
        const val IDLE_MS = 500L
        val GONE_WAIT = 1.seconds
        val LAUNCH_WAIT = 2.seconds
        val STOPPING_RESULTS = setOf(
            null,
            TransmissionResult.FailedWatchNotConnected,
            TransmissionResult.FailedDifferentAppOpen,
            TransmissionResult.FailedNoPermissions,
        )
    }
}
