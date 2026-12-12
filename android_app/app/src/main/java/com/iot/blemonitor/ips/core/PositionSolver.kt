package com.iot.blemonitor.ips.core

import kotlin.math.max
import kotlin.math.sqrt

/** Khoảng cách đo được tới một trạm có tọa độ đã biết (m). */
data class AnchorMeasurement(val nodeId: Int, val xM: Double, val yM: Double, val distanceM: Double)

data class SolverResult(val xM: Double, val yM: Double, val errorM: Double, val cost: Double)

/**
 * Ước lượng vị trí bằng tìm kiếm trên lưới:
 *   J(p) = Σ wᵢ (‖p − aᵢ‖ − dᵢ)²,  wᵢ = 1 / max(dᵢ, 0.5)²
 * Duyệt mọi điểm trong [0, widthM] × [0, heightM] với bước [stepM].
 * Bán kính sai số = căn trung bình bình phương phần dư tại điểm tốt nhất.
 */
object PositionSolver {

    fun solve(
        anchors: List<AnchorMeasurement>,
        widthM: Double,
        heightM: Double,
        stepM: Double = 0.1,
    ): SolverResult? {
        if (anchors.size < 2 || widthM <= 0 || heightM <= 0 || stepM <= 0) return null
        val w = DoubleArray(anchors.size) { i ->
            val d = max(anchors[i].distanceM, 0.5)
            1.0 / (d * d)
        }
        val nx = (widthM / stepM).toInt()
        val ny = (heightM / stepM).toInt()
        var bestCost = Double.MAX_VALUE
        var bestX = 0.0
        var bestY = 0.0
        for (ix in 0..nx) {
            val x = ix * stepM
            for (iy in 0..ny) {
                val y = iy * stepM
                var cost = 0.0
                for (i in anchors.indices) {
                    val a = anchors[i]
                    val dx = x - a.xM
                    val dy = y - a.yM
                    val res = sqrt(dx * dx + dy * dy) - a.distanceM
                    cost += w[i] * res * res
                }
                if (cost < bestCost) {
                    bestCost = cost
                    bestX = x
                    bestY = y
                }
            }
        }
        var sumSq = 0.0
        for (a in anchors) {
            val dx = bestX - a.xM
            val dy = bestY - a.yM
            val res = sqrt(dx * dx + dy * dy) - a.distanceM
            sumSq += res * res
        }
        val err = sqrt(sumSq / anchors.size)
        return SolverResult(bestX, bestY, err, bestCost)
    }
}
