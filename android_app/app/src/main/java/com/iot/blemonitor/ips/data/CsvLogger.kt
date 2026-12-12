package com.iot.blemonitor.ips.data

import android.content.ContentValues
import android.content.Context
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.provider.MediaStore
import com.iot.blemonitor.ips.core.IpsSnapshot
import java.io.BufferedWriter
import java.io.File
import java.io.IOException
import java.io.OutputStreamWriter
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * Ghi log định vị ra CSV để làm phần kết quả trong báo cáo.
 * Android 10+ : Download/IoT_IPS/ (MediaStore, không cần quyền).
 * Android 8–9 : thư mục Download riêng của app (Android/data/com.iot.blemonitor/files/Download).
 * Mỗi tick ghi 1 dòng cho mỗi trạm.
 */
class CsvLogger(private val context: Context) {

    private var writer: BufferedWriter? = null
    private var uri: Uri? = null

    /** Đường dẫn hiển thị cho người dùng. */
    var displayPath: String? = null
        private set

    var rows: Int = 0
        private set

    val isLogging: Boolean get() = writer != null

    /** Mở file mới; trả về null nếu thành công, hoặc thông báo lỗi. */
    fun start(): String? {
        if (writer != null) return null
        val name = "ips_log_" + SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(Date()) + ".csv"
        return try {
            val stream = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                val values = ContentValues().apply {
                    put(MediaStore.MediaColumns.DISPLAY_NAME, name)
                    put(MediaStore.MediaColumns.MIME_TYPE, "text/csv")
                    put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS + "/IoT_IPS")
                }
                val newUri = context.contentResolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values)
                    ?: return "Không tạo được file trong Download"
                uri = newUri
                displayPath = "Download/IoT_IPS/$name"
                context.contentResolver.openOutputStream(newUri) ?: return "Không mở được file log"
            } else {
                val dir = context.getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS)
                    ?: return "Bộ nhớ ngoài không sẵn sàng"
                val file = File(dir, name)
                displayPath = file.absolutePath
                file.outputStream()
            }
            writer = BufferedWriter(OutputStreamWriter(stream, Charsets.UTF_8)).also {
                it.write("﻿") // BOM để Excel đọc đúng tiếng Việt
                it.write(HEADER)
                it.newLine()
                it.flush()
            }
            rows = 0
            null
        } catch (e: IOException) {
            writer = null
            "Lỗi ghi log: ${e.message}"
        } catch (e: SecurityException) {
            writer = null
            "Không có quyền ghi log: ${e.message}"
        }
    }

    fun append(snapshot: IpsSnapshot, wallClockMs: Long) {
        val w = writer ?: return
        val pos = snapshot.position
        try {
            for (a in snapshot.anchors) {
                val cols = listOf(
                    wallClockMs.toString(),
                    a.nodeId.toString(),
                    if (a.active) "1" else "0",
                    a.rawRssiDbm.toString(),
                    a.filteredRssiDbm?.let { fmt(it) } ?: "",
                    a.distanceM?.let { fmt(it) } ?: "",
                    fmt(snapshot.nUsed),
                    pos?.let { fmt(it.xM) } ?: "",
                    pos?.let { fmt(it.yM) } ?: "",
                    pos?.let { fmt(it.errorM) } ?: "",
                    pos?.cell?.x?.toString() ?: "",
                    pos?.cell?.y?.toString() ?: "",
                    pos?.roomName?.let { "\"$it\"" } ?: "",
                    snapshot.confidence.name,
                )
                w.write(cols.joinToString(","))
                w.newLine()
                rows++
            }
            w.flush()
        } catch (_: IOException) {
            stop()
        }
    }

    fun stop() {
        try {
            writer?.close()
        } catch (_: IOException) {
            // bỏ qua: file vẫn giữ phần đã ghi
        }
        writer = null
    }

    private fun fmt(v: Double) = String.format(Locale.US, "%.2f", v)

    companion object {
        const val HEADER =
            "thoi_gian_ms,node,dang_nhan,rssi_tho_dbm,rssi_loc_dbm,d_m,n,x_m,y_m,sai_so_m,o_x,o_y,phong,do_tin_cay"
    }
}
