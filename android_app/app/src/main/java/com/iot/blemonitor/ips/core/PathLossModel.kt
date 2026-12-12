package com.iot.blemonitor.ips.core

import kotlin.math.log10
import kotlin.math.pow
import kotlin.math.sqrt

/** Một cặp trạm dùng để ước lượng n: trạm [listener] nghe trạm [sender]. */
data class NPair(
    val listener: Int,
    val sender: Int,
    val distanceM: Double,
    val peerRssiDbm: Int,
    val n: Double,
)

/** Mô hình suy hao log-khoảng cách: RSSI(d) = REF1M − 10·n·log10(d). */
object PathLossModel {

    fun distanceM(rssiDbm: Double, ref1mDbm: Double, n: Double, minM: Double = 0.3, maxM: Double = 15.0): Double {
        val d = 10.0.pow((ref1mDbm - rssiDbm) / (10.0 * n))
        return d.coerceIn(minM, maxM)
    }

    fun rssiAt(distanceM: Double, ref1mDbm: Double, n: Double): Double =
        ref1mDbm - 10.0 * n * log10(distanceM.coerceAtLeast(0.01))

    /** n của một cặp; null nếu khoảng cách quá ngắn để tin cậy. */
    fun nFromPair(ref1mSenderDbm: Int, peerRssiDbm: Int, distanceM: Double, minDistanceM: Double = 1.0): Double? {
        if (distanceM < minDistanceM) return null
        return (ref1mSenderDbm - peerRssiDbm) / (10.0 * log10(distanceM))
    }

    /**
     * Tìm mọi cặp (listener, sender) có PEER hợp lệ trong các gói mới nhất.
     * [ref1mOf]/[positionOf] cho phép áp dụng giá trị ghi đè trên điện thoại.
     */
    fun collectPairs(
        packets: Collection<IpsPacket>,
        ref1mOf: (IpsPacket) -> Int,
        positionOf: (IpsPacket) -> Pair<Double, Double>,
        minDistanceM: Double = 1.0,
    ): List<NPair> {
        val byId = packets.associateBy { it.nodeId }
        val out = mutableListOf<NPair>()
        for (listener in packets) {
            for (sender in packets) {
                if (sender.nodeId == listener.nodeId) continue
                val peer = listener.peerRssiFrom(sender.nodeId) ?: continue
                val (lx, ly) = positionOf(listener)
                val (sx, sy) = positionOf(byId.getValue(sender.nodeId))
                val d = sqrt((lx - sx) * (lx - sx) + (ly - sy) * (ly - sy))
                val n = nFromPair(ref1mOf(sender), peer, d, minDistanceM) ?: continue
                out += NPair(listener.nodeId, sender.nodeId, d, peer, n)
            }
        }
        return out.sortedWith(compareBy({ it.listener }, { it.sender }))
    }

    /** Trung vị n của các cặp, kẹp trong [nMin, nMax]; null khi không có cặp nào. */
    fun estimateN(pairs: List<NPair>, nMin: Double = 1.6, nMax: Double = 4.0): Double? {
        if (pairs.isEmpty()) return null
        val s = pairs.map { it.n }.sorted()
        val m = if (s.size % 2 == 1) s[s.size / 2] else (s[s.size / 2 - 1] + s[s.size / 2]) / 2
        return m.coerceIn(nMin, nMax)
    }
}
