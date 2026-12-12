package com.iot.blemonitor.ips.core

/** Nguồn của hệ số n đang dùng. */
enum class NSource { AUTO, MANUAL, DEFAULT }

/** Độ tin cậy của vị trí. */
enum class Confidence { HIGH, LOW, NEAR_ANCHOR, NONE }

/** Trạng thái một trạm tại thời điểm tick. */
data class AnchorView(
    val nodeId: Int,
    val deviceName: String?,
    val packet: IpsPacket,
    val rawRssiDbm: Int,
    val filteredRssiDbm: Double?,
    val ref1mDbm: Int,
    val xM: Double,
    val yM: Double,
    val distanceM: Double?,
    val ageMs: Long,
    val active: Boolean,
    val packetCount: Int,
    val roomName: String?,
)

data class PositionEstimate(
    val xM: Double,
    val yM: Double,
    val errorM: Double,
    val cell: Cell,
    /** Phòng hiển thị (đã qua chống nhảy). */
    val roomId: Int?,
    val roomName: String?,
    /** Phòng của ô vừa tính (chưa qua chống nhảy). */
    val rawRoomId: Int?,
)

data class IpsSnapshot(
    val nowMs: Long,
    val anchors: List<AnchorView>,
    val activeCount: Int,
    val nUsed: Double,
    val nSource: NSource,
    val nPairs: List<NPair>,
    val position: PositionEstimate?,
    val confidence: Confidence,
)

/**
 * Gộp toàn bộ quy trình định vị (mục 5 kế hoạch).
 * - [onPacket] gọi từ callback BLE (bất kỳ thread nào).
 * - [tick] gọi định kỳ mỗi [IpsConfig.tickMs], trả về ảnh chụp trạng thái cho giao diện.
 * Thời gian luôn truyền vào (nowMs), không tự đọc đồng hồ, để test được.
 */
class IpsEngine(config: IpsConfig = IpsConfig(), map: HouseMap = HouseMap.default()) {

    private class Track(
        var packet: IpsPacket,
        var deviceName: String?,
        var rawRssi: Int,
        var lastSeenMs: Long,
        val filter: RssiFilter,
        var count: Int = 0,
    )

    private var config: IpsConfig = config.sanitized()
    private var map: HouseMap = map
    private val tracks = sortedMapOf<Int, Track>()
    private val roomTracker = RoomTracker(this.config.roomConfirmCount)
    private var autoN: Double? = null
    private var smoothX: Double? = null
    private var smoothY: Double? = null

    @Synchronized
    fun updateConfig(newConfig: IpsConfig) {
        val old = config
        config = newConfig.sanitized()
        roomTracker.setConfirmCount(config.roomConfirmCount)
        if (old.rssiWindowMs != config.rssiWindowMs || old.kalmanQ != config.kalmanQ ||
            old.kalmanR != config.kalmanR || old.outlierDb != config.outlierDb ||
            old.anchorTimeoutMs != config.anchorTimeoutMs
        ) {
            for (key in tracks.keys.toList()) {
                val t = tracks.getValue(key)
                tracks[key] = Track(t.packet, t.deviceName, t.rawRssi, t.lastSeenMs, newFilter(), t.count)
            }
        }
    }

    @Synchronized
    fun updateMap(newMap: HouseMap) {
        map = newMap
        roomTracker.reset()
        smoothX = null
        smoothY = null
    }

    @Synchronized
    fun currentMap(): HouseMap = map

    @Synchronized
    fun currentConfig(): IpsConfig = config

    @Synchronized
    fun reset() {
        tracks.clear()
        roomTracker.reset()
        autoN = null
        smoothX = null
        smoothY = null
    }

    @Synchronized
    fun onPacket(packet: IpsPacket, rssiDbm: Int, nowMs: Long, deviceName: String? = null) {
        val t = tracks.getOrPut(packet.nodeId) {
            Track(packet, deviceName, rssiDbm, nowMs, newFilter())
        }
        t.packet = packet
        if (deviceName != null) t.deviceName = deviceName
        t.rawRssi = rssiDbm
        t.lastSeenMs = nowMs
        t.count++
        t.filter.add(rssiDbm, nowMs)
    }

