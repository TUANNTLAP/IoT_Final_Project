package com.iot.blemonitor.ips.core

import kotlin.math.roundToInt
import kotlin.math.sqrt

data class Ref1mResult(val meanDbm: Double, val stdDb: Double, val samples: Int) {
    val roundedDbm: Int get() = meanDbm.roundToInt()

    /** Đo lại nếu độ lệch chuẩn quá 4 dB hoặc quá ít mẫu (mục 9 kế hoạch). */
    val reliable: Boolean get() = samples >= 10 && stdDb <= 4.0
}

/** Gom RSSI của một trạm trong [durationMs] để tính RSSI tham chiếu tại 1 m. */
class Ref1mMeter(val nodeId: Int, private val durationMs: Long = 10_000) {
    private val values = mutableListOf<Int>()
    private var startMs: Long? = null

    fun start(nowMs: Long) {
        values.clear()
        startMs = nowMs
    }

    val running: Boolean get() = startMs != null

    fun progress(nowMs: Long): Double {
        val s = startMs ?: return 0.0
        return ((nowMs - s).toDouble() / durationMs).coerceIn(0.0, 1.0)
    }

    fun isDone(nowMs: Long): Boolean {
        val s = startMs ?: return false
        return nowMs - s >= durationMs
    }

    fun add(nodeId: Int, rssiDbm: Int, nowMs: Long) {
        val s = startMs ?: return
        if (nodeId != this.nodeId || nowMs - s > durationMs) return
        values += rssiDbm
    }

    fun result(): Ref1mResult? {
        if (values.isEmpty()) return null
        val mean = values.average()
        val variance = values.sumOf { (it - mean) * (it - mean) } / values.size
        return Ref1mResult(mean, sqrt(variance), values.size)
    }

    fun stop() {
        startMs = null
    }
}
