package com.iot.blemonitor.ips.core

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import kotlin.math.roundToInt
import kotlin.math.sqrt

class PathLossModelTest {

    @Test
    fun distanceAtReferenceIsOneMetre() {
        assertEquals(1.0, PathLossModel.distanceM(-59.0, -59.0, 2.5), 1e-9)
        // 10·n·log10(d) = 25 dB với n = 2.5 → d = 10 m
        assertEquals(10.0, PathLossModel.distanceM(-84.0, -59.0, 2.5), 1e-9)
    }

    @Test
    fun distanceIsClamped() {
        assertEquals(0.3, PathLossModel.distanceM(-20.0, -59.0, 2.0), 1e-9)
        assertEquals(15.0, PathLossModel.distanceM(-120.0, -59.0, 2.0), 1e-9)
    }

    @Test
    fun rssiAtIsInverseOfDistance() {
        val r = PathLossModel.rssiAt(3.7, -60.0, 2.3)
        assertEquals(3.7, PathLossModel.distanceM(r, -60.0, 2.3), 1e-9)
    }

    @Test
    fun estimatesNFromPeersOfSyntheticAnchors() {
        val trueN = 2.2
        val anchors = SyntheticRssi.DEFAULT_ANCHORS
        val packets = anchors.map { a ->
            val peers = (1..4).map { id ->
                val o = anchors.firstOrNull { it.nodeId == id }
                if (o == null || o.nodeId == a.nodeId) {
                    null
                } else {
                    val d = sqrt(
                        ((a.xCm - o.xCm) / 100.0).let { it * it } + ((a.yCm - o.yCm) / 100.0).let { it * it }
                    )
                    PathLossModel.rssiAt(d, o.ref1mDbm.toDouble(), trueN).roundToInt()
                }
            }
            IpsPacketDecoder.decode(
                IpsPacketDecoder.encode(nodeId = a.nodeId, xCm = a.xCm, yCm = a.yCm, peerRssiDbm = peers)
            )!!
        }
        val pairs = PathLossModel.collectPairs(packets, { it.ref1mDbm }, { it.xM to it.yM })
        assertEquals(6, pairs.size) // 3 trạm × 2 trạm còn lại
        val n = PathLossModel.estimateN(pairs)!!
        assertEquals("Sai số n phải dưới 0,1", trueN, n, 0.1)
    }

    @Test
    fun ignoresShortPairsAndEmptyInput() {
        assertNull(PathLossModel.nFromPair(-59, -60, 0.5))
        assertNull(PathLossModel.estimateN(emptyList()))
        val clampedHigh = PathLossModel.estimateN(listOf(NPair(1, 2, 2.0, -100, 9.0)))
        assertEquals(4.0, clampedHigh!!, 1e-9)
    }
}
