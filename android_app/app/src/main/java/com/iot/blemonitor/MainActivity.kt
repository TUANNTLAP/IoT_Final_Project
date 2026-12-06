package com.iot.blemonitor

import android.Manifest
import android.content.pm.PackageManager
import android.content.res.ColorStateList
import android.os.Build
import android.os.Bundle
import android.view.View
import android.widget.TextView
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.content.ContextCompat
import androidx.core.view.ViewCompat
import androidx.core.view.WindowInsetsCompat
import com.iot.blemonitor.databinding.ActivityMainBinding
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

class MainActivity : AppCompatActivity() {

    private lateinit var binding: ActivityMainBinding
    private lateinit var scanner: BleScannerController
    private val stabilityTracker = StabilityTracker()
    private val timeFormatter = SimpleDateFormat("HH:mm:ss", Locale.US)

    private val permissionLauncher = registerForActivityResult(
        ActivityResultContracts.RequestMultiplePermissions()
    ) { results ->
        val allGranted = results.values.all { it }
        if (allGranted) {
            hideNotice()
            scanner.startScan()
        } else {
            showNotice(getString(R.string.notice_permission_denied))
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        binding = ActivityMainBinding.inflate(layoutInflater)
        setContentView(binding.root)

        ViewCompat.setOnApplyWindowInsetsListener(binding.scrollRoot) { view, insets ->
            val systemBars = insets.getInsets(WindowInsetsCompat.Type.systemBars())
            view.setPadding(systemBars.left, systemBars.top, systemBars.right, systemBars.bottom)
            insets
        }

        scanner = BleScannerController(
            context = this,
            onPacket = { packet ->
                runOnUiThread {
                    val snapshot = stabilityTracker.record(packet)
                    renderPacket(packet)
                    renderStability(snapshot)
                }
            },
            onStateChanged = { isScanning, errorMessage ->
                runOnUiThread {
                    renderScanState(isScanning, errorMessage)
                }
            }
        )

        binding.btnScanToggle.setOnClickListener {
            if (scanner.isScanning) {
                scanner.stopScan()
            } else {
                startScanningWithPermissions()
            }
        }

        binding.btnReset.setOnClickListener {
            resetDisplay()
        }

        renderScanState(isScanning = false, errorMessage = null)
        resetDisplay()
    }

    override fun onDestroy() {
        scanner.stopScan()
        super.onDestroy()
    }

    private fun requiredPermissions(): Array<String> {
        return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            arrayOf(
                Manifest.permission.BLUETOOTH_SCAN,
                Manifest.permission.BLUETOOTH_CONNECT
            )
        } else {
            arrayOf(Manifest.permission.ACCESS_FINE_LOCATION)
        }
    }

    private fun hasRequiredPermissions(): Boolean {
        return requiredPermissions().all { permission ->
            ContextCompat.checkSelfPermission(this, permission) == PackageManager.PERMISSION_GRANTED
        }
    }

    private fun startScanningWithPermissions() {
        if (hasRequiredPermissions()) {
            hideNotice()
            scanner.startScan()
        } else {
            permissionLauncher.launch(requiredPermissions())
        }
    }

    private fun renderScanState(isScanning: Boolean, errorMessage: String?) {
        if (isScanning) {
            binding.tvScanStatus.text = getString(R.string.status_scanning)
            applyPillStyle(binding.tvScanStatus, PillTone.OK)
            binding.btnScanToggle.text = getString(R.string.btn_stop_scan)
            binding.btnScanToggle.backgroundTintList = ColorStateList.valueOf(
                ContextCompat.getColor(this, R.color.btn_stop_bg)
            )
        } else {
            binding.tvScanStatus.text = getString(R.string.status_stopped)
            applyPillStyle(binding.tvScanStatus, PillTone.NEUTRAL)
            binding.btnScanToggle.text = getString(R.string.btn_start_scan)
            binding.btnScanToggle.backgroundTintList = ColorStateList.valueOf(
                ContextCompat.getColor(this, R.color.accent_primary)
            )
        }

        if (!errorMessage.isNullOrBlank()) {
            showNotice(errorMessage)
        } else if (isScanning) {
            hideNotice()
        }
    }

