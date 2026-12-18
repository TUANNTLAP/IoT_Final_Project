package com.iot.blemonitor

import com.iot.blemonitor.ips.core.IpsPacketDecoder
import java.util.Locale
import kotlin.math.roundToInt

enum class Level {
    OK,
    INFO,
    WARN,
    ERROR,
}

data class StatusFlag(
    val code: String,
    val label: String,
    val level: Level,
)

data class BleSensorPacket(
    val timestampMs: Long,
    val deviceName: String,
    val deviceAddress: String,
    val deviceId: Int,
    val seq: Int,
    val status: Int,
    val statusFlags: List<StatusFlag>,
    val tcTempC: Double?,
    val heartRateBpm: Int?,
    val spo2Percent: Double?,
    val rssi: Int,
    val rawHex: String,
)

object BlePacketDecoder {
    const val COMPANY_ID: Int = 0x02FF
    const val TARGET_DEVICE_NAME: String = "IOT-N01"
    const val TARGET_DEVICE_ID: Int = 0x01
    const val PAYLOAD_SIZE: Int = 8

    const val STATUS_PPG_OK: Int = 0x01
    const val STATUS_TC_OK: Int = 0x02
    const val STATUS_NO_FINGER: Int = 0x04
    const val STATUS_FILTER_ON: Int = 0x08
    const val STATUS_PPG_ERROR: Int = 0x10
    const val STATUS_TC_ERROR: Int = 0x20
    const val STATUS_TC_OPEN: Int = 0x40

    private const val TC_NO_DATA: Int = 0x7FFF
    private const val HR_NO_DATA: Int = 0xFF
    private const val SPO2_NO_DATA: Int = 0xFFFF
    private const val COMPANY_ID_HEX_PREFIX: String = "FF 02 "

    fun isTargetDevice(deviceName: String?, payload: ByteArray): Boolean {
        if (deviceName?.trim() != TARGET_DEVICE_NAME) {
            return false
        }
        if (payload.size != PAYLOAD_SIZE) {
            return false
        }
        val deviceId = payload[0].toInt() and 0xFF
        return deviceId == TARGET_DEVICE_ID
    }

    fun decode(
        payload: ByteArray,
        deviceName: String = TARGET_DEVICE_NAME,
        deviceAddress: String = "",
        rssi: Int = 0,
        timestampMs: Long = System.currentTimeMillis(),
    ): BleSensorPacket? {
        if (payload.size < PAYLOAD_SIZE) {
            return null
        }
        // Gói trạm neo Câu 2 (22 byte, byte 0 = 0x02) dùng chung company 0x02FF:
        // không được đọc nhầm thành gói Câu 1.
        if (IpsPacketDecoder.isIpsPayload(payload)) {
            return null
        }

        val deviceId = payload[0].toInt() and 0xFF
        val seq = payload[1].toInt() and 0xFF
        val status = payload[2].toInt() and 0xFF

        val tcRaw = (((payload[4].toInt() and 0xFF) shl 8) or (payload[3].toInt() and 0xFF))
            .toShort()
            .toInt()
        val tcTempC = if (tcRaw == TC_NO_DATA) null else tcRaw / 100.0

        val hrRaw = payload[5].toInt() and 0xFF
        val heartRateBpm = if (hrRaw == HR_NO_DATA) null else hrRaw

        val spo2Raw = ((payload[7].toInt() and 0xFF) shl 8) or (payload[6].toInt() and 0xFF)
        val spo2Percent = if (spo2Raw == SPO2_NO_DATA) null else spo2Raw / 10.0

        val payloadHex = (0 until PAYLOAD_SIZE).joinToString(" ") { idx ->
            String.format(Locale.US, "%02X", payload[idx].toInt() and 0xFF)
        }

        return BleSensorPacket(
            timestampMs = timestampMs,
            deviceName = deviceName.ifBlank { TARGET_DEVICE_NAME },
            deviceAddress = deviceAddress,
            deviceId = deviceId,
            seq = seq,
            status = status,
            statusFlags = decodeStatusFlags(status),
            tcTempC = tcTempC,
            heartRateBpm = heartRateBpm,
            spo2Percent = spo2Percent,
            rssi = rssi,
            rawHex = COMPANY_ID_HEX_PREFIX + payloadHex,
        )
    }

    fun encode(
        deviceId: Int = 1,
        seq: Int = 0,
        status: Int = 0,
        tcTempC: Double? = null,
        heartRateBpm: Int? = null,
        spo2Percent: Double? = null,
    ): ByteArray {
        val tcRaw = if (tcTempC == null) {
            TC_NO_DATA
        } else {
            (tcTempC * 100.0).roundToInt().coerceIn(Short.MIN_VALUE.toInt(), TC_NO_DATA - 1)
        }

        val hrRaw = if (heartRateBpm == null || heartRateBpm !in 0 until HR_NO_DATA) {
            HR_NO_DATA
        } else {
            heartRateBpm
        }

        val spo2Raw = if (spo2Percent == null) {
            SPO2_NO_DATA
        } else {
            (spo2Percent * 10.0).roundToInt().coerceIn(0, SPO2_NO_DATA - 1)
        }

        return byteArrayOf(
            (deviceId and 0xFF).toByte(),
            (seq and 0xFF).toByte(),
            (status and 0xFF).toByte(),
            (tcRaw and 0xFF).toByte(),
            ((tcRaw shr 8) and 0xFF).toByte(),
            (hrRaw and 0xFF).toByte(),
            (spo2Raw and 0xFF).toByte(),
            ((spo2Raw shr 8) and 0xFF).toByte(),
        )
    }

    fun decodeStatusFlags(status: Int): List<StatusFlag> {
        val flags = mutableListOf<StatusFlag>()
        if ((status and STATUS_PPG_OK) != 0) {
            flags += StatusFlag("PPG_OK", "PPG hợp lệ", Level.OK)
        }
        if ((status and STATUS_TC_OK) != 0) {
            flags += StatusFlag("TC_OK", "Nhiệt độ hợp lệ", Level.OK)
        }
        if ((status and STATUS_FILTER_ON) != 0) {
            flags += StatusFlag("FILTER_ON", "Đang lọc", Level.INFO)
        }
        if ((status and STATUS_NO_FINGER) != 0) {
            flags += StatusFlag("NO_FINGER", "Chưa đặt ngón tay", Level.WARN)
        }
        if ((status and STATUS_TC_OPEN) != 0) {
            flags += StatusFlag("TC_OPEN", "Hở mạch cặp nhiệt", Level.WARN)
        }
        if ((status and STATUS_PPG_ERROR) != 0) {
            flags += StatusFlag("PPG_ERROR", "Lỗi MAX30102", Level.ERROR)
        }
        if ((status and STATUS_TC_ERROR) != 0) {
            flags += StatusFlag("TC_ERROR", "Lỗi MAX6675", Level.ERROR)
        }
        return flags
    }
}
