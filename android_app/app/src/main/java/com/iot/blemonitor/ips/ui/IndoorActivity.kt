package com.iot.blemonitor.ips.ui

import android.content.Intent
import android.content.res.ColorStateList
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.view.View
import android.view.WindowManager
import android.widget.Toast
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.content.ContextCompat
import androidx.core.view.ViewCompat
import androidx.core.view.WindowInsetsCompat
import com.iot.blemonitor.BleScannerController
import com.iot.blemonitor.R
import com.iot.blemonitor.databinding.ActivityIndoorBinding
import com.iot.blemonitor.databinding.ItemStationBinding
import com.iot.blemonitor.ips.core.Confidence
import com.iot.blemonitor.ips.core.IpsEngine
import com.iot.blemonitor.ips.core.IpsPacketDecoder
import com.iot.blemonitor.ips.core.IpsSnapshot
import com.iot.blemonitor.ips.core.NSource
import com.iot.blemonitor.ips.core.SimAnchor
import com.iot.blemonitor.ips.core.SyntheticRssi
import com.iot.blemonitor.ips.data.CsvLogger
import com.iot.blemonitor.ips.data.IpsConfigStore

/**
 * Màn hình định vị (Câu 2): quét 3 trạm neo, tính vị trí mỗi 500 ms,
 * hiển thị phòng, bản đồ và dữ liệu cảm biến tại từng trạm.
 */
class IndoorActivity : AppCompatActivity() {

    private lateinit var binding: ActivityIndoorBinding
    private lateinit var store: IpsConfigStore
    private lateinit var engine: IpsEngine
    private lateinit var scanner: BleScannerController
    private lateinit var logger: CsvLogger
    private val handler = Handler(Looper.getMainLooper())

    /** Người dùng muốn quét (giữ qua onPause/onResume). */
    private var wantRunning = false
    private var simulation = false
    private var simActive = false
    private var sim: SyntheticRssi? = null
    private var simTruth: Pair<Double, Double> = 1.5 to 1.5

    private val stationCards: List<ItemStationBinding>
        get() = listOf(binding.station1, binding.station2, binding.station3)

    private val permissionLauncher = registerForActivityResult(
        ActivityResultContracts.RequestMultiplePermissions()
    ) { results ->
        if (results.values.all { it }) {
            hideNotice()
            startRunning()
        } else {
            showNotice(getString(R.string.notice_permission_denied))
        }
    }

    private val tickRunnable = object : Runnable {
        override fun run() {
            val snapshot = engine.tick(SystemClock.elapsedRealtime())
            render(snapshot)
            if (logger.isLogging) logger.append(snapshot, System.currentTimeMillis())
            handler.postDelayed(this, engine.currentConfig().tickMs)
        }
    }