    private fun renderPacket(packet: BleSensorPacket) {
        val status = packet.status

        // 1. Thermocouple K (MAX6675)
        binding.tvTempValue.text = packet.tcTempC?.let {
            String.format(Locale.US, "%.2f °C", it)
        } ?: getString(R.string.placeholder_temp)

        when {
            (status and BlePacketDecoder.STATUS_TC_ERROR) != 0 -> {
                binding.tvTempStatus.text = getString(R.string.chip_spi_error)
                applyPillStyle(binding.tvTempStatus, PillTone.ERROR)
            }
            (status and BlePacketDecoder.STATUS_TC_OPEN) != 0 -> {
                binding.tvTempStatus.text = getString(R.string.chip_tc_open)
                applyPillStyle(binding.tvTempStatus, PillTone.WARN)
            }
            packet.tcTempC != null -> {
                binding.tvTempStatus.text = getString(R.string.chip_valid)
                applyPillStyle(binding.tvTempStatus, PillTone.OK)
            }
            else -> {
                binding.tvTempStatus.text = getString(R.string.chip_waiting)
                applyPillStyle(binding.tvTempStatus, PillTone.NEUTRAL)
            }
        }

        // 2. Heart Rate (MAX30102)
        binding.tvHrValue.text = packet.heartRateBpm?.let {
            "$it bpm"
        } ?: getString(R.string.placeholder_hr)

        when {
            (status and BlePacketDecoder.STATUS_PPG_ERROR) != 0 -> {
                binding.tvHrStatus.text = getString(R.string.chip_i2c_error)
                applyPillStyle(binding.tvHrStatus, PillTone.ERROR)
            }
            (status and BlePacketDecoder.STATUS_NO_FINGER) != 0 -> {
                binding.tvHrStatus.text = getString(R.string.chip_no_finger)
                applyPillStyle(binding.tvHrStatus, PillTone.WARN)
            }
            packet.heartRateBpm != null -> {
                binding.tvHrStatus.text = getString(R.string.chip_valid)
                applyPillStyle(binding.tvHrStatus, PillTone.OK)
            }
            else -> {
                binding.tvHrStatus.text = getString(R.string.chip_measuring)
                applyPillStyle(binding.tvHrStatus, PillTone.INFO)
            }
        }

        // 3. SpO2 (MAX30102)
        binding.tvSpo2Value.text = packet.spo2Percent?.let {
            String.format(Locale.US, "%.1f %%", it)
        } ?: getString(R.string.placeholder_spo2)

        when {
            (status and BlePacketDecoder.STATUS_PPG_ERROR) != 0 -> {
                binding.tvSpo2Status.text = getString(R.string.chip_i2c_error)
                applyPillStyle(binding.tvSpo2Status, PillTone.ERROR)
            }
            (status and BlePacketDecoder.STATUS_NO_FINGER) != 0 -> {
                binding.tvSpo2Status.text = getString(R.string.chip_no_finger)
                applyPillStyle(binding.tvSpo2Status, PillTone.WARN)
            }
            packet.spo2Percent != null -> {
                binding.tvSpo2Status.text = getString(R.string.chip_valid)
                applyPillStyle(binding.tvSpo2Status, PillTone.OK)
            }
            else -> {
                binding.tvSpo2Status.text = getString(R.string.chip_measuring)
                applyPillStyle(binding.tvSpo2Status, PillTone.INFO)
            }
        }

        // 4. Broadcast Packet Card
        val deviceName = packet.deviceName.ifBlank { BlePacketDecoder.TARGET_DEVICE_NAME }
        binding.tvDeviceInfo.text = String.format(Locale.US, "%s · ID 0x%02X", deviceName, packet.deviceId)
        binding.tvDeviceAddress.text = packet.deviceAddress.ifBlank { getString(R.string.placeholder_dash) }
        binding.tvRssi.text = "${packet.rssi} dBm"
        binding.tvSeq.text = packet.seq.toString()
        binding.tvLastUpdate.text = timeFormatter.format(Date(packet.timestampMs))

        val statusHex = String.format(Locale.US, "0x%02X", packet.status)
        binding.tvStatusFlags.text = if (packet.statusFlags.isEmpty()) {
            statusHex
        } else {
            val labels = packet.statusFlags.joinToString(" · ") { it.label }
            "$labels ($statusHex)"
        }
        binding.tvRawHex.text = packet.rawHex
    }

