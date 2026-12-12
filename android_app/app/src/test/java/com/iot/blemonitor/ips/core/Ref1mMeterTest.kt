package com.iot.blemonitor.ips.core

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class Ref1mMeterTest {

    @Test
    fun averagesOnlySelectedNodeWithinDuration() {
        val m = Ref1mMeter(nodeId = 2, durationMs = 10_000)
        assertNull(m.result())
        m.start(0)
        for (i in 0 until 50) {
            m.add(2, if (i % 2 == 0) -56 else -58, i * 200L)
            m.add(1, -90, i * 200L) // trạm khác: bỏ qua
        }
        m.add(2, -100, 10_500) // quá thời gian đo: bỏ qua
        val r = m.result()!!
        assertEquals(50, r.samples)
        assertEquals(-57.0, r.meanDbm, 1e-9)
        assertEquals(1.0, r.stdDb, 1e-9)
        assertEquals(-57, r.roundedDbm)
        assertTrue(r.reliable)
        assertTrue(m.isDone(10_000))
        assertEquals(0.5, m.progress(5_000), 1e-9)
    }

    @Test
    fun noisyMeasurementIsNotReliable() {
        val m = Ref1mMeter(1)
        m.start(0)
        repeat(20) { i -> m.add(1, if (i % 2 == 0) -50 else -62, i * 100L) }
        assertFalse(m.result()!!.reliable) // σ = 6 dB > 4 dB
    }
}
