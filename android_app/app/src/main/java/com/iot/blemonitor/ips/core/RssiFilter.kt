package com.iot.blemonitor.ips.core

import kotlin.math.abs

/**
 * Lọc RSSI của một trạm:
 *  1. Giữ các mẫu trong [windowMs] gần nhất, loại mẫu lệch quá [outlierDb] so với trung vị cửa sổ.
 *  2. Lọc Kalman 1 chiều (Q, R) trên các mẫu được giữ lại.
 * Không có mẫu trong [resetAfterMs] thì bộ lọc khởi động lại từ mẫu kế tiếp.
 */
class RssiFilter(
    private val windowMs: Long = 2000,
    private val outlierDb: Double = 8.0,
    private val q: Double = 0.5,
    private val r: Double = 4.0,
    private val resetAfterMs: Long = 3000,
) {
    private val window = ArrayDeque<Pair<Long, Int>>()
    private var x: Double = 0.0
    private var p: Double = 0.0
    private var initialized = false
    private var lastMs: Long = Long.MIN_VALUE

    /** Giá trị đã lọc (dBm), null khi chưa có mẫu. */
    val value: Double? get() = if (initialized) x else null

    /** Số mẫu bị loại vì là ngoại lai (để hiển thị / thống kê). */
    var rejectedCount: Int = 0
        private set

    /** Thêm một mẫu; trả về true nếu mẫu được dùng, false nếu bị loại. */
    fun add(rssiDbm: Int, nowMs: Long): Boolean {
        if (initialized && nowMs - lastMs > resetAfterMs) reset()
        lastMs = nowMs

        while (window.isNotEmpty() && nowMs - window.first().first > windowMs) window.removeFirst()
        val median = if (window.size >= 3) median(window.map { it.second }) else null
        window.addLast(nowMs to rssiDbm)

        if (median != null && abs(rssiDbm - median) > outlierDb) {
            rejectedCount++
            return false
        }
        if (!initialized) {
            x = rssiDbm.toDouble()
            p = r
            initialized = true
            return true
        }
        p += q
        val k = p / (p + r)
        x += k * (rssiDbm - x)
        p *= (1 - k)
        return true
    }

    fun reset() {
        window.clear()
        initialized = false
        x = 0.0
        p = 0.0
    }

    companion object {
        fun median(values: List<Int>): Double {
            val s = values.sorted()
            val n = s.size
            return if (n % 2 == 1) s[n / 2].toDouble() else (s[n / 2 - 1] + s[n / 2]) / 2.0
        }
    }
}
