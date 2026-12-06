"""Giải mã và mã hóa gói tin quảng bá BLE phát từ firmware EFR32xG21.

Định dạng khớp với Final_Project/ble_adv.c và Final_Project/app_config.h:
- Company ID (little-endian): 0x02FF (truyền trong gói là FF 02)
- Payload 8 byte (<BBBhBH):
  0: device_id (uint8)
  1: seq (uint8, 8 bit thấp)
  2: status (uint8 bitmask)
  3..4: tc_temp (int16, đơn vị 0.01 °C, 0x7FFF = không có)
  5: hr_bpm (uint8, bpm, 0xFF = không có)
  6..7: spo2 (uint16, đơn vị 0.1 %, 0xFFFF = không có)
"""

from __future__ import annotations

import struct
from datetime import datetime, timezone
from typing import Any

COMPANY_ID = 0x02FF

ADV_NO_DATA_TEMP = 0x7FFF
ADV_NO_DATA_HR = 0xFF
ADV_NO_DATA_SPO2 = 0xFFFF

STATUS_PPG_OK = 0x01
STATUS_TC_OK = 0x02
STATUS_NO_FINGER = 0x04
STATUS_FILTER_ON = 0x08
STATUS_PPG_ERROR = 0x10
STATUS_TC_ERROR = 0x20
STATUS_TC_OPEN = 0x40

_FLAG_DEFS = (
    (STATUS_PPG_OK, "PPG_OK", "PPG hợp lệ", "ok"),
    (STATUS_TC_OK, "TC_OK", "Nhiệt độ hợp lệ", "ok"),
    (STATUS_FILTER_ON, "FILTER_ON", "Đang lọc", "info"),
    (STATUS_NO_FINGER, "NO_FINGER", "Chưa đặt ngón tay", "warn"),
    (STATUS_TC_OPEN, "TC_OPEN", "Hở mạch cặp nhiệt", "warn"),
    (STATUS_PPG_ERROR, "PPG_ERROR", "Lỗi MAX30102", "error"),
    (STATUS_TC_ERROR, "TC_ERROR", "Lỗi MAX6675", "error"),
)

_PAYLOAD_STRUCT = struct.Struct("<BBBhBH")


def utc_now_iso() -> str:
    """Trả về chuỗi ISO8601 UTC có hậu tố Z."""
    return datetime.now(timezone.utc).isoformat(timespec="milliseconds").replace("+00:00", "Z")


def decode_status_flags(status: int) -> list[dict[str, str]]:
    """Chuyển bitmask status thành danh sách cờ trạng thái tiếng Việt."""
    flags: list[dict[str, str]] = []
    for bit, code, label, level in _FLAG_DEFS:
        if status & bit:
            flags.append({"code": code, "label": label, "level": level})
    return flags


def encode_manufacturer_payload(
    device_id: int = 1,
    seq: int = 0,
    status: int = 0,
    tc_temp: float | None = None,
    heart_rate: int | None = None,
    spo2: float | None = None,
) -> bytes:
    """Mã hóa số liệu cảm biến thành đúng 8 byte payload BLE như firmware."""
    if tc_temp is None:
        tc_raw = ADV_NO_DATA_TEMP
    else:
        tc_raw = max(-32768, min(32766, int(round(tc_temp * 100.0))))

    if heart_rate is None:
        hr_raw = ADV_NO_DATA_HR
    else:
        hr_raw = max(0, min(254, int(round(heart_rate))))

    if spo2 is None:
        spo2_raw = ADV_NO_DATA_SPO2
    else:
        spo2_raw = max(0, min(65534, int(round(spo2 * 10.0))))

    return _PAYLOAD_STRUCT.pack(
        device_id & 0xFF,
        seq & 0xFF,
        status & 0xFF,
        tc_raw,
        hr_raw,
        spo2_raw,
    )


def decode_manufacturer_payload(
    payload: bytes,
    device_name: str = "IOT-N01",
    address: str = "",
    rssi: int | None = None,
    source: str = "ble",
    recorded_at: str | None = None,
) -> dict[str, Any] | None:
    """Giải mã 8 byte Manufacturer Specific Data (sau Company ID 0x02FF)."""
    if not payload or len(payload) < _PAYLOAD_STRUCT.size:
        return None

    raw_slice = bytes(payload[: _PAYLOAD_STRUCT.size])
    device_id, seq, status, tc_raw, hr_raw, spo2_raw = _PAYLOAD_STRUCT.unpack(raw_slice)

    tc_temp = None if tc_raw == ADV_NO_DATA_TEMP else round(tc_raw / 100.0, 2)
    heart_rate = None if hr_raw == ADV_NO_DATA_HR else int(hr_raw)
    spo2 = None if spo2_raw == ADV_NO_DATA_SPO2 else round(spo2_raw / 10.0, 1)

    payload_hex = " ".join(f"{b:02X}" for b in raw_slice)
    raw_hex = f"FF 02 {payload_hex}"

    return {
        "recorded_at": recorded_at or utc_now_iso(),
        "device_name": device_name or "IOT-N01",
        "device_id": int(device_id),
        "address": address,
        "rssi": int(rssi) if rssi is not None else None,
        "seq": int(seq),
        "status": int(status),
        "status_flags": decode_status_flags(int(status)),
        "tc_temp": tc_temp,
        "heart_rate": heart_rate,
        "spo2": spo2,
        "payload_hex": payload_hex,
        "raw_hex": raw_hex,
        "source": source,
    }
