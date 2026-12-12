package com.iot.blemonitor.ips.data

import com.iot.blemonitor.ips.core.AnchorOverride
import com.iot.blemonitor.ips.core.Cell
import com.iot.blemonitor.ips.core.HouseMap
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** Cần testImplementation("org.json:json") vì org.json của Android chỉ là stub trong unit test JVM. */
class HouseMapJsonTest {

    private val assetJson = """
        {
          "version": 1, "cols": 8, "rows": 8, "cellSizeM": 0.75,
          "rooms": [
            { "id": 1, "name": "Phòng 1", "color": "#4E79A7", "rects": [[0, 0, 3, 3]] },
            { "id": 2, "name": "Phòng 2", "color": "#F28E2B", "rects": [[4, 0, 7, 3]] },
            { "id": 3, "name": "Phòng 3", "color": "#59A14F", "rects": [[0, 4, 3, 7]] },
            { "id": 4, "name": "Phòng 4", "color": "#B07AA1", "rects": [[4, 4, 7, 7]] }
          ],
          "anchorOverrides": { "2": { "ref1m": -57 } }
        }
    """.trimIndent()

    @Test
    fun parsesAssetFormat() {
        val r = HouseMapJson.parse(assetJson)
        assertTrue(r.errors.isEmpty())
        val map = r.map!!
        assertEquals(8, map.cols)
        assertEquals(0.75, map.cellSizeM, 1e-9)
        assertEquals("Phòng 3", map.roomAt(Cell(3, 6))?.name)
        assertEquals(AnchorOverride(ref1mDbm = -57), map.anchorOverrides[2])
    }

    @Test
    fun roundTripKeepsEverything() {
        val original = HouseMap.default().copy(
            anchorOverrides = mapOf(1 to AnchorOverride(ref1mDbm = -61, xM = 0.2, yM = 0.3)),
        )
        val back = HouseMapJson.parse(HouseMapJson.toJson(original)).map
        assertEquals(original, back)
    }

    @Test
    fun reportsErrors() {
        val broken = HouseMapJson.parse("{ not json")
        assertNull(broken.map)
        assertTrue(broken.errors.first().startsWith("JSON không hợp lệ"))

        val outOfGrid = HouseMapJson.parse(assetJson.replace("[[4, 4, 7, 7]]", "[[4, 4, 9, 7]]"))
        assertNull(outOfGrid.map)
        assertTrue(outOfGrid.errors.any { it.contains("vượt ra ngoài") })

        val badRect = HouseMapJson.parse(assetJson.replace("[[0, 0, 3, 3]]", "[[0, 0, 3]]"))
        assertNull(badRect.map)
        assertNotNull(badRect.errors.firstOrNull())
    }
}
