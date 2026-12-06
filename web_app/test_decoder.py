"""Unit test cho bộ giải mã BLE và hàm phân tích cục bộ."""

import unittest

from ble_decoder import (
    STATUS_FILTER_ON,
    STATUS_PPG_OK,
    STATUS_TC_OK,
    decode_manufacturer_payload,
    encode_manufacturer_payload,
)
from db_store import compute_local_analytics


class TestBleDecoderAndAnalytics(unittest.TestCase):
    def test_readme_example_packet(self) -> None:
        # Ví dụ trong README: 01 2A 0B 3B 0B 48 CF 03
        payload = bytes.fromhex("01 2A 0B 3B 0B 48 CF 03")
        pkt = decode_manufacturer_payload(payload, device_name="IOT-N01", rssi=-55)
        self.assertIsNotNone(pkt)
        assert pkt is not None

        self.assertEqual(pkt["device_id"], 1)
        self.assertEqual(pkt["seq"], 42)
        self.assertEqual(pkt["status"], 0x0B)
        self.assertEqual(pkt["tc_temp"], 28.75)
        self.assertEqual(pkt["heart_rate"], 72)
        self.assertEqual(pkt["spo2"], 97.5)
        self.assertEqual(pkt["rssi"], -55)
        self.assertEqual(pkt["raw_hex"], "FF 02 01 2A 0B 3B 0B 48 CF 03")

        codes = {f["code"] for f in pkt["status_flags"]}
        self.assertEqual(codes, {"PPG_OK", "TC_OK", "FILTER_ON"})

    def test_no_data_sentinels(self) -> None:
        # 0x7FFF -> temp None, 0xFF -> hr None, 0xFFFF -> spo2 None
        payload = encode_manufacturer_payload(
            device_id=1,
            seq=7,
            status=0,
            tc_temp=None,
            heart_rate=None,
            spo2=None,
        )
        pkt = decode_manufacturer_payload(payload)
        self.assertIsNotNone(pkt)
        assert pkt is not None

        self.assertIsNone(pkt["tc_temp"])
        self.assertIsNone(pkt["heart_rate"])
        self.assertIsNone(pkt["spo2"])

    def test_negative_temperature_round_trip(self) -> None:
        payload = encode_manufacturer_payload(
            device_id=2,
            seq=255,
            status=STATUS_TC_OK,
            tc_temp=-5.25,
            heart_rate=None,
            spo2=None,
        )
        pkt = decode_manufacturer_payload(payload)
        self.assertIsNotNone(pkt)
        assert pkt is not None

        self.assertEqual(pkt["device_id"], 2)
        self.assertEqual(pkt["seq"], 255)
        self.assertEqual(pkt["tc_temp"], -5.25)
        self.assertIsNone(pkt["heart_rate"])
        self.assertIsNone(pkt["spo2"])

    def test_round_trip_valid_values(self) -> None:
        payload = encode_manufacturer_payload(
            device_id=1,
            seq=100,
            status=STATUS_PPG_OK | STATUS_TC_OK | STATUS_FILTER_ON,
            tc_temp=31.50,
            heart_rate=84,
            spo2=98.2,
        )
        pkt = decode_manufacturer_payload(payload)
        self.assertIsNotNone(pkt)
        assert pkt is not None
        self.assertEqual(pkt["tc_temp"], 31.50)
        self.assertEqual(pkt["heart_rate"], 84)
        self.assertEqual(pkt["spo2"], 98.2)

    def test_short_payload_returns_none(self) -> None:
        self.assertIsNone(decode_manufacturer_payload(b"\x01\x02\x03"))

    def test_compute_local_analytics(self) -> None:
        rows = [
            {
                "recorded_at": "2026-12-05T10:00:00.000Z",
                "tc_temp": 28.0,
                "heart_rate": 70,
                "spo2": 98.0,
            },
            {
                "recorded_at": "2026-12-05T10:00:01.000Z",
                "tc_temp": 30.0,
                "heart_rate": 80,
                "spo2": None,
            },
            {
                "recorded_at": "2026-12-05T10:00:02.000Z",
                "tc_temp": 32.0,
                "heart_rate": None,
                "spo2": 96.0,
            },
        ]
        res = compute_local_analytics(rows)
        self.assertEqual(res["total_samples"], 3)
        self.assertEqual(res["first_recorded_at"], "2026-12-05T10:00:00.000Z")
        self.assertEqual(res["last_recorded_at"], "2026-12-05T10:00:02.000Z")

        self.assertEqual(res["tc_temp"]["count"], 3)
        self.assertEqual(res["tc_temp"]["min"], 28.0)
        self.assertEqual(res["tc_temp"]["max"], 32.0)
        self.assertEqual(res["tc_temp"]["avg"], 30.0)
        self.assertAlmostEqual(res["tc_temp"]["stddev"], 1.63, places=2)

        self.assertEqual(res["heart_rate"]["count"], 2)
        self.assertEqual(res["heart_rate"]["min"], 70.0)
        self.assertEqual(res["heart_rate"]["max"], 80.0)
        self.assertEqual(res["heart_rate"]["avg"], 75.0)

        self.assertEqual(res["spo2"]["count"], 2)
        self.assertEqual(res["spo2"]["min"], 96.0)
        self.assertEqual(res["spo2"]["max"], 98.0)
        self.assertEqual(res["spo2"]["avg"], 97.0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