    /** Chế độ mô phỏng: 10 gói/s mỗi trạm, giống chu kỳ quảng bá 100 ms của firmware. */
    private val simRunnable = object : Runnable {
        override fun run() {
            val s = sim ?: return
            val now = SystemClock.elapsedRealtime()
            for (p in s.generate(simTruth.first, simTruth.second)) {
                val packet = IpsPacketDecoder.decode(p.payload) ?: continue
                engine.onPacket(packet, p.rssiDbm, now, "IPS-N${p.nodeId}")
            }
            handler.postDelayed(this, 100)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        binding = ActivityIndoorBinding.inflate(layoutInflater)
        setContentView(binding.root)

        ViewCompat.setOnApplyWindowInsetsListener(binding.scrollRoot) { view, insets ->
            val bars = insets.getInsets(WindowInsetsCompat.Type.systemBars())
            view.setPadding(bars.left, bars.top, bars.right, bars.bottom)
            insets
        }

        store = IpsConfigStore(this)
        engine = IpsEngine(store.loadConfig(), store.loadMap())
        logger = CsvLogger(this)

        scanner = BleScannerController(
            context = this,
            onPacket = { /* Gói Câu 1: không dùng ở màn hình này */ },
            onStateChanged = { isScanning, error ->
                runOnUiThread {
                    renderScanState()
                    if (!error.isNullOrBlank()) showNotice(error)
                    else if (isScanning) hideNotice()
                }
            },
            onRawPacket = { raw ->
                val packet = IpsPacketDecoder.decode(raw.payload)
                if (packet != null) {
                    engine.onPacket(packet, raw.rssi, raw.elapsedRealtimeMs, raw.deviceName)
                }
            },
        )

        binding.btnScanToggle.setOnClickListener {
            if (isRunning()) {
                wantRunning = false
                stopRunning()
            } else if (simulation || BlePermissions.granted(this)) {
                hideNotice()
                startRunning()
            } else {
                permissionLauncher.launch(BlePermissions.required())
            }
        }
        binding.btnCalibration.setOnClickListener {
            startActivity(Intent(this, CalibrationActivity::class.java))
        }
        binding.btnLog.setOnClickListener { toggleLog() }

        binding.houseMapView.onAnchorTap = { nodeId ->
            stationCards.getOrNull(nodeId - 1)?.let { card ->
                binding.scrollRoot.smoothScrollTo(0, card.root.top)
            }
        }
        binding.houseMapView.onMapTap = { x, y ->
            if (simulation) simTruth = x to y
        }

        render(engine.tick(SystemClock.elapsedRealtime()))
    }

    override fun onResume() {
        super.onResume()
        // Nạp lại cấu hình: màn hình Hiệu chuẩn có thể đã thay đổi
        engine.updateConfig(store.loadConfig())
        val map = store.loadMap()
        engine.updateMap(map)
        binding.houseMapView.setMap(map)

        val newSim = store.simulationEnabled && isDebuggable()
        if (newSim != simulation) {
            stopRunning()
            engine.reset()
            simulation = newSim
        }
        sim = if (simulation) SyntheticRssi(anchors = simAnchors(), sigmaDb = 4.0, seed = System.nanoTime()) else null
        binding.tvSimHint.visibility = if (simulation) View.VISIBLE else View.GONE

        handler.post(tickRunnable)
        if (wantRunning) startRunning()
        renderScanState()
    }

    override fun onPause() {
        handler.removeCallbacks(tickRunnable)
        stopRunning(keepWish = true)
        super.onPause()
    }

    override fun onDestroy() {
        logger.stop()
        scanner.stopScan()
        super.onDestroy()
    }

    // ------------------------------------------------------------ chạy / dừng
    private fun isRunning(): Boolean = if (simulation) simActive else scanner.isScanning

    private fun startRunning() {
        wantRunning = true
        if (simulation) {
            handler.removeCallbacks(simRunnable)
            handler.post(simRunnable)
            simActive = true
        } else if (!scanner.isScanning) {
            scanner.startScan()
        }
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        renderScanState()
    }

    private fun stopRunning(keepWish: Boolean = false) {
        if (!keepWish) wantRunning = false
        handler.removeCallbacks(simRunnable)
        simActive = false
        scanner.stopScan()
        window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        renderScanState()
    }

    /** Trạm giả lập dùng tọa độ mặc định của firmware (N1, N2, N3). */
    private fun simAnchors(): List<SimAnchor> = SyntheticRssi.DEFAULT_ANCHORS

    private fun toggleLog() {
        if (logger.isLogging) {
            val rows = logger.rows
            val path = logger.displayPath.orEmpty()
            logger.stop()
            binding.btnLog.text = getString(R.string.btn_log_start)
            Toast.makeText(this, getString(R.string.log_stopped, rows, path), Toast.LENGTH_LONG).show()
        } else {
            val error = logger.start()
            if (error != null) {
                showNotice(error)
            } else {
                binding.btnLog.text = getString(R.string.btn_log_stop)
                Toast.makeText(this, getString(R.string.log_started, logger.displayPath.orEmpty()), Toast.LENGTH_SHORT).show()
            }
        }
    }

    // ------------------------------------------------------------ hiển thị
    private fun renderScanState() {
        val running = isRunning()
        when {
            running && simulation -> {
                binding.tvScanStatus.text = getString(R.string.status_simulating)
                binding.tvScanStatus.applyPill(PillTone.INFO)
            }
            running -> {
                binding.tvScanStatus.text = getString(R.string.status_scanning)
                binding.tvScanStatus.applyPill(PillTone.OK)
            }
            else -> {
                binding.tvScanStatus.text = getString(R.string.status_stopped)
                binding.tvScanStatus.applyPill(PillTone.NEUTRAL)
            }
        }
        binding.btnScanToggle.text = getString(if (running) R.string.btn_stop_scan else R.string.btn_start_scan)
        binding.btnScanToggle.backgroundTintList = ColorStateList.valueOf(
            ContextCompat.getColor(this, if (running) R.color.btn_stop_bg else R.color.accent_primary)
        )
    }

    private fun render(s: IpsSnapshot) {
        val sourceText = getString(
            when (s.nSource) {
                NSource.AUTO -> R.string.n_source_auto
                NSource.MANUAL -> R.string.n_source_manual
                NSource.DEFAULT -> R.string.n_source_default
            }
        )
        binding.tvSummary.text = getString(
            R.string.summary_anchors,
            s.activeCount,
            maxOf(EXPECTED_ANCHORS, s.anchors.size),
            Fmt.d1(s.nUsed),
            sourceText,
        )

        val (confText, tone) = when (s.confidence) {
            Confidence.HIGH -> R.string.confidence_high to PillTone.OK
            Confidence.LOW -> R.string.confidence_low to PillTone.WARN
            Confidence.NEAR_ANCHOR -> R.string.confidence_near to PillTone.INFO
            Confidence.NONE -> R.string.confidence_none to PillTone.NEUTRAL
        }
        binding.tvConfidence.text = getString(confText)
        binding.tvConfidence.applyPill(tone)

        val p = s.position
        if (p == null) {
            binding.tvRoomName.text = getString(R.string.room_unknown)
            binding.tvRoomDetail.text = getString(R.string.room_detail_none)
        } else {
            binding.tvRoomName.text = p.roomName ?: getString(R.string.room_corridor)
            binding.tvRoomDetail.text = getString(
                R.string.room_detail,
                p.cell.x,
                p.cell.y,
                Fmt.d1(p.xM),
                Fmt.d1(p.yM),
                Fmt.d1(p.errorM),
            )
        }

        binding.houseMapView.setState(s.anchors, p, if (simulation) simTruth else null)

        stationCards.forEachIndexed { i, card ->
            val nodeId = i + 1
            StationCardBinder.bind(card, nodeId, s.anchors.firstOrNull { it.nodeId == nodeId })
        }
    }

    private fun showNotice(message: String) {
        binding.tvNoticeBar.text = message
        binding.tvNoticeBar.visibility = View.VISIBLE
    }

    private fun hideNotice() {
        binding.tvNoticeBar.text = ""
        binding.tvNoticeBar.visibility = View.GONE
    }

    companion object {
        private const val EXPECTED_ANCHORS = 3
    }
}
