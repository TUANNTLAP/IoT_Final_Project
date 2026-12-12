package com.iot.blemonitor.ips.core

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class HouseMapTest {

    private val map = HouseMap.default()

    @Test
    fun exampleFromAssignmentCell36IsRoom3() {
        assertEquals("Phòng 3", map.roomAt(Cell(3, 6))?.name)
        // Tâm ô (3, 6) = (3,5 × 0,75; 6,5 × 0,75) m
        assertEquals(Cell(3, 6), map.cellOf(2.625, 4.875))
        assertEquals(3, map.roomAt(2.625, 4.875)?.id)
    }

    @Test
    fun cornersMapToTheirRooms() {
        assertEquals(1, map.roomAt(Cell(0, 0))?.id)
        assertEquals(2, map.roomAt(Cell(7, 0))?.id)
        assertEquals(3, map.roomAt(Cell(0, 7))?.id)
        assertEquals(4, map.roomAt(Cell(7, 7))?.id)
    }

    @Test
    fun cellIsClampedToGrid() {
        assertEquals(Cell(7, 7), map.cellOf(6.0, 6.0)) // đúng mép phải/dưới
        assertEquals(Cell(0, 0), map.cellOf(-1.0, -1.0))
        assertEquals(6.0, map.widthM, 1e-9)
    }

    @Test
    fun cellOutsideAnyRoomIsCorridor() {
        val m = map.copy(rooms = listOf(Room(1, "A", "#000000", listOf(CellRect(0, 0, 1, 1)))))
        assertNull(m.roomAt(Cell(5, 5)))
    }

    @Test
    fun validationFindsErrors() {
        assertTrue(map.validate().isEmpty())
        val bad = map.copy(cols = 4, rooms = map.rooms + map.rooms.first())
        val errors = bad.validate()
        assertTrue(errors.any { it.contains("trùng id") })
        assertTrue(errors.any { it.contains("vượt ra ngoài") })
    }

    @Test
    fun roomTrackerNeedsThreeConfirmations() {
        val t = RoomTracker(3)
        assertEquals(1, t.update(1))
        assertEquals(1, t.update(2))
        assertEquals(1, t.update(2))
        assertEquals(2, t.update(2)) // lần thứ 3 liên tiếp → đổi phòng
        assertEquals(2, t.update(1))
        assertEquals(2, t.update(2)) // nhiễu 1 lần không làm đổi phòng
        assertEquals(2, t.update(1))
        assertEquals(2, t.update(3)) // ứng viên đổi → đếm lại
        assertEquals(2, t.update(3))
        assertEquals(3, t.update(3))
    }
}
