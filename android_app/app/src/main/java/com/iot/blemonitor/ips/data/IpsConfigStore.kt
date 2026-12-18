package com.iot.blemonitor.ips.data

import android.content.Context
import android.content.SharedPreferences
import com.iot.blemonitor.ips.core.AnchorOverride
import com.iot.blemonitor.ips.core.HouseMap
import com.iot.blemonitor.ips.core.IpsConfig
import com.iot.blemonitor.ips.core.NMode

/**
 * Lưu cấu hình định vị và bản đồ nhà vào SharedPreferences.
 * Bản đồ đã sửa (khóa house_map_json) được ưu tiên hơn file assets/house_map.json.
 */
class IpsConfigStore(context: Context) {

    private val appContext = context.applicationContext
    private val prefs: SharedPreferences =
        appContext.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)

    fun loadConfig(): IpsConfig {
        val d = IpsConfig()
        return IpsConfig(
            rssiWindowMs = prefs.getLong(KEY_WINDOW_MS, d.rssiWindowMs),
            nMode = if (prefs.getString(KEY_N_MODE, NMode.AUTO.name) == NMode.MANUAL.name) NMode.MANUAL else NMode.AUTO,
            manualN = prefs.getFloat(KEY_MANUAL_N, d.manualN.toFloat()).toDouble(),
            positionAlpha = prefs.getFloat(KEY_POS_ALPHA, d.positionAlpha.toFloat()).toDouble(),
        ).sanitized()
    }

    fun saveConfig(config: IpsConfig) {
        val c = config.sanitized()
        prefs.edit()
            .putLong(KEY_WINDOW_MS, c.rssiWindowMs)
            .putString(KEY_N_MODE, c.nMode.name)
            .putFloat(KEY_MANUAL_N, c.manualN.toFloat())
            .putFloat(KEY_POS_ALPHA, c.positionAlpha.toFloat())
            .apply()
    }

    fun resetConfig() {
        prefs.edit()
            .remove(KEY_WINDOW_MS)
            .remove(KEY_N_MODE)
            .remove(KEY_MANUAL_N)
            .remove(KEY_POS_ALPHA)
            .apply()
    }

    /** Bản đồ đang dùng: bản đã lưu → assets → mặc định trong code. */
    fun loadMap(): HouseMap {
        prefs.getString(KEY_MAP_JSON, null)?.let { saved ->
            HouseMapJson.parse(saved).map?.let { return it }
        }
        return loadAssetMap() ?: HouseMap.default()
    }

    fun loadMapJson(): String = HouseMapJson.toJson(loadMap())

    /** Lưu bản đồ dạng văn bản; trả về danh sách lỗi (rỗng = đã lưu). */
    fun saveMapJson(text: String): List<String> {
        val result = HouseMapJson.parse(text)
        val map = result.map ?: return result.errors
        prefs.edit().putString(KEY_MAP_JSON, HouseMapJson.toJson(map)).apply()
        return emptyList()
    }

    fun saveMap(map: HouseMap) {
        prefs.edit().putString(KEY_MAP_JSON, HouseMapJson.toJson(map)).apply()
    }

    /** Bỏ bản đồ đã sửa, quay về assets/house_map.json. */
    fun resetMapToAssets(): HouseMap {
        prefs.edit().remove(KEY_MAP_JSON).apply()
        return loadMap()
    }

    fun setRef1mOverride(nodeId: Int, ref1mDbm: Int?) {
        val map = loadMap()
        val current = map.anchorOverrides[nodeId] ?: AnchorOverride()
        val updated = current.copy(ref1mDbm = ref1mDbm)
        val overrides = map.anchorOverrides.toMutableMap()
        if (updated == AnchorOverride()) overrides.remove(nodeId) else overrides[nodeId] = updated
        saveMap(map.copy(anchorOverrides = overrides))
    }

    var simulationEnabled: Boolean
        get() = prefs.getBoolean(KEY_SIMULATION, false)
        set(value) = prefs.edit().putBoolean(KEY_SIMULATION, value).apply()

    private fun loadAssetMap(): HouseMap? = try {
        val text = appContext.assets.open(ASSET_MAP).bufferedReader(Charsets.UTF_8).use { it.readText() }
        HouseMapJson.parse(text).map
    } catch (_: java.io.IOException) {
        null
    }

    companion object {
        private const val PREFS_NAME = "ips_config"
        private const val ASSET_MAP = "house_map.json"
        private const val KEY_MAP_JSON = "house_map_json"
        private const val KEY_WINDOW_MS = "rssi_window_ms"
        private const val KEY_N_MODE = "n_mode"
        private const val KEY_MANUAL_N = "manual_n"
        private const val KEY_POS_ALPHA = "position_alpha"
        private const val KEY_SIMULATION = "simulation_enabled"
    }
}
