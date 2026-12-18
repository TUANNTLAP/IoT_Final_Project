package com.iot.blemonitor.ips.data

import com.iot.blemonitor.ips.core.AnchorOverride
import com.iot.blemonitor.ips.core.CellRect
import com.iot.blemonitor.ips.core.HouseMap
import com.iot.blemonitor.ips.core.Room
import org.json.JSONArray
import org.json.JSONException
import org.json.JSONObject

/** Đọc/ghi bản đồ nhà dạng JSON (định dạng ở mục 6 của kế hoạch). */
object HouseMapJson {

    /** Kết quả đọc: map != null khi hợp lệ, ngược lại errors chứa lý do. */
    data class ParseResult(val map: HouseMap?, val errors: List<String>)

    fun parse(text: String): ParseResult {
        return try {
            val o = JSONObject(text)
            val rooms = mutableListOf<Room>()
            val roomsArr = o.getJSONArray("rooms")
            for (i in 0 until roomsArr.length()) {
                val r = roomsArr.getJSONObject(i)
                val rectsArr = r.getJSONArray("rects")
                val rects = (0 until rectsArr.length()).map { j ->
                    val a = rectsArr.getJSONArray(j)
                    if (a.length() != 4) throw JSONException("rect phải có 4 số [xMin, yMin, xMax, yMax]")
                    CellRect(a.getInt(0), a.getInt(1), a.getInt(2), a.getInt(3))
                }
                rooms += Room(
                    id = r.getInt("id"),
                    name = r.optString("name", "Phòng ${r.getInt("id")}"),
                    colorHex = r.optString("color", "#9E9E9E"),
                    rects = rects,
                )
            }
            val overrides = mutableMapOf<Int, AnchorOverride>()
            val ov = o.optJSONObject("anchorOverrides")
            if (ov != null) {
                for (key in ov.keys()) {
                    val id = key.toIntOrNull() ?: throw JSONException("khóa anchorOverrides phải là số trạm: $key")
                    val v = ov.getJSONObject(key)
                    overrides[id] = AnchorOverride(
                        ref1mDbm = if (v.has("ref1m")) v.getInt("ref1m") else null,
                        xM = if (v.has("xM")) v.getDouble("xM") else null,
                        yM = if (v.has("yM")) v.getDouble("yM") else null,
                    )
                }
            }
            val map = HouseMap(
                cols = o.getInt("cols"),
                rows = o.getInt("rows"),
                cellSizeM = o.getDouble("cellSizeM"),
                rooms = rooms,
                anchorOverrides = overrides,
            )
            val errors = map.validate()
            if (errors.isEmpty()) ParseResult(map, emptyList()) else ParseResult(null, errors)
        } catch (e: JSONException) {
            ParseResult(null, listOf("JSON không hợp lệ: ${e.message}"))
        }
    }

    fun toJson(map: HouseMap): String {
        val o = JSONObject()
        o.put("version", 1)
        o.put("cols", map.cols)
        o.put("rows", map.rows)
        o.put("cellSizeM", map.cellSizeM)
        val rooms = JSONArray()
        for (r in map.rooms) {
            val rects = JSONArray()
            for (c in r.rects) rects.put(JSONArray(listOf(c.xMin, c.yMin, c.xMax, c.yMax)))
            rooms.put(
                JSONObject()
                    .put("id", r.id)
                    .put("name", r.name)
                    .put("color", r.colorHex)
                    .put("rects", rects)
            )
        }
        o.put("rooms", rooms)
        val ov = JSONObject()
        for ((id, v) in map.anchorOverrides.toSortedMap()) {
            val e = JSONObject()
            v.ref1mDbm?.let { e.put("ref1m", it) }
            v.xM?.let { e.put("xM", it) }
            v.yM?.let { e.put("yM", it) }
            if (e.length() > 0) ov.put(id.toString(), e)
        }
        o.put("anchorOverrides", ov)
        return o.toString(2)
    }
}
