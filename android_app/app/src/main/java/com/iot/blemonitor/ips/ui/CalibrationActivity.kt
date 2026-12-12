package com.iot.blemonitor.ips.ui

import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.view.View
import android.widget.Toast
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.view.ViewCompat
import androidx.core.view.WindowInsetsCompat
import com.iot.blemonitor.BleScannerController
import com.iot.blemonitor.R
import com.iot.blemonitor.databinding.ActivityCalibrationBinding
import com.iot.blemonitor.ips.core.IpsConfig
import com.iot.blemonitor.ips.core.IpsEngine
import com.iot.blemonitor.ips.core.IpsPacketDecoder
import com.iot.blemonitor.ips.core.IpsSnapshot
import com.iot.blemonitor.ips.core.NMode
import com.iot.blemonitor.ips.core.NSource
import com.iot.blemonitor.ips.core.Ref1mMeter
import com.iot.blemonitor.ips.core.Ref1mResult
import com.iot.blemonitor.ips.data.IpsConfigStore

/**
 * Màn hình hiệu chuẩn: đo REF1M từng trạm, chọn hệ số n, chỉnh bộ lọc,
 * sửa bản đồ JSON và bật chế độ mô phỏng (bản debug).
 * Có bộ quét + engine riêng để xem số liệu trực tiếp khi hiệu chuẩn.
 */
class CalibrationActivity : AppCompatActivity() {

    private lateinit var binding: ActivityCalibrationBinding
    private lateinit var store: IpsConfigStore
    private lateinit var engine: IpsEngine
    private lateinit var scanner: BleScannerController
    private val handler = Handler(Looper.getMainLooper())

    private var selectedNode = 1
    private var meter: Ref1mMeter? = null
    private var lastResult: Ref1mResult? = null
    private var lastSnapshot: IpsSnapshot? = null

    private val permissionLauncher = registerForActivityResult(
        ActivityResultContracts.RequestMultiplePermissions()
    ) { results ->
        if (results.values.all { it }) {
            hideNotice()
            scanner.startScan()
        } else {
            showNotice(getString(R.string.notice_permission_denied))
        }
    }

