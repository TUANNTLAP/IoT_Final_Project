package com.iot.blemonitor.ips.core

import kotlin.math.sqrt
import kotlin.random.Random

/** Trạm giả lập: tọa độ (cm) như đã nạp vào board. */
data class SimAnchor(val nodeId: Int, val xCm: Int, val yCm: Int, val ref1mDbm: Int = -59)

/** Một gói giả lập: payload 22 byte giống firmware + RSSI điện thoại "đo" được. */
data class SimPacket(val payload: ByteArray, val rssiDbm: Int, val nodeId: Int)

/**
 * Sinh dữ liệu giống 3 trạm thật theo mô hình suy hao + nhiễu Gauss σ (dB).
 * Dùng cho unit test và chế độ mô phỏng trong app (không cần board).
 */
class SyntheticRssi(
    val anchors: List<SimAnchor> = DEFAULT_ANCHORS,
    var n: Double = 2.2,
    var sigmaDb: Double = 4.0,
    seed: Long = 42L,
) {
    private val random = Random(seed)
    private var seq = 0

    /** Tạo 1 gói cho mỗi trạm khi người dùng ở (xM, yM). */
    fun generate(userXM: Double, userYM: Double, sensors: Boolean = true): List<SimPacket> {
        seq = (seq + 1) and 0xFF
        return anchors.map { a ->
            val ax = a.xCm / 100.0
            val ay = a.yCm / 100.0
            val d = dist(userXM, userYM, ax, ay)
            val rssi = noisy(PathLossModel.rssiAt(d, a.ref1mDbm.toDouble(), n))
            val peers = (1..IpsPacketDecoder.MAX_NODES).map { id ->
                val other = anchors.firstOrNull { it.nodeId == id }
                if (other == null || other.nodeId == a.nodeId) {
                    null
                } else {
                    val dd = dist(ax, ay, other.xCm / 100.0, other.yCm / 100.0)
                    PathLossModel.rssiAt(dd, other.ref1mDbm.toDouble(), n).toInt()
                }
            }
            val payload = when (a.nodeId) {
                1 -> IpsPacketDecoder.encode(
                    nodeId = 1, seq = seq, status = if (sensors) 0x81 or 0x20 or 0x08 else 0x84 or 0x20 or 0x08, ref1mDbm = a.ref1mDbm,
                    xCm = a.xCm, yCm = a.yCm,
                    heartRateBpm = if (sensors) 72 + random.nextInt(-3, 4) else null,
                    spo2Percent = if (sensors) 97.0 + random.nextInt(-5, 6) / 10.0 else null,
                    chipTempC = 31.0 + random.nextDouble(-0.3, 0.3), peerRssiDbm = peers,
                )
                2 -> IpsPacketDecoder.encode(
                    nodeId = 2, seq = seq, status = if (sensors) 0x82 or 0x10 or 0x08 else 0xC0 or 0x10 or 0x08, ref1mDbm = a.ref1mDbm,
                    xCm = a.xCm, yCm = a.yCm,
                    tcTempC = if (sensors) 27.4 + random.nextDouble(-0.2, 0.2) else null,
                    chipTempC = 30.5 + random.nextDouble(-0.3, 0.3), peerRssiDbm = peers,
                )
                else -> IpsPacketDecoder.encode(
                    nodeId = a.nodeId, seq = seq, status = 0x80 or 0x10 or 0x20 or 0x08,
                    ref1mDbm = a.ref1mDbm, xCm = a.xCm, yCm = a.yCm,
                    chipTempC = 30.8 + random.nextDouble(-0.3, 0.3), peerRssiDbm = peers,
                )
            }
            SimPacket(payload, rssi, a.nodeId)
        }
    }

    private fun noisy(v: Double): Int = (v + random.nextGaussian() * sigmaDb).toInt().coerceIn(-110, -20)

    private fun Random.nextGaussian(): Double {
        // Box–Muller
        val u1 = nextDouble().coerceAtLeast(1e-12)
        val u2 = nextDouble()
        return sqrt(-2.0 * kotlin.math.ln(u1)) * kotlin.math.cos(2.0 * Math.PI * u2)
    }

    companion object {
        val DEFAULT_ANCHORS = listOf(
            SimAnchor(1, 0, 0),
            SimAnchor(2, 600, 0),
            SimAnchor(3, 300, 600),
        )

        fun dist(x1: Double, y1: Double, x2: Double, y2: Double): Double {
            val dx = x1 - x2
            val dy = y1 - y2
            return sqrt(dx * dx + dy * dy)
        }
    }
}
