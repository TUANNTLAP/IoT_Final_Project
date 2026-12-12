package com.iot.blemonitor.ips.core

import kotlin.math.floor

/** Hình chữ nhật theo ô, tính cả hai đầu: [xMin..xMax] × [yMin..yMax]. */
data class CellRect(val xMin: Int, val yMin: Int, val xMax: Int, val yMax: Int) {
    fun contains(cx: Int, cy: Int): Boolean = cx in xMin..xMax && cy in yMin..yMax
}

data class Room(val id: Int, val name: String, val colorHex: String, val rects: List<CellRect>) {
    fun contains(cx: Int, cy: Int): Boolean = rects.any { it.contains(cx, cy) }
}

/** Giá trị ghi đè cho một trạm, đặt trên điện thoại (không cần nạp lại board). */
data class AnchorOverride(val ref1mDbm: Int? = null, val xM: Double? = null, val yM: Double? = null)

data class Cell(val x: Int, val y: Int)

/**
 * Bản đồ nhà dạng lưới [cols] × [rows] ô, mỗi ô [cellSizeM] mét.
 * Gốc (0, 0) ở góc trên bên trái, x sang phải, y xuống dưới.
 */
data class HouseMap(
    val cols: Int,
    val rows: Int,
    val cellSizeM: Double,
    val rooms: List<Room>,
    val anchorOverrides: Map<Int, AnchorOverride> = emptyMap(),
) {
    val widthM: Double get() = cols * cellSizeM
    val heightM: Double get() = rows * cellSizeM

    fun cellOf(xM: Double, yM: Double): Cell = Cell(
        floor(xM / cellSizeM).toInt().coerceIn(0, cols - 1),
        floor(yM / cellSizeM).toInt().coerceIn(0, rows - 1),
    )

    fun roomAt(cell: Cell): Room? = rooms.firstOrNull { it.contains(cell.x, cell.y) }

    fun roomAt(xM: Double, yM: Double): Room? = roomAt(cellOf(xM, yM))

    /** Danh sách lỗi; rỗng nghĩa là bản đồ hợp lệ. */
    fun validate(): List<String> {
        val errors = mutableListOf<String>()
        if (cols !in 1..50) errors += "cols phải trong 1..50"
        if (rows !in 1..50) errors += "rows phải trong 1..50"
        if (cellSizeM !in 0.1..5.0) errors += "cellSizeM phải trong 0,1..5 m"
        if (rooms.isEmpty()) errors += "cần ít nhất 1 phòng"
        val ids = mutableSetOf<Int>()
        for (room in rooms) {
            if (!ids.add(room.id)) errors += "trùng id phòng ${room.id}"
            if (room.rects.isEmpty()) errors += "${room.name}: chưa có rects"
            for (r in room.rects) {
                if (r.xMin > r.xMax || r.yMin > r.yMax) errors += "${room.name}: rect ngược chiều"
                if (r.xMin < 0 || r.yMin < 0 || r.xMax >= cols || r.yMax >= rows) {
                    errors += "${room.name}: rect vượt ra ngoài lưới"
                }
            }
        }
        return errors
    }

    companion object {
        /** Bản đồ mặc định: 8 × 8 ô × 0,75 m, 4 phòng 4 × 4 ô. Ô (3, 6) thuộc Phòng 3. */
        fun default(): HouseMap = HouseMap(
            cols = 8,
            rows = 8,
            cellSizeM = 0.75,
            rooms = listOf(
                Room(1, "Phòng 1", "#4E79A7", listOf(CellRect(0, 0, 3, 3))),
                Room(2, "Phòng 2", "#F28E2B", listOf(CellRect(4, 0, 7, 3))),
                Room(3, "Phòng 3", "#59A14F", listOf(CellRect(0, 4, 3, 7))),
                Room(4, "Phòng 4", "#B07AA1", listOf(CellRect(4, 4, 7, 7))),
            ),
        )
    }
}

/**
 * Chống nhảy phòng: phòng hiển thị chỉ đổi khi [confirmCount] lần tính liên tiếp
 * cùng cho ra một phòng mới. roomId null = hành lang / ngoài các phòng.
 */
class RoomTracker(private var confirmCount: Int = 3) {
    var currentRoomId: Int? = null
        private set
    private var hasCurrent = false
    private var candidate: Int? = null
    private var candidateHits = 0

    fun setConfirmCount(n: Int) {
        confirmCount = n.coerceAtLeast(1)
    }

    /** Đưa vào phòng vừa tính được, trả về phòng đang hiển thị. */
    fun update(roomId: Int?): Int? {
        if (!hasCurrent) {
            currentRoomId = roomId
            hasCurrent = true
            candidateHits = 0
            return currentRoomId
        }
        if (roomId == currentRoomId) {
            candidateHits = 0
            return currentRoomId
        }
        if (roomId == candidate) {
            candidateHits++
        } else {
            candidate = roomId
            candidateHits = 1
        }
        if (candidateHits >= confirmCount) {
            currentRoomId = candidate
            candidateHits = 0
        }
        return currentRoomId
    }

    fun reset() {
        currentRoomId = null
        hasCurrent = false
        candidate = null
        candidateHits = 0
    }
}
