package com.iot.blemonitor.ips.core

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import kotlin.math.abs
import kotlin.random.Random

class RssiFilterTest {

    @Test
    fun smoothsNoiseAndRejectsSpike() {
        val f = RssiFilter()
        val rnd = Random(1)
        var t = 0L
        repeat(30) {
            f.add(-60 + rnd.nextInt(-4, 5), t)
            t += 100
        }
        val accepted = f.add(-90, t) // gai nhiễu
        t += 100
        repeat(5) {
            f.add(-60 + rnd.nextInt(-4, 5), t)
            t += 100
        }
        assertFalse("Gai -90 dBm phải bị loại", accepted)
        assertEquals(1, f.rejectedCount)
        assertTrue("Đầu ra lệch dưới 2 dB, thực tế ${f.value}", abs(f.value!! + 60) < 2.0)
    }

    @Test
    fun followsRealStepChange() {
        val f = RssiFilter()
        var t = 0L
        repeat(20) { f.add(-60, t); t += 100 }
        // RSSI đổi thật sang -75 (người dùng đi xa): sau ~2 s bộ lọc phải theo kịp
        repeat(30) { f.add(-75, t); t += 100 }
        assertTrue("Phải theo được bước nhảy thật, thực tế ${f.value}", abs(f.value!! + 75) < 2.0)
    }

    @Test
    fun resetsAfterGap() {
        val f = RssiFilter(resetAfterMs = 3000)
        assertNull(f.value)
        f.add(-50, 0)
        f.add(-50, 100)
        f.add(-80, 10_000) // sau 10 s không có gói: khởi động lại, không bị coi là ngoại lai
        assertEquals(-80.0, f.value!!, 1e-9)
    }

    @Test
    fun medianOfEvenAndOddLists() {
        assertEquals(2.0, RssiFilter.median(listOf(3, 1, 2)), 1e-9)
        assertEquals(2.5, RssiFilter.median(listOf(4, 1, 2, 3)), 1e-9)
    }
}
