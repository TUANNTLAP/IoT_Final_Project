package com.iot.blemonitor.ips.core

/**
 * Gói quảng bá của một trạm neo Câu 2 sau khi giải mã.
 * Định dạng gốc: Final_Project_Cau2/README_CAU2.md, mục 5.
 * Mọi trường "không có" được biểu diễn bằng null.
 */
data class IpsPacket(
    val nodeId: Int,
    val seq: Int,
    val status: Int,
    val txPowerDbm: Int,
    val ref1mDbm: Int,
    val xM: Double,
    val yM: Double,
    val tcTempC: Double?,
    val heartRateBpm: Int?,
    val spo2Percent: Double?,
    val chipTempC: Double?,
    /** RSSI trạm này nghe được từ trạm 1..4 (chỉ số 0..3), null = không có / chính nó. */
    val peerRssiDbm: List<Int?>,
    val advIntervalMs: Int,
) {
    val ppgOk: Boolean get() = (status and STATUS_PPG_OK) != 0
    val tcOk: Boolean get() = (status and STATUS_TC_OK) != 0
    val noFinger: Boolean get() = (status and STATUS_NO_FINGER) != 0
    val filterOn: Boolean get() = (status and STATUS_FILTER_ON) != 0
    val ppgError: Boolean get() = (status and STATUS_PPG_ERROR) != 0
    val tcError: Boolean get() = (status and STATUS_TC_ERROR) != 0
    val tcOpen: Boolean get() = (status and STATUS_TC_OPEN) != 0
    val chipOk: Boolean get() = (status and STATUS_CHIP_OK) != 0

    /** RSSI trạm này nghe được từ trạm [fromNodeId] (1..4). */
    fun peerRssiFrom(fromNodeId: Int): Int? = peerRssiDbm.getOrNull(fromNodeId - 1)

    companion object {
        const val STATUS_PPG_OK = 0x01
        const val STATUS_TC_OK = 0x02
        const val STATUS_NO_FINGER = 0x04
        const val STATUS_FILTER_ON = 0x08
        const val STATUS_PPG_ERROR = 0x10
        const val STATUS_TC_ERROR = 0x20
        const val STATUS_TC_OPEN = 0x40
        const val STATUS_CHIP_OK = 0x80
    }
}