    private fun renderStability(snapshot: StabilitySnapshot) {
        binding.tvAdvInterval.text = snapshot.avgAdvIntervalMs?.let {
            "~${it} ms"
        } ?: getString(R.string.placeholder_ms)

        binding.tvSampleInterval.text = snapshot.avgSampleIntervalMs?.let {
            "~${it} ms"
        } ?: getString(R.string.placeholder_ms)

        binding.tvTotalPackets.text = snapshot.totalPackets.toString()
        binding.tvMissedSeq.text = snapshot.missedSeqCount.toString()
        binding.tvStabilityPercent.text = snapshot.stabilityPercent?.let {
            String.format(Locale.US, "%.1f%%", it)
        } ?: getString(R.string.placeholder_percent)
    }

    private fun resetDisplay() {
        stabilityTracker.reset()

        binding.tvTempValue.text = getString(R.string.placeholder_temp)
        binding.tvTempStatus.text = getString(R.string.chip_waiting)
        applyPillStyle(binding.tvTempStatus, PillTone.NEUTRAL)

        binding.tvHrValue.text = getString(R.string.placeholder_hr)
        binding.tvHrStatus.text = getString(R.string.chip_waiting)
        applyPillStyle(binding.tvHrStatus, PillTone.NEUTRAL)

        binding.tvSpo2Value.text = getString(R.string.placeholder_spo2)
        binding.tvSpo2Status.text = getString(R.string.chip_waiting)
        applyPillStyle(binding.tvSpo2Status, PillTone.NEUTRAL)

        binding.tvDeviceInfo.text = getString(R.string.placeholder_dash)
        binding.tvDeviceAddress.text = getString(R.string.placeholder_dash)
        binding.tvRssi.text = getString(R.string.placeholder_rssi)
        binding.tvSeq.text = getString(R.string.placeholder_dash)
        binding.tvLastUpdate.text = getString(R.string.placeholder_time)
        binding.tvStatusFlags.text = getString(R.string.placeholder_flags)
        binding.tvRawHex.text = getString(R.string.placeholder_dash)

        renderStability(stabilityTracker.snapshot())
    }

    private fun showNotice(message: String) {
        binding.tvNoticeBar.text = message
        binding.tvNoticeBar.visibility = View.VISIBLE
    }

    private fun hideNotice() {
        binding.tvNoticeBar.text = ""
        binding.tvNoticeBar.visibility = View.GONE
    }

    private fun applyPillStyle(view: TextView, tone: PillTone) {
        val (bgRes, textColorRes) = when (tone) {
            PillTone.OK -> R.drawable.bg_pill_ok to R.color.status_ok_text
            PillTone.WARN -> R.drawable.bg_pill_warn to R.color.status_warn_text
            PillTone.ERROR -> R.drawable.bg_pill_error to R.color.status_error_text
            PillTone.INFO -> R.drawable.bg_pill_info to R.color.status_info_text
            PillTone.NEUTRAL -> R.drawable.bg_pill_neutral to R.color.status_neutral_text
        }
        view.setBackgroundResource(bgRes)
        view.setTextColor(ContextCompat.getColor(this, textColorRes))
    }

    private enum class PillTone {
        OK, WARN, ERROR, INFO, NEUTRAL
    }
}
