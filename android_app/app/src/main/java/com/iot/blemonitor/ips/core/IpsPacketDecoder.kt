package com.iot.blemonitor.ips.core

import kotlin.math.roundToInt

/**
 * Giải mã payload Manufacturer Data (company 0x02FF) của trạm neo Câu 2.
 * Payload đúng 22 byte, byte 0 = 0x02. Số nhiều byte là little-endian.
 */
object IpsPacketDecoder {
    const val COMPANY_ID: Int = 0x02FF
    const val VERSION: Int = 0x02
    const val PAYLOAD_SIZE: Int = 22
    const val MAX_NODES: Int = 4

    private const val NO_I16 = 0x7FFF
    private const val NO_U8 = 0xFF
    private const val NO_U16 = 0xFFFF
    private const val NO_RSSI = 0x7F

    /** true nếu payload có dạng gói Câu 2 (dùng để bộ giải mã Câu 1 bỏ qua). */
    fun isIpsPayload(payload: ByteArray): Boolean =
        payload.size == PAYLOAD_SIZE && (payload[0].toInt() and 0xFF) == VERSION

    fun decode(payload: ByteArray): IpsPacket? {
        if (!isIpsPayload(payload)) return null
        val node = u8(payload, 1)
        if (node !in 1..MAX_NODES) return null

        val status = u8(payload, 3)
        val tcRaw = u16(payload, 10)
        val hrRaw = u8(payload, 12)
        val spo2Raw = u16(payload, 13)
        val chipRaw = u16(payload, 15)

        return IpsPacket(
            nodeId = node,
            seq = u8(payload, 2),
            status = status,
            txPowerDbm = payload[4].toInt(),
            ref1mDbm = payload[5].toInt(),
            xM = u16(payload, 6) / 100.0,
            yM = u16(payload, 8) / 100.0,
            tcTempC = if (tcRaw == NO_I16) null else tcRaw.toShort() / 100.0,
            heartRateBpm = if (hrRaw == NO_U8) null else hrRaw,
            spo2Percent = if (spo2Raw == NO_U16) null else spo2Raw / 10.0,
            chipTempC = if (chipRaw == NO_I16) null else chipRaw.toShort() / 100.0,
            peerRssiDbm = (0 until MAX_NODES).map { i ->
                val raw = u8(payload, 17 + i)
                if (raw == NO_RSSI) null else payload[17 + i].toInt()
            },
            advIntervalMs = u8(payload, 21) * 10,
        )
    }

    /** Tạo payload 22 byte giống firmware (dùng cho test và chế độ mô phỏng). */
    fun encode(
        nodeId: Int,
        seq: Int = 0,
        status: Int = 0,
        txPowerDbm: Int = 0,
        ref1mDbm: Int = -59,
        xCm: Int = 0,
        yCm: Int = 0,
        tcTempC: Double? = null,
        heartRateBpm: Int? = null,
        spo2Percent: Double? = null,
        chipTempC: Double? = null,
        peerRssiDbm: List<Int?> = List(MAX_NODES) { null },
        advIntervalMs: Int = 200,
    ): ByteArray {
        val out = ByteArray(PAYLOAD_SIZE)
        out[0] = VERSION.toByte()
        out[1] = nodeId.toByte()
        out[2] = (seq and 0xFF).toByte()
        out[3] = (status and 0xFF).toByte()
        out[4] = txPowerDbm.toByte()
        out[5] = ref1mDbm.toByte()
        putU16(out, 6, xCm.coerceIn(0, 0xFFFF))
        putU16(out, 8, yCm.coerceIn(0, 0xFFFF))
        putU16(out, 10, tcTempC?.let { centi(it) } ?: NO_I16)
        out[12] = (heartRateBpm?.takeIf { it in 0 until NO_U8 } ?: NO_U8).toByte()
        putU16(out, 13, spo2Percent?.let { (it * 10).roundToInt().coerceIn(0, NO_U16 - 1) } ?: NO_U16)
        putU16(out, 15, chipTempC?.let { centi(it) } ?: NO_I16)
        for (i in 0 until MAX_NODES) {
            val r = peerRssiDbm.getOrNull(i)
            out[17 + i] = if (r == null || i + 1 == nodeId) NO_RSSI.toByte() else r.coerceIn(-128, 126).toByte()
        }
        out[21] = (advIntervalMs / 10).coerceIn(0, 255).toByte()
        return out
    }

    private fun centi(v: Double): Int =
        ((v * 100).roundToInt().coerceIn(Short.MIN_VALUE.toInt(), NO_I16 - 1)) and 0xFFFF

    private fun u8(b: ByteArray, i: Int): Int = b[i].toInt() and 0xFF

    private fun u16(b: ByteArray, i: Int): Int = u8(b, i) or (u8(b, i + 1) shl 8)

    private fun putU16(b: ByteArray, i: Int, v: Int) {
        b[i] = (v and 0xFF).toByte()
        b[i + 1] = ((v shr 8) and 0xFF).toByte()
    }
}
