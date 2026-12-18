package com.iot.blemonitor

import android.annotation.SuppressLint
import android.bluetooth.BluetoothManager
import android.bluetooth.le.BluetoothLeScanner
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context

/** Gói quảng bá thô có Manufacturer Data company 0x02FF (dùng cho màn hình Câu 2). */
data class RawAdvertisement(
    val payload: ByteArray,
    val deviceName: String?,
    val deviceAddress: String,
    val rssi: Int,
    /** Thời điểm nhận theo đồng hồ khởi động (SystemClock.elapsedRealtime), ms. */
    val elapsedRealtimeMs: Long,
)

class BleScannerController(
    private val context: Context,
    private val onPacket: (BleSensorPacket) -> Unit,
    private val onStateChanged: (isScanning: Boolean, errorMessage: String?) -> Unit,
    /** Tùy chọn: nhận mọi gói company 0x02FF ở dạng thô, trước khi giải mã Câu 1. */
    private val onRawPacket: ((RawAdvertisement) -> Unit)? = null,
) {
    var isScanning: Boolean = false
        private set

    private var activeScanner: BluetoothLeScanner? = null

    private val scanCallback = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            handleScanResult(result)
        }

        override fun onBatchScanResults(results: MutableList<ScanResult>) {
            for (result in results) {
                handleScanResult(result)
            }
        }

        override fun onScanFailed(errorCode: Int) {
            isScanning = false
            activeScanner = null
            onStateChanged(false, mapScanError(errorCode))
        }
    }

    @SuppressLint("MissingPermission")
    fun startScan(): Boolean {
        if (isScanning) {
            return true
        }

        val bluetoothManager =
            context.getSystemService(Context.BLUETOOTH_SERVICE) as? BluetoothManager
        val adapter = bluetoothManager?.adapter
        if (adapter == null) {
            isScanning = false
            onStateChanged(false, "Thiết bị không hỗ trợ Bluetooth.")
            return false
        }

        if (!adapter.isEnabled) {
            isScanning = false
            onStateChanged(false, "Bluetooth đang tắt. Vui lòng bật Bluetooth trước khi quét.")
            return false
        }

        val scanner = adapter.bluetoothLeScanner
        if (scanner == null) {
            isScanning = false
            onStateChanged(false, "Không khởi tạo được bộ quét BLE trên thiết bị.")
            return false
        }

        val settings = ScanSettings.Builder()
            .setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY)
            .setCallbackType(ScanSettings.CALLBACK_TYPE_ALL_MATCHES)
            .setMatchMode(ScanSettings.MATCH_MODE_AGGRESSIVE)
            .build()

        return try {
            scanner.startScan(emptyList<ScanFilter>(), settings, scanCallback)
            activeScanner = scanner
            isScanning = true
            onStateChanged(true, null)
            true
        } catch (_: SecurityException) {
            isScanning = false
            activeScanner = null
            onStateChanged(false, "Thiếu quyền Bluetooth hoặc Vị trí để quét BLE.")
            false
        } catch (ex: IllegalStateException) {
            isScanning = false
            activeScanner = null
            onStateChanged(false, "Không thể bắt đầu quét BLE: ${ex.message ?: "lỗi trạng thái"}")
            false
        }
    }

    @SuppressLint("MissingPermission")
    fun stopScan() {
        val scanner = activeScanner
        val wasScanning = isScanning
        isScanning = false
        activeScanner = null

        if (scanner != null) {
            try {
                scanner.stopScan(scanCallback)
            } catch (_: SecurityException) {
                onStateChanged(false, "Thiếu quyền Bluetooth khi dừng quét BLE.")
                return
            } catch (_: IllegalStateException) {
                // Bluetooth adapter may have already been turned off.
            }
        }

        if (wasScanning) {
            onStateChanged(false, null)
        }
    }

    @SuppressLint("MissingPermission")
    private fun handleScanResult(result: ScanResult) {
        val scanRecord = result.scanRecord ?: return
        val payload = scanRecord.getManufacturerSpecificData(BlePacketDecoder.COMPANY_ID) ?: return

        val rawName = scanRecord.deviceName?.takeIf { it.isNotBlank() }
            ?: result.device?.name?.takeIf { it.isNotBlank() }

        onRawPacket?.invoke(
            RawAdvertisement(
                payload = payload,
                deviceName = rawName,
                deviceAddress = result.device?.address.orEmpty(),
                rssi = result.rssi,
                elapsedRealtimeMs = result.timestampNanos / 1_000_000L,
            )
        )

        if (!BlePacketDecoder.isTargetDevice(rawName, payload)) {
            return
        }

        val deviceName = rawName!!.trim()
        val deviceAddress = result.device?.address.orEmpty()

        val packet = BlePacketDecoder.decode(
            payload = payload,
            deviceName = deviceName,
            deviceAddress = deviceAddress,
            rssi = result.rssi,
            timestampMs = System.currentTimeMillis(),
        ) ?: return

        onPacket(packet)
    }

    private fun mapScanError(errorCode: Int): String = when (errorCode) {
        ScanCallback.SCAN_FAILED_ALREADY_STARTED ->
            "Quá trình quét BLE đã được khởi chạy trước đó."
        ScanCallback.SCAN_FAILED_APPLICATION_REGISTRATION_FAILED ->
            "Không thể đăng ký ứng dụng với hệ thống BLE."
        ScanCallback.SCAN_FAILED_INTERNAL_ERROR ->
            "Lỗi nội bộ từ bộ quét BLE."
        ScanCallback.SCAN_FAILED_FEATURE_UNSUPPORTED ->
            "Thiết bị không hỗ trợ chế độ quét BLE yêu cầu."
        else ->
            "Quét BLE thất bại (mã lỗi $errorCode)."
    }
}