    private val tickRunnable = object : Runnable {
        override fun run() {
            val now = SystemClock.elapsedRealtime()
            val snapshot = engine.tick(now)
            lastSnapshot = snapshot
            renderLive(snapshot)
            updateMeter(now)
            handler.postDelayed(this, 500)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        binding = ActivityCalibrationBinding.inflate(layoutInflater)
        setContentView(binding.root)

        ViewCompat.setOnApplyWindowInsetsListener(binding.scrollRoot) { view, insets ->
            val bars = insets.getInsets(WindowInsetsCompat.Type.systemBars())
            view.setPadding(bars.left, bars.top, bars.right, bars.bottom)
            insets
        }

        store = IpsConfigStore(this)
        engine = IpsEngine(store.loadConfig(), store.loadMap())

        scanner = BleScannerController(
            context = this,
            onPacket = { /* không dùng gói Câu 1 */ },
            onStateChanged = { isScanning, error ->
                runOnUiThread {
                    binding.tvScanStatus.text =
                        getString(if (isScanning) R.string.status_scanning else R.string.status_stopped)
                    binding.tvScanStatus.applyPill(if (isScanning) PillTone.OK else PillTone.NEUTRAL)
                    if (!error.isNullOrBlank()) showNotice(error)
                }
            },
            onRawPacket = { raw ->
                val packet = IpsPacketDecoder.decode(raw.payload)
                if (packet != null) {
                    engine.onPacket(packet, raw.rssi, raw.elapsedRealtimeMs, raw.deviceName)
                    runOnUiThread { meter?.add(packet.nodeId, raw.rssi, SystemClock.elapsedRealtime()) }
                }
            },
        )

        setupRef1m()
        setupParams()
        setupMap()
        setupSimulation()
    }

    override fun onResume() {
        super.onResume()
        if (BlePermissions.granted(this)) {
            scanner.startScan()
        } else {
            permissionLauncher.launch(BlePermissions.required())
        }
        handler.post(tickRunnable)
    }

    override fun onPause() {
        handler.removeCallbacks(tickRunnable)
        scanner.stopScan()
        meter?.stop()
        meter = null
        binding.progressMeasure.visibility = View.GONE
        binding.btnMeasure.isEnabled = true
        super.onPause()
    }

    // ------------------------------------------------------------ REF1M
    private fun setupRef1m() {
        binding.toggleNodes.addOnButtonCheckedListener { _, checkedId, isChecked ->
            if (!isChecked) return@addOnButtonCheckedListener
            selectedNode = when (checkedId) {
                R.id.btnNode2 -> 2
                R.id.btnNode3 -> 3
                else -> 1
            }
            lastResult = null
            binding.tvMeasureResult.text = ""
            binding.btnSaveRef.isEnabled = false
            lastSnapshot?.let { renderLive(it) }
        }
        binding.btnMeasure.setOnClickListener {
            meter = Ref1mMeter(selectedNode).also { it.start(SystemClock.elapsedRealtime()) }
            lastResult = null
            binding.btnSaveRef.isEnabled = false
            binding.btnMeasure.isEnabled = false
            binding.progressMeasure.progress = 0
            binding.progressMeasure.visibility = View.VISIBLE
        }
        binding.btnSaveRef.setOnClickListener {
            val r = lastResult ?: return@setOnClickListener
            store.setRef1mOverride(selectedNode, r.roundedDbm)
            reloadMap()
            Toast.makeText(this, getString(R.string.calib_ref_saved, r.roundedDbm, selectedNode), Toast.LENGTH_SHORT).show()
        }
        binding.btnClearRef.setOnClickListener {
            store.setRef1mOverride(selectedNode, null)
            reloadMap()
        }
    }

    private fun updateMeter(now: Long) {
        val m = meter ?: return
        binding.progressMeasure.progress = (m.progress(now) * 100).toInt()
        val samples = m.result()?.samples ?: 0
        binding.tvMeasureResult.text = getString(R.string.calib_measuring, samples)
        if (m.isDone(now)) {
            m.stop()
            meter = null
            binding.progressMeasure.visibility = View.GONE
            binding.btnMeasure.isEnabled = true
            val r = m.result()
            lastResult = r
            if (r == null) {
                binding.tvMeasureResult.text = getString(R.string.calib_ref_unknown)
            } else {
                var text = getString(R.string.calib_result, Fmt.d1(r.meanDbm), Fmt.d1(r.stdDb), r.samples)
                if (!r.reliable) text += "\n" + getString(R.string.calib_result_bad)
                binding.tvMeasureResult.text = text
                binding.btnSaveRef.isEnabled = true
            }
        }
    }

    // ------------------------------------------------------------ n + bộ lọc
    private fun setupParams() {
        fillParams(store.loadConfig())
        binding.radioNMode.setOnCheckedChangeListener { _, checkedId ->
            binding.etManualN.isEnabled = checkedId == R.id.radioManual
        }
        binding.btnSaveParams.setOnClickListener {
            val current = store.loadConfig()
            val manual = binding.radioManual.isChecked
            val n = Fmt.parse(binding.etManualN.text)
            val windowS = Fmt.parse(binding.etWindowS.text)
            val alpha = Fmt.parse(binding.etAlpha.text)
            if ((manual && (n == null || n !in 1.6..4.0)) ||
                windowS == null || windowS !in 1.0..5.0 ||
                alpha == null || alpha !in 0.1..1.0
            ) {
                Toast.makeText(this, R.string.calib_params_invalid, Toast.LENGTH_SHORT).show()
                return@setOnClickListener
            }
            val updated = current.copy(
                nMode = if (manual) NMode.MANUAL else NMode.AUTO,
                manualN = n ?: current.manualN,
                rssiWindowMs = (windowS * 1000).toLong(),
                positionAlpha = alpha,
            )
            store.saveConfig(updated)
            engine.updateConfig(store.loadConfig())
            Toast.makeText(this, R.string.calib_params_saved, Toast.LENGTH_SHORT).show()
        }
        binding.btnResetParams.setOnClickListener {
            store.resetConfig()
            val cfg = store.loadConfig()
            engine.updateConfig(cfg)
            fillParams(cfg)
        }
    }

    private fun fillParams(cfg: IpsConfig) {
        binding.radioAuto.isChecked = cfg.nMode == NMode.AUTO
        binding.radioManual.isChecked = cfg.nMode == NMode.MANUAL
        binding.etManualN.isEnabled = cfg.nMode == NMode.MANUAL
        binding.etManualN.setText(Fmt.d1(cfg.manualN))
        binding.etWindowS.setText(Fmt.d1(cfg.rssiWindowMs / 1000.0))
        binding.etAlpha.setText(Fmt.d2(cfg.positionAlpha))
    }

    // ------------------------------------------------------------ bản đồ
    private fun setupMap() {
        binding.etMapJson.setText(store.loadMapJson())
        binding.btnSaveMap.setOnClickListener {
            val errors = store.saveMapJson(binding.etMapJson.text.toString())
            if (errors.isEmpty()) {
                binding.tvMapErrors.visibility = View.GONE
                reloadMap()
                Toast.makeText(this, R.string.calib_map_saved, Toast.LENGTH_SHORT).show()
            } else {
                binding.tvMapErrors.text = errors.joinToString("\n") { "• $it" }
                binding.tvMapErrors.visibility = View.VISIBLE
            }
        }
        binding.btnReloadAssets.setOnClickListener {
            store.resetMapToAssets()
            binding.tvMapErrors.visibility = View.GONE
            reloadMap()
        }
    }

    private fun reloadMap() {
        engine.updateMap(store.loadMap())
        binding.etMapJson.setText(store.loadMapJson())
        lastSnapshot?.let { renderLive(it) }
    }

    // ------------------------------------------------------------ mô phỏng
    private fun setupSimulation() {
        if (!isDebuggable()) {
            binding.cardSimulation.visibility = View.GONE
            return
        }
        binding.cardSimulation.visibility = View.VISIBLE
        binding.switchSimulation.isChecked = store.simulationEnabled
        binding.switchSimulation.setOnCheckedChangeListener { _, checked ->
            store.simulationEnabled = checked
        }
    }

    // ------------------------------------------------------------ số liệu trực tiếp
    private fun renderLive(s: IpsSnapshot) {
        val anchor = s.anchors.firstOrNull { it.nodeId == selectedNode }
        binding.tvRefCurrent.text = if (anchor == null) {
            getString(R.string.calib_ref_unknown)
        } else {
            val overridden = engine.currentMap().anchorOverrides[selectedNode]?.ref1mDbm != null
            getString(
                R.string.calib_ref_current,
                anchor.ref1mDbm,
                getString(if (overridden) R.string.calib_ref_from_override else R.string.calib_ref_from_packet),
            )
        }

        val source = getString(
            when (s.nSource) {
                NSource.AUTO -> R.string.n_source_auto
                NSource.MANUAL -> R.string.n_source_manual
                NSource.DEFAULT -> R.string.n_source_default
            }
        )
        binding.tvNNow.text = getString(R.string.calib_n_now, Fmt.d2(s.nUsed), source)
        binding.tvPairs.text = if (s.nPairs.isEmpty()) {
            getString(R.string.calib_pairs_none)
        } else {
            s.nPairs.joinToString("\n") {
                getString(R.string.calib_pair_line, it.listener, it.sender, it.peerRssiDbm, Fmt.d1(it.distanceM), Fmt.d2(it.n))
            }
        }
    }

    private fun showNotice(message: String) {
        binding.tvNoticeBar.text = message
        binding.tvNoticeBar.visibility = View.VISIBLE
    }

    private fun hideNotice() {
        binding.tvNoticeBar.visibility = View.GONE
    }
}
