package com.iot.blemonitor

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class BlePacketDecoderTest {

    @Test
    fun decodeReadmeExamplePacket() {
        val payload = byteArrayOf(
            0x01,
            0x2A,
            0x0B,
            0x3B,
            0x0B,
            0x48,
            0xCF.toByte(),
            0x03,
        )

        val packet = BlePacketDecoder.decode(
            payload = payload,
            deviceName = "IOT-N01",
            deviceAddress = "AA:BB:CC:DD:EE:FF",
            rssi = -58,
            timestampMs = 1_000L,
        )

        assertNotNull(packet)
        packet!!
        assertEquals(1, packet.deviceId)
        assertEquals(42, packet.seq)
        assertEquals(0x0B, packet.status)
        assertEquals(28.75, packet.tcTempC!!, 0.001)
        assertEquals(72, packet.heartRateBpm)
        assertEquals(97.5, packet.spo2Percent!!, 0.001)
        assertEquals("FF 02 01 2A 0B 3B 0B 48 CF 03", packet.rawHex)
        assertEquals(-58, packet.rssi)
        assertEquals("IOT-N01", packet.deviceName)
        assertEquals("AA:BB:CC:DD:EE:FF", packet.deviceAddress)
        assertEquals(1_000L, packet.timestampMs)

        val codes = packet.statusFlags.map { it.code }
        assertEquals(listOf("PPG_OK", "TC_OK", "FILTER_ON"), codes)
    }

    @Test
    fun decodeSentinelNaValues() {
        val payload = byteArrayOf(
            0x01,
            0x05,
            0x44, // NO_FINGER | TC_OPEN
            0xFF.toByte(),
            0x7F, // 0x7FFF -> NA
            0xFF.toByte(), // 0xFF -> NA
            0xFF.toByte(),
            0xFF.toByte(), // 0xFFFF -> NA
        )

        val packet = BlePacketDecoder.decode(payload)
        assertNotNull(packet)
        packet!!
        assertNull(packet.tcTempC)
        assertNull(packet.heartRateBpm)
        assertNull(packet.spo2Percent)
        assertEquals("FF 02 01 05 44 FF 7F FF FF FF", packet.rawHex)
        assertEquals(listOf("NO_FINGER", "TC_OPEN"), packet.statusFlags.map { it.code })
        assertTrue(packet.statusFlags.all { it.level == Level.WARN })
    }

    @Test
    fun decodeNegativeTemperature() {
        // -5.25 C -> -525 -> 0xFDF3 -> little-endian F3 FD
        val payload = byteArrayOf(
            0x01,
            0x10,
            0x02,
            0xF3.toByte(),
            0xFD.toByte(),
            0xFF.toByte(),
            0xFF.toByte(),
            0xFF.toByte(),
        )

        val packet = BlePacketDecoder.decode(payload)
        assertNotNull(packet)
        assertEquals(-5.25, packet!!.tcTempC!!, 0.001)
    }

    @Test
    fun targetDeviceFilterRejectsOtherClassroomBoards() {
        val validPayload = BlePacketDecoder.encode(deviceId = 0x01, seq = 1)
        assertTrue(BlePacketDecoder.isTargetDevice("IOT-N01", validPayload))

        // Reject other groups' EFR32 kits sharing Company ID 0x02FF
        val envPayload = byteArrayOf(0x21, 0x05, 0x33, 0x00, 0x20, 0x08, 0x38, 0x03)
        assertFalse(BlePacketDecoder.isTargetDevice("EFR32_ENV", envPayload))

        val group3Payload = byteArrayOf(0x03, 0x35, 0x0C, 0xFC.toByte(), 0xFF.toByte(), 0xFF.toByte(), 0x27, 0x91.toByte())
        assertFalse(BlePacketDecoder.isTargetDevice("DOAN_N03", group3Payload))

        // Reject missing/blank name, wrong deviceId, or wrong payload length
        assertFalse(BlePacketDecoder.isTargetDevice(null, validPayload))
        assertFalse(BlePacketDecoder.isTargetDevice("", validPayload))
        assertFalse(BlePacketDecoder.isTargetDevice("IOT-N01", BlePacketDecoder.encode(deviceId = 0x03, seq = 1)))
        assertFalse(BlePacketDecoder.isTargetDevice("IOT-N01", validPayload.copyOf(7)))
        assertFalse(BlePacketDecoder.isTargetDevice("IOT-N01", validPayload + byteArrayOf(0x00)))
    }

    @Test
    fun decodeShortPayloadReturnsNull() {
        assertNull(BlePacketDecoder.decode(byteArrayOf()))
        assertNull(BlePacketDecoder.decode(byteArrayOf(0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07)))
    }

    @Test
    fun encodeDecodeRoundTrip() {
        val status = BlePacketDecoder.STATUS_PPG_OK or
            BlePacketDecoder.STATUS_TC_OK or
            BlePacketDecoder.STATUS_FILTER_ON

        val encoded = BlePacketDecoder.encode(
            deviceId = 1,
            seq = 42,
            status = status,
            tcTempC = 28.75,
            heartRateBpm = 72,
            spo2Percent = 97.5,
        )

        val decoded = BlePacketDecoder.decode(encoded)
        assertNotNull(decoded)
        decoded!!
        assertEquals(1, decoded.deviceId)
        assertEquals(42, decoded.seq)
        assertEquals(status, decoded.status)
        assertEquals(28.75, decoded.tcTempC!!, 0.001)
        assertEquals(72, decoded.heartRateBpm)
        assertEquals(97.5, decoded.spo2Percent!!, 0.001)
        assertEquals("FF 02 01 2A 0B 3B 0B 48 CF 03", decoded.rawHex)

        val naEncoded = BlePacketDecoder.encode(
            deviceId = 2,
            seq = 255,
            status = BlePacketDecoder.STATUS_PPG_ERROR or BlePacketDecoder.STATUS_TC_ERROR,
            tcTempC = null,
            heartRateBpm = null,
            spo2Percent = null,
        )
        val naDecoded = BlePacketDecoder.decode(naEncoded)
        assertNotNull(naDecoded)
        naDecoded!!
        assertEquals(2, naDecoded.deviceId)
        assertEquals(255, naDecoded.seq)
        assertNull(naDecoded.tcTempC)
        assertNull(naDecoded.heartRateBpm)
        assertNull(naDecoded.spo2Percent)
        assertEquals(listOf("PPG_ERROR", "TC_ERROR"), naDecoded.statusFlags.map { it.code })
    }

    @Test
    fun stabilityTrackerDuplicateIncrementMissedWrapAndReset() {
        val tracker = StabilityTracker(windowSize = 10)

        fun packetAt(seq: Int, tsMs: Long): BleSensorPacket =
            BlePacketDecoder.decode(
                payload = BlePacketDecoder.encode(seq = seq),
                timestampMs = tsMs,
            )!!

        // First packet: seq=254
        var snap = tracker.record(packetAt(254, 1_000L))
        assertEquals(1, snap.totalPackets)
        assertEquals(1, snap.uniqueSamples)
        assertEquals(0, snap.missedSeqCount)
        assertNull(snap.avgAdvIntervalMs)
        assertNull(snap.avgSampleIntervalMs)
        assertEquals(100.0, snap.stabilityPercent!!, 0.01)

        // Duplicate advertising packet: seq=254 after 200ms
        snap = tracker.record(packetAt(254, 1_200L))
        assertEquals(2, snap.totalPackets)
        assertEquals(1, snap.uniqueSamples)
        assertEquals(0, snap.missedSeqCount)
        assertEquals(200L, snap.avgAdvIntervalMs)
        assertNull(snap.avgSampleIntervalMs)
        assertEquals(100.0, snap.stabilityPercent!!, 0.01)

        // Normal increment: seq=255 after 1000ms from first sample
        snap = tracker.record(packetAt(255, 2_000L))
        assertEquals(3, snap.totalPackets)
        assertEquals(2, snap.uniqueSamples)
        assertEquals(0, snap.missedSeqCount)
        assertEquals(500L, snap.avgAdvIntervalMs) // (200 + 800) / 2
        assertEquals(1_000L, snap.avgSampleIntervalMs)
        assertEquals(100.0, snap.stabilityPercent!!, 0.01)

        // Wrap-around 255 -> 0 (diff = 1, no missed)
        snap = tracker.record(packetAt(0, 3_000L))
        assertEquals(4, snap.totalPackets)
        assertEquals(3, snap.uniqueSamples)
        assertEquals(0, snap.missedSeqCount)
        assertEquals(1_000L, snap.avgSampleIntervalMs)
        assertEquals(100.0, snap.stabilityPercent!!, 0.01)

        // Missed 1 sample: 0 -> 2 (diff = 2, missed += 1)
        snap = tracker.record(packetAt(2, 5_000L))
        assertEquals(5, snap.totalPackets)
        assertEquals(4, snap.uniqueSamples)
        assertEquals(1, snap.missedSeqCount)
        assertEquals(80.0, snap.stabilityPercent!!, 0.01) // 4 / (4 + 1) * 100

        // Reset clears all metrics
        tracker.reset()
        snap = tracker.snapshot()
        assertEquals(0, snap.totalPackets)
        assertEquals(0, snap.uniqueSamples)
        assertEquals(0, snap.missedSeqCount)
        assertNull(snap.avgAdvIntervalMs)
        assertNull(snap.avgSampleIntervalMs)
        assertNull(snap.stabilityPercent)
    }

    @Test
    fun ignoresCau2AnchorPacket() {
        // Gói trạm neo Câu 2 dùng chung company 0x02FF nhưng dài 22 byte, byte 0 = 0x02
        val cau2 = com.iot.blemonitor.ips.core.IpsPacketDecoder.encode(nodeId = 2, tcTempC = 27.38)
        assertNull(BlePacketDecoder.decode(payload = cau2))
    }
}
