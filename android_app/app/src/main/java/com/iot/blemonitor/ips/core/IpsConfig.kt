package com.iot.blemonitor.ips.core

/** Cách chọn hệ số suy hao n. */
enum class NMode { AUTO, MANUAL }

/**
 * Tham số thuật toán định vị (bảng tham số, mục 5 của kế hoạch).
 * Đơn vị ghi ở hậu tố tên biến.
 */
data class IpsConfig(
    val tickMs: Long = 500,
    val rssiWindowMs: Long = 2000,
    val outlierDb: Double = 8.0,
    val kalmanQ: Double = 0.5,
    val kalmanR: Double = 4.0,
    val anchorTimeoutMs: Long = 3000,
    val nMode: NMode = NMode.AUTO,
    val manualN: Double = 2.5,
    val defaultN: Double = 2.5,
    val nMin: Double = 1.6,
    val nMax: Double = 4.0,
    val nEmaAlpha: Double = 0.1,
    val minPairDistanceM: Double = 1.0,
    val distanceMinM: Double = 0.3,
    val distanceMaxM: Double = 15.0,
    val gridStepM: Double = 0.1,
    val positionAlpha: Double = 0.4,
    val roomConfirmCount: Int = 3,
) {
    /** Kẹp mọi tham số về miền cho phép, để cấu hình nhập tay sai không làm hỏng engine. */
    fun sanitized(): IpsConfig = copy(
        tickMs = tickMs.coerceIn(200, 2000),
        rssiWindowMs = rssiWindowMs.coerceIn(1000, 5000),
        outlierDb = outlierDb.coerceIn(3.0, 30.0),
        kalmanQ = kalmanQ.coerceIn(0.1, 2.0),
        kalmanR = kalmanR.coerceIn(1.0, 10.0),
        anchorTimeoutMs = anchorTimeoutMs.coerceIn(2000, 10000),
        manualN = manualN.coerceIn(nMin, nMax),
        nEmaAlpha = nEmaAlpha.coerceIn(0.01, 1.0),
        gridStepM = gridStepM.coerceIn(0.05, 0.25),
        positionAlpha = positionAlpha.coerceIn(0.1, 1.0),
        roomConfirmCount = roomConfirmCount.coerceIn(1, 5),
    )
}
