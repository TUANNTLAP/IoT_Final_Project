package com.iot.blemonitor.ips.ui

import android.content.Context
import com.iot.blemonitor.R
import com.iot.blemonitor.databinding.ItemStationBinding
import com.iot.blemonitor.ips.core.AnchorView

/** Đổ dữ liệu một trạm neo vào thẻ trạm (item_station.xml). */
object StationCardBinder {

    fun bind(b: ItemStationBinding, nodeId: Int, a: AnchorView?) {
        val ctx = b.root.context
        b.tvStationName.text = a?.deviceName ?: ctx.getString(R.string.station_waiting_name, nodeId)
        b.tvStationRoom.text = a?.roomName ?: ""

        if (a == null) {
            b.tvStationState.text = ctx.getString(R.string.station_state_none)
            b.tvStationState.applyPill(PillTone.NEUTRAL)
            b.tvStationSignal.text = ctx.getString(R.string.station_signal_none)
            b.tvStationPos.text = ""
            setTile(b.tvTcValue, b.tvTcNote, null, "")
            setTile(b.tvHrValue, b.tvHrNote, null, "")
            setTile(b.tvSpo2Value, b.tvSpo2Note, null, "")
            setTile(b.tvChipValue, b.tvChipNote, null, "")
            return
        }

        if (a.active) {
            b.tvStationState.text = ctx.getString(R.string.station_state_active)
            b.tvStationState.applyPill(PillTone.OK)
        } else {
            b.tvStationState.text = ctx.getString(R.string.station_state_lost)
            b.tvStationState.applyPill(PillTone.ERROR)
        }

        val dash = ctx.getString(R.string.value_dash)
        b.tvStationSignal.text = ctx.getString(
            R.string.station_signal,
            a.rawRssiDbm,
            a.filteredRssiDbm?.let { Fmt.d1(it) } ?: dash,
            a.distanceM?.let { Fmt.d1(it) } ?: dash,
            Fmt.d1(a.ageMs / 1000.0),
        )
        b.tvStationPos.text = ctx.getString(
            R.string.station_pos,
            Fmt.d2(a.xM),
            Fmt.d2(a.yM),
            a.ref1mDbm,
            a.packet.txPowerDbm,
            a.packetCount,
        )

        val p = a.packet
        // Nhiệt độ cặp nhiệt K (MAX6675)
        when {
            p.tcOk && p.tcTempC != null ->
                setTile(b.tvTcValue, b.tvTcNote, Fmt.d2(p.tcTempC) + " °C", note(ctx, R.string.note_ok))
            p.tcOpen -> setTile(b.tvTcValue, b.tvTcNote, null, note(ctx, R.string.note_open))
            p.tcError -> setTile(b.tvTcValue, b.tvTcNote, null, note(ctx, R.string.note_not_installed))
            else -> setTile(b.tvTcValue, b.tvTcNote, null, note(ctx, R.string.note_measuring))
        }
        // Nhịp tim + SpO2 (MAX30102)
        val ppgNote = when {
            p.ppgError -> note(ctx, R.string.note_not_installed)
            p.noFinger -> note(ctx, R.string.note_no_finger)
            else -> note(ctx, R.string.note_measuring)
        }
        if (p.ppgOk && p.heartRateBpm != null) {
            setTile(b.tvHrValue, b.tvHrNote, "${p.heartRateBpm} bpm", note(ctx, R.string.note_ok))
        } else {
            setTile(b.tvHrValue, b.tvHrNote, null, ppgNote)
        }
        if (p.ppgOk && p.spo2Percent != null) {
            setTile(b.tvSpo2Value, b.tvSpo2Note, Fmt.d1(p.spo2Percent) + " %", note(ctx, R.string.note_ok))
        } else {
            setTile(b.tvSpo2Value, b.tvSpo2Note, null, ppgNote)
        }
        // Nhiệt độ chip EFR32
        if (p.chipOk && p.chipTempC != null) {
            setTile(b.tvChipValue, b.tvChipNote, Fmt.d1(p.chipTempC) + " °C", note(ctx, R.string.note_ok))
        } else {
            setTile(b.tvChipValue, b.tvChipNote, null, note(ctx, R.string.note_error))
        }
    }

    private fun note(ctx: Context, res: Int) = ctx.getString(res)

    private fun setTile(value: android.widget.TextView, noteView: android.widget.TextView, text: String?, noteText: String) {
        value.text = text ?: value.context.getString(R.string.value_dash)
        noteView.text = noteText
    }
}
