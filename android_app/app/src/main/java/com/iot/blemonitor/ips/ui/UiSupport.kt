package com.iot.blemonitor.ips.ui

import android.Manifest
import android.content.Context
import android.content.pm.ApplicationInfo
import android.content.pm.PackageManager
import android.os.Build
import android.widget.TextView
import androidx.core.content.ContextCompat
import com.iot.blemonitor.R
import java.util.Locale

/** Định dạng số kiểu Việt Nam (dấu phẩy thập phân). */
object Fmt {
    private val VI: Locale = Locale.forLanguageTag("vi-VN")

    fun d1(v: Double): String = String.format(VI, "%.1f", v)
    fun d2(v: Double): String = String.format(VI, "%.2f", v)

    /** Đọc số người dùng gõ, chấp nhận cả dấu phẩy lẫn dấu chấm. */
    fun parse(text: CharSequence?): Double? = text?.toString()?.trim()?.replace(',', '.')?.toDoubleOrNull()
}

enum class PillTone { OK, WARN, ERROR, INFO, NEUTRAL }

fun TextView.applyPill(tone: PillTone) {
    val (bg, color) = when (tone) {
        PillTone.OK -> R.drawable.bg_pill_ok to R.color.status_ok_text
        PillTone.WARN -> R.drawable.bg_pill_warn to R.color.status_warn_text
        PillTone.ERROR -> R.drawable.bg_pill_error to R.color.status_error_text
        PillTone.INFO -> R.drawable.bg_pill_info to R.color.status_info_text
        PillTone.NEUTRAL -> R.drawable.bg_pill_neutral to R.color.status_neutral_text
    }
    setBackgroundResource(bg)
    setTextColor(ContextCompat.getColor(context, color))
}

object BlePermissions {
    fun required(): Array<String> =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            arrayOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)
        } else {
            arrayOf(Manifest.permission.ACCESS_FINE_LOCATION)
        }

    fun granted(context: Context): Boolean = required().all {
        ContextCompat.checkSelfPermission(context, it) == PackageManager.PERMISSION_GRANTED
    }
}

/** Bản debug (cài từ Android Studio / app-debug.apk) mới cho bật chế độ mô phỏng. */
fun Context.isDebuggable(): Boolean = (applicationInfo.flags and ApplicationInfo.FLAG_DEBUGGABLE) != 0
