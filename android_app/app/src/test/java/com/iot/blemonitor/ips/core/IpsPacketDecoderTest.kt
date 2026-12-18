package com.iot.blemonitor.ips.core

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class IpsPacketDecoderTest {

    private fun hex(s: String): ByteArray =
        s.trim().split(Regex("\\s+")).map { it.toInt(16).toByte() }.toByteArray()

    /** Gói mẫu lấy từ firmware thật (README_CAU2.md, mục 5), bỏ 7 byte đầu (flags + header + company). */
    private val samplePayload = hex(
        "02 02 2A 9A 00 C5 58 02 00 00 B2 0A FF FF FF 4A 0C C3 7F B6 7F 14"
    )

    @Test
    fun decodesFirmwareSamplePacket() {
        val p = IpsPacketDecoder.decode(samplePayload)
        assertNotNull(p)
        p!!
        assertEquals(2, p.nodeId)
        assertEquals(42, p.seq)
        assertEquals(0x9A, p.status)
        assertEquals(0, p.txPowerDbm)
        assertEquals(-59, p.ref1mDbm)
        assertEquals(6.0, p.xM, 1e-9)
        assertEquals(0.0, p.yM, 1e-9)
        assertEquals(27.38, p.tcTempC!!, 1e-9)
        assertNull(p.heartRateBpm)
        assertNull(p.spo2Percent)
        assertEquals(31.46, p.chipTempC!!, 1e-9)
        assertEquals(listOf(-61, null, -74, null), p.peerRssiDbm)
        assertEquals(-61, p.peerRssiFrom(1))
        assertEquals(200, p.advIntervalMs)
        assertTrue(p.tcOk)
        assertTrue(p.chipOk)
        assertTrue(p.ppgError)
        assertTrue(p.filterOn)
        assertFalse(p.ppgOk)
    }

    @Test
    fun rejectsWrongVersionLengthOrNode() {
        val wrongVer = samplePayload.copyOf().also { it[0] = 0x01 }
        assertNull(IpsPacketDecoder.decode(wrongVer))
        assertNull(IpsPacketDecoder.decode(samplePayload.copyOf(21)))
        assertNull(IpsPacketDecoder.decode(samplePayload.copyOf(23)))
        val badNode = samplePayload.copyOf().also { it[1] = 5 }
        assertNull(IpsPacketDecoder.decode(badNode))
        val zeroNode = samplePayload.copyOf().also { it[1] = 0 }
        assertNull(IpsPacketDecoder.decode(zeroNode))
        assertFalse(IpsPacketDecoder.isIpsPayload(ByteArray(8)))
    }

    @Test
    fun decodesNegativeTemperatureAndAllSensors() {
        val bytes = IpsPacketDecoder.encode(
            nodeId = 1, seq = 255, status = 0x81, txPowerDbm = -4, ref1mDbm = -62,
            xCm = 0, yCm = 450, tcTempC = -5.25, heartRateBpm = 96, spo2Percent = 95.0,
            chipTempC = -12.5, peerRssiDbm = listOf(-50, -70, -80, null), advIntervalMs = 300,
        )
        val p = IpsPacketDecoder.decode(bytes)!!
        assertEquals(1, p.nodeId)
        assertEquals(255, p.seq)
        assertEquals(-4, p.txPowerDbm)
        assertEquals(-62, p.ref1mDbm)
        assertEquals(4.5, p.yM, 1e-9)
        assertEquals(-5.25, p.tcTempC!!, 1e-9)
        assertEquals(96, p.heartRateBpm)
        assertEquals(95.0, p.spo2Percent!!, 1e-9)
        assertEquals(-12.5, p.chipTempC!!, 1e-9)
        // Trạm không ghi PEER cho chính nó
        assertEquals(listOf(null, -70, -80, null), p.peerRssiDbm)
        assertEquals(300, p.advIntervalMs)
    }

    @Test
    fun encodeMatchesFirmwareSample() {
        val bytes = IpsPacketDecoder.encode(
            nodeId = 2, seq = 0x2A, status = 0x9A, txPowerDbm = 0, ref1mDbm = -59,
            xCm = 600, yCm = 0, tcTempC = 27.38, chipTempC = 31.46,
            peerRssiDbm = listOf(-61, null, -74, null), advIntervalMs = 200,
        )
        assertEquals(samplePayload.toList(), bytes.toList())
    }
}