    @Synchronized
    fun tick(nowMs: Long): IpsSnapshot {
        val active = tracks.values.filter { nowMs - it.lastSeenMs <= config.anchorTimeoutMs }

        // --- Hệ số n ---
        val pairs = PathLossModel.collectPairs(
            packets = active.map { it.packet },
            ref1mOf = { refOf(it) },
            positionOf = { posOf(it) },
            minDistanceM = config.minPairDistanceM,
        )
        val estimate = PathLossModel.estimateN(pairs, config.nMin, config.nMax)
        if (estimate != null) {
            val prev = autoN
            autoN = if (prev == null) estimate else prev + config.nEmaAlpha * (estimate - prev)
        }
        val (n, source) = when {
            config.nMode == NMode.MANUAL -> config.manualN to NSource.MANUAL
            autoN != null -> autoN!! to NSource.AUTO
            else -> config.defaultN to NSource.DEFAULT
        }

        // --- Khoảng cách từng trạm ---
        val views = tracks.values.map { t ->
            val (x, y) = posOf(t.packet)
            val isActive = nowMs - t.lastSeenMs <= config.anchorTimeoutMs
            val filtered = t.filter.value
            val dist = if (isActive && filtered != null) {
                PathLossModel.distanceM(filtered, refOf(t.packet).toDouble(), n, config.distanceMinM, config.distanceMaxM)
            } else {
                null
            }
            AnchorView(
                nodeId = t.packet.nodeId,
                deviceName = t.deviceName,
                packet = t.packet,
                rawRssiDbm = t.rawRssi,
                filteredRssiDbm = filtered,
                ref1mDbm = refOf(t.packet),
                xM = x,
                yM = y,
                distanceM = dist,
                ageMs = nowMs - t.lastSeenMs,
                active = isActive,
                packetCount = t.count,
                roomName = map.roomAt(x, y)?.name,
            )
        }
        val measured = views.filter { it.distanceM != null }
            .map { AnchorMeasurement(it.nodeId, it.xM, it.yM, it.distanceM!!) }

        // --- Vị trí ---
        var confidence = Confidence.NONE
        var rawX: Double? = null
        var rawY: Double? = null
        var errorM = 0.0
        when {
            measured.size >= 2 -> {
                val r = PositionSolver.solve(measured, map.widthM, map.heightM, config.gridStepM)
                if (r != null) {
                    rawX = r.xM
                    rawY = r.yM
                    errorM = r.errorM
                    confidence = if (measured.size >= 3) Confidence.HIGH else Confidence.LOW
                }
            }
            measured.size == 1 -> {
                val a = measured.first()
                rawX = a.xM.coerceIn(0.0, map.widthM)
                rawY = a.yM.coerceIn(0.0, map.heightM)
                errorM = a.distanceM
                confidence = Confidence.NEAR_ANCHOR
            }
        }

        val position = if (rawX != null && rawY != null) {
            val sx = smoothX
            val sy = smoothY
            val alpha = config.positionAlpha
            val px = if (sx == null || confidence == Confidence.NEAR_ANCHOR) rawX else sx + alpha * (rawX - sx)
            val py = if (sy == null || confidence == Confidence.NEAR_ANCHOR) rawY else sy + alpha * (rawY - sy)
            smoothX = px
            smoothY = py
            val cell = map.cellOf(px, py)
            val rawRoom = map.roomAt(cell)?.id
            val shownId = roomTracker.update(rawRoom)
            PositionEstimate(
                xM = px,
                yM = py,
                errorM = errorM.coerceAtLeast(0.3),
                cell = cell,
                roomId = shownId,
                roomName = map.rooms.firstOrNull { it.id == shownId }?.name,
                rawRoomId = rawRoom,
            )
        } else {
            smoothX = null
            smoothY = null
            null
        }

        return IpsSnapshot(
            nowMs = nowMs,
            anchors = views,
            activeCount = active.size,
            nUsed = n,
            nSource = source,
            nPairs = pairs,
            position = position,
            confidence = confidence,
        )
    }

    private fun newFilter() = RssiFilter(
        windowMs = config.rssiWindowMs,
        outlierDb = config.outlierDb,
        q = config.kalmanQ,
        r = config.kalmanR,
        resetAfterMs = config.anchorTimeoutMs,
    )

    private fun refOf(p: IpsPacket): Int = map.anchorOverrides[p.nodeId]?.ref1mDbm ?: p.ref1mDbm

    private fun posOf(p: IpsPacket): Pair<Double, Double> {
        val o = map.anchorOverrides[p.nodeId]
        return (o?.xM ?: p.xM) to (o?.yM ?: p.yM)
    }
}
