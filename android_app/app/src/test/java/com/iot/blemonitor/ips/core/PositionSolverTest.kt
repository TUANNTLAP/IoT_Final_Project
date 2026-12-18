package com.iot.blemonitor.ips.core

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.util.Locale
import kotlin.random.Random

class PositionSolverTest {

    private val anchors = SyntheticRssi.DEFAULT_ANCHORS
    private val map = HouseMap.default()

    private fun measure(x: Double, y: Double, n: Double, sigma: Double, rnd: Random): List<AnchorMeasurement> =
        anchors.map { a ->
            val ax = a.xCm / 100.0
            val ay = a.yCm / 100.0
            val trueD = SyntheticRssi.dist(x, y, ax, ay)
            val rssi = PathLossModel.rssiAt(trueD, a.ref1mDbm.toDouble(), n) + gaussian(rnd) * sigma
            AnchorMeasurement(a.nodeId, ax, ay, PathLossModel.distanceM(rssi, a.ref1mDbm.toDouble(), n))
        }

    private fun gaussian(rnd: Random): Double {
        val u1 = rnd.nextDouble().coerceAtLeast(1e-12)
        val u2 = rnd.nextDouble()
        return kotlin.math.sqrt(-2 * kotlin.math.ln(u1)) * kotlin.math.cos(2 * Math.PI * u2)
    }

    @Test
    fun exactDistancesGiveExactPosition() {
        val m = measure(2.4, 4.9, 2.2, 0.0, Random(0))
        val r = PositionSolver.solve(m, map.widthM, map.heightM, 0.1)!!
        assertEquals(2.4, r.xM, 0.051)
        assertEquals(4.9, r.yM, 0.051)
        assertTrue(r.errorM < 0.1)
    }

    @Test
    fun needsAtLeastTwoAnchors() {
        assertNull(PositionSolver.solve(listOf(AnchorMeasurement(1, 0.0, 0.0, 1.0)), 6.0, 6.0))
    }

    @Test
    fun medianErrorBelowOneMetreWithTwoDbNoise() {
        val stats = runTrials(sigma = 2.0, trials = 200, seed = 7)
        assertTrue("Sai số trung vị ${stats.first} m phải dưới 1 m", stats.first < 1.0)
    }

    @Test
    fun runsFastEnough() {
        val m = measure(3.0, 3.0, 2.2, 0.0, Random(0))
        repeat(20) { PositionSolver.solve(m, map.widthM, map.heightM, 0.1) } // làm nóng JIT
        val t0 = System.nanoTime()
        repeat(100) { PositionSolver.solve(m, map.widthM, map.heightM, 0.1) }
        val msEach = (System.nanoTime() - t0) / 1e6 / 100
        assertTrue("Mỗi lần giải mất $msEach ms, yêu cầu dưới 5 ms", msEach < 5.0)
    }

    /**
     * Bảng kết quả bắt buộc cho báo cáo (mục 9 kế hoạch):
     * σ = 0, 2, 4, 6 dB, mỗi mức 200 vị trí ngẫu nhiên.
     */
    @Test
    fun printAccuracyTable() {
        println("σ (dB) | sai số trung vị (m) | tỉ lệ đúng phòng")
        for (sigma in listOf(0.0, 2.0, 4.0, 6.0)) {
            val (median, roomRate) = runTrials(sigma, 200, seed = 11)
            println(String.format(Locale.US, "%6.0f | %19.2f | %15.0f%%", sigma, median, roomRate * 100))
        }
    }

    /** Trả về (sai số trung vị, tỉ lệ đúng phòng). */
    private fun runTrials(sigma: Double, trials: Int, seed: Long): Pair<Double, Double> {
        val rnd = Random(seed)
        val errors = mutableListOf<Double>()
        var roomOk = 0
        repeat(trials) {
            val x = rnd.nextDouble(0.2, map.widthM - 0.2)
            val y = rnd.nextDouble(0.2, map.heightM - 0.2)
            val r = PositionSolver.solve(measure(x, y, 2.2, sigma, rnd), map.widthM, map.heightM, 0.1)!!
            errors += SyntheticRssi.dist(x, y, r.xM, r.yM)
            if (map.roomAt(x, y)?.id == map.roomAt(r.xM, r.yM)?.id) roomOk++
        }
        errors.sort()
        return errors[errors.size / 2] to roomOk.toDouble() / trials
    }
}
