package com.iot.blemonitor.ips.core

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class IpsEngineTest {

    /** Chạy engine với dữ liệu giả lập: 5 gói/s mỗi trạm, tick mỗi 500 ms. */
    private fun simulate(
        engine: IpsEngine,
        sim: SyntheticRssi,
        x: Double,
        y: Double,
        fromMs: Long,
        durationMs: Long,
        nodes: Set<Int> = setOf(1, 2, 3),
    ): IpsSnapshot {
        var last: IpsSnapshot? = null
        var t = fromMs
        while (t < fromMs + durationMs) {
            for (p in sim.generate(x, y)) {
                if (p.nodeId in nodes) {
                    engine.onPacket(IpsPacketDecoder.decode(p.payload)!!, p.rssiDbm, t, "IPS-N${p.nodeId}")
                }
            }
            t += 200
            if ((t - fromMs) % 600 == 0L) last = engine.tick(t)
        }
        return last ?: engine.tick(t)
    }

    @Test
    fun locatesUserInEachRoomCentre() {
        val centres = mapOf(1 to (1.5 to 1.5), 2 to (4.5 to 1.5), 3 to (1.5 to 4.5), 4 to (4.5 to 4.5))
        for ((room, xy) in centres) {
            val engine = IpsEngine()
            val sim = SyntheticRssi(n = 2.2, sigmaDb = 2.0, seed = room.toLong())
            val s = simulate(engine, sim, xy.first, xy.second, 0, 8000)
            assertEquals(Confidence.HIGH, s.confidence)
            assertEquals(3, s.activeCount)
            assertEquals("Tâm phòng $room", room, s.position?.roomId)
            assertEquals(NSource.AUTO, s.nSource)
            assertEquals(2.2, s.nUsed, 0.2)
        }
    }

    @Test
    fun degradesWhenAnchorsDisappear() {
        val engine = IpsEngine()
        val sim = SyntheticRssi(sigmaDb = 1.0)
        var s = simulate(engine, sim, 1.5, 1.5, 0, 4000)
        assertEquals(Confidence.HIGH, s.confidence)

        // Rút nguồn N3: sau > 3 s chỉ còn 2 trạm
        s = simulate(engine, sim, 1.5, 1.5, 4000, 4000, nodes = setOf(1, 2))
        assertEquals(2, s.activeCount)
        assertEquals(Confidence.LOW, s.confidence)
        val n3 = s.anchors.first { it.nodeId == 3 }
        assertTrue(!n3.active && n3.distanceM == null)

        // Chỉ còn N1 → chế độ gần trạm, lấy phòng của trạm 1
        s = simulate(engine, sim, 1.5, 1.5, 8000, 4000, nodes = setOf(1))
        assertEquals(Confidence.NEAR_ANCHOR, s.confidence)
        assertEquals(Cell(0, 0), s.position?.cell)

        // Mất hết trạm
        s = engine.tick(20_000)
        assertEquals(Confidence.NONE, s.confidence)
        assertNull(s.position)
        assertEquals(0, s.activeCount)

        // Cắm lại → tự phục hồi
        s = simulate(engine, sim, 1.5, 1.5, 21_000, 4000)
        assertEquals(Confidence.HIGH, s.confidence)
    }

    @Test
    fun manualNAndOverridesAreApplied() {
        val map = HouseMap.default().copy(
            anchorOverrides = mapOf(2 to AnchorOverride(ref1mDbm = -50, xM = 5.5)),
        )
        val engine = IpsEngine(IpsConfig(nMode = NMode.MANUAL, manualN = 3.0), map)
        val s = simulate(engine, SyntheticRssi(sigmaDb = 0.0), 3.0, 3.0, 0, 3000)
        assertEquals(NSource.MANUAL, s.nSource)
        assertEquals(3.0, s.nUsed, 1e-9)
        val n2 = s.anchors.first { it.nodeId == 2 }
        assertEquals(-50, n2.ref1mDbm)
        assertEquals(5.5, n2.xM, 1e-9)
        assertEquals("Phòng 2", n2.roomName)
    }

    @Test
    fun walkingAcrossRoomsChangesRoomAfterConfirmation() {
        val engine = IpsEngine()
        val sim = SyntheticRssi(sigmaDb = 0.5, seed = 3)
        var s = simulate(engine, sim, 1.5, 1.5, 0, 5000)
        assertEquals(1, s.position?.roomId)
        s = simulate(engine, sim, 4.5, 1.5, 5000, 8000)
        assertEquals(2, s.position?.roomId)
        assertNotNull(s.position?.roomName)
    }

    @Test
    fun noPacketsMeansNoPosition() {
        val s = IpsEngine().tick(1000)
        assertEquals(Confidence.NONE, s.confidence)
        assertEquals(NSource.DEFAULT, s.nSource)
        assertTrue(s.anchors.isEmpty())
    }
}
