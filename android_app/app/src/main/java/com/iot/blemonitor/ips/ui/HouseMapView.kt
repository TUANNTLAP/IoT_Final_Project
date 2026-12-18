package com.iot.blemonitor.ips.ui

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.DashPathEffect
import android.graphics.Paint
import android.graphics.Path
import android.graphics.Typeface
import android.util.AttributeSet
import android.view.MotionEvent
import android.view.View
import androidx.core.content.ContextCompat
import com.iot.blemonitor.R
import com.iot.blemonitor.ips.core.AnchorView
import com.iot.blemonitor.ips.core.HouseMap
import com.iot.blemonitor.ips.core.PositionEstimate
import kotlin.math.hypot
import kotlin.math.min

/**
 * Bản đồ nhà vẽ theo tỉ lệ: lưới ô, phòng tô màu, 3 trạm neo (hình thoi) kèm vòng khoảng cách dᵢ,
 * người dùng (chấm xanh + vòng sai số) và ô hiện tại được viền đậm.
 * Gốc (0, 0) ở góc trên bên trái, x sang phải, y xuống dưới.
 */
class HouseMapView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null,
) : View(context, attrs) {

    /** Chạm vào một trạm (nodeId). */
    var onAnchorTap: ((Int) -> Unit)? = null

    /** Chạm vào chỗ trống trên bản đồ (mét) – dùng cho chế độ mô phỏng. */
    var onMapTap: ((Double, Double) -> Unit)? = null

    private var map: HouseMap = HouseMap.default()
    private var anchors: List<AnchorView> = emptyList()
    private var position: PositionEstimate? = null
    private var simTruth: Pair<Double, Double>? = null

    private val dp = resources.displayMetrics.density
    private val margin = 18 * dp

    private val gridPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = ContextCompat.getColor(context, R.color.border_subtle)
        strokeWidth = 1 * dp
    }
    private val borderPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        color = ContextCompat.getColor(context, R.color.border_strong)
        strokeWidth = 1.5f * dp
    }
    private val roomFill = Paint(Paint.ANTI_ALIAS_FLAG)
    private val roomStroke = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        strokeWidth = 1.5f * dp
    }
    private val roomText = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = ContextCompat.getColor(context, R.color.text_primary)
        textSize = 14 * dp
        typeface = Typeface.DEFAULT_BOLD
        textAlign = Paint.Align.CENTER
    }
    private val anchorPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = ContextCompat.getColor(context, R.color.text_primary)
    }
    private val anchorLostPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = ContextCompat.getColor(context, R.color.text_muted)
    }
    private val anchorLabel = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = ContextCompat.getColor(context, R.color.text_primary)
        textSize = 12 * dp
        typeface = Typeface.DEFAULT_BOLD
        textAlign = Paint.Align.CENTER
    }
    private val rangePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        color = ContextCompat.getColor(context, R.color.accent_primary)
        alpha = 110
        strokeWidth = 1.2f * dp
        pathEffect = DashPathEffect(floatArrayOf(6 * dp, 5 * dp), 0f)
    }
    private val userPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = ContextCompat.getColor(context, R.color.accent_primary)
    }
    private val userRingFill = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = ContextCompat.getColor(context, R.color.accent_primary)
        alpha = 40
    }
    private val userRingStroke = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        color = ContextCompat.getColor(context, R.color.accent_primary)
        strokeWidth = 1.5f * dp
    }
    private val cellPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        color = ContextCompat.getColor(context, R.color.accent_primary)
        strokeWidth = 2.5f * dp
    }
    private val truthPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        color = ContextCompat.getColor(context, R.color.status_warn_text)
        strokeWidth = 2 * dp
    }
    private val diamond = Path()

    init {
        isClickable = true
        contentDescription = context.getString(R.string.indoor_title)
    }

    fun setMap(newMap: HouseMap) {
        map = newMap
        requestLayout()
        invalidate()
    }

    fun setState(newAnchors: List<AnchorView>, newPosition: PositionEstimate?, truth: Pair<Double, Double>? = null) {
        anchors = newAnchors
        position = newPosition
        simTruth = truth
        invalidate()
    }

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        val w = MeasureSpec.getSize(widthMeasureSpec)
        val innerW = w - paddingLeft - paddingRight - 2 * margin
        val ratio = if (map.widthM > 0) map.heightM / map.widthM else 1.0
        val h = (innerW * ratio + 2 * margin + paddingTop + paddingBottom).toInt()
        setMeasuredDimension(w, resolveSize(h, heightMeasureSpec))
    }

    private val ox get() = paddingLeft + margin
    private val oy get() = paddingTop + margin
    private val scale: Float
        get() {
            val w = width - paddingLeft - paddingRight - 2 * margin
            val h = height - paddingTop - paddingBottom - 2 * margin
            return min(w / map.widthM.toFloat(), h / map.heightM.toFloat()).coerceAtLeast(1f)
        }

    private fun sx(xM: Double) = ox + (xM * scale).toFloat()
    private fun sy(yM: Double) = oy + (yM * scale).toFloat()

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val s = scale
        val cell = (map.cellSizeM * s).toFloat()
        val rightPx = sx(map.widthM)
        val bottomPx = sy(map.heightM)

        // Phòng
        for (room in map.rooms) {
            val c = parseColor(room.colorHex)
            roomFill.color = c
            roomFill.alpha = 45
            roomStroke.color = c
            for (r in room.rects) {
                val l = ox + r.xMin * cell
                val t = oy + r.yMin * cell
                val rr = ox + (r.xMax + 1) * cell
                val b = oy + (r.yMax + 1) * cell
                canvas.drawRect(l, t, rr, b, roomFill)
                canvas.drawRect(l, t, rr, b, roomStroke)
            }
        }
        // Lưới
        for (i in 1 until map.cols) canvas.drawLine(ox + i * cell, oy, ox + i * cell, bottomPx, gridPaint)
        for (j in 1 until map.rows) canvas.drawLine(ox, oy + j * cell, rightPx, oy + j * cell, gridPaint)
        canvas.drawRect(ox, oy, rightPx, bottomPx, borderPaint)
        // Tên phòng ở giữa hình chữ nhật đầu tiên
        for (room in map.rooms) {
            val r = room.rects.firstOrNull() ?: continue
            val cx = ox + (r.xMin + r.xMax + 1) * cell / 2
            val cy = oy + (r.yMin + r.yMax + 1) * cell / 2
            canvas.drawText(room.name, cx, cy + roomText.textSize / 3, roomText)
        }

        // Ô hiện tại
        position?.let { p ->
            val l = ox + p.cell.x * cell
            val t = oy + p.cell.y * cell
            canvas.drawRect(l, t, l + cell, t + cell, cellPaint)
        }

        // Vòng khoảng cách và trạm neo
        for (a in anchors) {
            val ax = sx(a.xM)
            val ay = sy(a.yM)
            a.distanceM?.let { canvas.drawCircle(ax, ay, (it * s).toFloat(), rangePaint) }
            val r = 8 * dp
            diamond.reset()
            diamond.moveTo(ax, ay - r)
            diamond.lineTo(ax + r, ay)
            diamond.lineTo(ax, ay + r)
            diamond.lineTo(ax - r, ay)
            diamond.close()
            canvas.drawPath(diamond, if (a.active) anchorPaint else anchorLostPaint)
            val labelY = if (ay - r - 4 * dp - anchorLabel.textSize < 0) ay + r + anchorLabel.textSize + 2 * dp else ay - r - 4 * dp
            canvas.drawText("N${a.nodeId}", ax, labelY, anchorLabel)
        }

        // Vị trí thật (chế độ mô phỏng)
        simTruth?.let { (x, y) ->
            val tx = sx(x)
            val ty = sy(y)
            val k = 7 * dp
            canvas.drawLine(tx - k, ty - k, tx + k, ty + k, truthPaint)
            canvas.drawLine(tx - k, ty + k, tx + k, ty - k, truthPaint)
        }

        // Người dùng
        position?.let { p ->
            val ux = sx(p.xM)
            val uy = sy(p.yM)
            val ring = (p.errorM * s).toFloat()
            canvas.drawCircle(ux, uy, ring, userRingFill)
            canvas.drawCircle(ux, uy, ring, userRingStroke)
            canvas.drawCircle(ux, uy, 7 * dp, userPaint)
        }
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> return true
            MotionEvent.ACTION_UP -> {
                val hit = anchors.minByOrNull { hypot(sx(it.xM) - event.x, sy(it.yM) - event.y) }
                if (hit != null && hypot(sx(hit.xM) - event.x, sy(hit.yM) - event.y) < 28 * dp) {
                    onAnchorTap?.invoke(hit.nodeId)
                } else {
                    val xM = ((event.x - ox) / scale).toDouble().coerceIn(0.0, map.widthM)
                    val yM = ((event.y - oy) / scale).toDouble().coerceIn(0.0, map.heightM)
                    onMapTap?.invoke(xM, yM)
                }
                performClick()
                return true
            }
        }
        return super.onTouchEvent(event)
    }

    override fun performClick(): Boolean = super.performClick()

    private fun parseColor(hex: String): Int = try {
        Color.parseColor(hex)
    } catch (_: IllegalArgumentException) {
        Color.GRAY
    }
}
