package com.iot.blemonitor

import kotlin.math.round
import kotlin.math.roundToLong

data class StabilitySnapshot(
    val totalPackets: Int,
    val uniqueSamples: Int,
    val missedSeqCount: Int,
    val avgAdvIntervalMs: Long?,
    val avgSampleIntervalMs: Long?,
    val stabilityPercent: Double?,
)

class StabilityTracker(
    private val windowSize: Int = 10,
) {
    private var totalPackets: Int = 0
    private var uniqueSamples: Int = 0
    private var missedSeqCount: Int = 0
    private var lastPacketTsMs: Long? = null
    private var lastSampleTsMs: Long? = null
    private var lastSeq: Int? = null

    private val advIntervals = ArrayDeque<Long>()
    private val sampleIntervals = ArrayDeque<Long>()

    @Synchronized
    fun record(packet: BleSensorPacket): StabilitySnapshot {
        totalPackets += 1

        val prevPacketTs = lastPacketTsMs
        if (prevPacketTs != null) {
            val advDt = packet.timestampMs - prevPacketTs
            if (advDt >= 0L) {
                addToWindow(advIntervals, advDt)
            }
        }
        lastPacketTsMs = packet.timestampMs

        val currentSeq = packet.seq and 0xFF
        val prevSeq = lastSeq
        if (prevSeq == null) {
            uniqueSamples += 1
            lastSeq = currentSeq
            lastSampleTsMs = packet.timestampMs
        } else {
            val diff = (currentSeq - prevSeq) and 0xFF
            when {
                diff == 0 -> {
                    // Duplicate advertising packet for the same sample.
                }
                diff in 1..MAX_EXPECTED_SEQ_STEP -> {
                    uniqueSamples += 1
                    missedSeqCount += (diff - 1)
                    val prevSampleTs = lastSampleTsMs
                    if (prevSampleTs != null) {
                        val sampleDt = packet.timestampMs - prevSampleTs
                        if (sampleDt >= 0L) {
                            addToWindow(sampleIntervals, sampleDt)
                        }
                    }
                    lastSeq = currentSeq
                    lastSampleTsMs = packet.timestampMs
                }
                else -> {
                    // Large jump (e.g. device reboot or long disconnect); resync baseline.
                    uniqueSamples += 1
                    lastSeq = currentSeq
                    lastSampleTsMs = packet.timestampMs
                }
            }
        }

        return snapshot()
    }

    @Synchronized
    fun reset() {
        totalPackets = 0
        uniqueSamples = 0
        missedSeqCount = 0
        lastPacketTsMs = null
        lastSampleTsMs = null
        lastSeq = null
        advIntervals.clear()
        sampleIntervals.clear()
    }

    @Synchronized
    fun snapshot(): StabilitySnapshot {
        val avgAdv = if (advIntervals.isEmpty()) null else advIntervals.average().roundToLong()
        val avgSample = if (sampleIntervals.isEmpty()) null else sampleIntervals.average().roundToLong()
        val totalExpected = uniqueSamples + missedSeqCount
        val stability = if (totalExpected <= 0) {
            null
        } else {
            round((uniqueSamples * 100.0 / totalExpected) * 10.0) / 10.0
        }

        return StabilitySnapshot(
            totalPackets = totalPackets,
            uniqueSamples = uniqueSamples,
            missedSeqCount = missedSeqCount,
            avgAdvIntervalMs = avgAdv,
            avgSampleIntervalMs = avgSample,
            stabilityPercent = stability,
        )
    }

    private fun addToWindow(queue: ArrayDeque<Long>, value: Long) {
        if (windowSize <= 0) return
        if (queue.size >= windowSize) {
            queue.removeFirst()
        }
        queue.addLast(value)
    }

    companion object {
        private const val MAX_EXPECTED_SEQ_STEP: Int = 20
    }
}
