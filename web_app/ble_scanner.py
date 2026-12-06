"""Quét gói quảng bá BLE bằng bleak và bộ sinh gói giả lập để kiểm thử."""

from __future__ import annotations

import asyncio
import random
import time
from typing import Any, Awaitable, Callable

from bleak import BleakScanner

from ble_decoder import (
    COMPANY_ID,
    STATUS_FILTER_ON,
    STATUS_PPG_OK,
    STATUS_TC_OK,
    decode_manufacturer_payload,
    encode_manufacturer_payload,
)


class BleManager:
    """Quản lý quét BLE thụ động (non-connectable) và chế độ giả lập."""

    def __init__(
        self,
        target_device_name: str,
        on_packet: Callable[[dict[str, Any], bool], Awaitable[None]],
    ) -> None:
        self.target_device_name = target_device_name.strip()
        self._on_packet = on_packet

        self.mode: str = "stopped"  # "stopped" | "scanning" | "mock"
        self.last_error: str | None = None
        self.latest_packet: dict[str, Any] | None = None
        self.packets_received: int = 0
        self.saved_count: int = 0

        self._scanner: BleakScanner | None = None
        self._mock_task: asyncio.Task[None] | None = None
        self._loop: asyncio.AbstractEventLoop | None = None
        self._lock = asyncio.Lock()

        self._last_saved_key: tuple[int, int] | None = None
        self._last_saved_monotonic: float = 0.0

    def _is_new_measurement(self, packet: dict[str, Any]) -> bool:
        """Chống trùng gói quảng bá lặp lại liên tiếp cùng seq trong < 15 giây."""
        key = (int(packet["device_id"]), int(packet["seq"]))
        now = time.monotonic()
        if self._last_saved_key != key or (now - self._last_saved_monotonic) >= 15.0:
            self._last_saved_key = key
            self._last_saved_monotonic = now
            return True
        return False

    async def _handle_decoded(self, packet: dict[str, Any]) -> None:
        self.packets_received += 1
        self.latest_packet = packet
        is_new = self._is_new_measurement(packet)
        if is_new:
            self.saved_count += 1
        await self._on_packet(packet, is_new)

    def _detection_callback(self, device: Any, adv_data: Any) -> None:
        manufacturer_data = getattr(adv_data, "manufacturer_data", None) or {}
        if COMPANY_ID not in manufacturer_data:
            return

        dev_name = getattr(adv_data, "local_name", None) or getattr(device, "name", None) or ""
        if self.target_device_name:
            if not dev_name or dev_name.strip().lower() != self.target_device_name.lower():
                return

        payload = bytes(manufacturer_data[COMPANY_ID])
        rssi = getattr(adv_data, "rssi", None)
        packet = decode_manufacturer_payload(
            payload=payload,
            device_name=dev_name or self.target_device_name or "IOT-N01",
            address=getattr(device, "address", "") or "",
            rssi=rssi,
            source="ble",
        )
        if packet is None or self._loop is None:
            return

        try:
            asyncio.run_coroutine_threadsafe(self._handle_decoded(packet), self._loop)
        except RuntimeError:
            pass

    async def _stop_unlocked(self) -> None:
        if self._scanner is not None:
            try:
                await self._scanner.stop()
            except Exception:
                pass
            self._scanner = None

        if self._mock_task is not None:
            self._mock_task.cancel()
            try:
                await self._mock_task
            except asyncio.CancelledError:
                pass
            self._mock_task = None

        self.mode = "stopped"

    async def stop(self) -> None:
        async with self._lock:
            await self._stop_unlocked()

    async def start_ble(self) -> bool:
        async with self._lock:
            await self._stop_unlocked()
            self._loop = asyncio.get_running_loop()
            scanner = BleakScanner(detection_callback=self._detection_callback)
            try:
                await scanner.start()
                self._scanner = scanner
                self.mode = "scanning"
                self.last_error = None
                return True
            except Exception as exc:
                self._scanner = None
                self.mode = "stopped"
                self.last_error = (
                    f"Không thể bật quét BLE ({exc}). "
                    "Hãy kiểm tra Bluetooth trên Windows hoặc dùng chế độ Giả lập để xem thử."
                )
                return False

    async def start_mock(self) -> None:
        async with self._lock:
            await self._stop_unlocked()
            self.last_error = None
            self.mode = "mock"
            self._mock_task = asyncio.create_task(self._mock_loop())

    async def _mock_loop(self) -> None:
        seq = 0
        tc_temp = 29.5
        heart_rate = 75.0
        spo2 = 98.0

        try:
            while True:
                tc_temp = max(26.0, min(36.0, tc_temp + random.uniform(-0.25, 0.25)))
                heart_rate = max(62.0, min(95.0, heart_rate + random.uniform(-2.0, 2.0)))
                spo2 = max(95.0, min(99.5, spo2 + random.uniform(-0.3, 0.3)))

                hr_int = int(round(heart_rate))
                temp_rounded = round(tc_temp, 2)
                spo2_rounded = round(spo2, 1)
                status = STATUS_PPG_OK | STATUS_TC_OK | STATUS_FILTER_ON

                raw_payload = encode_manufacturer_payload(
                    device_id=1,
                    seq=seq,
                    status=status,
                    tc_temp=temp_rounded,
                    heart_rate=hr_int,
                    spo2=spo2_rounded,
                )
                packet = decode_manufacturer_payload(
                    payload=raw_payload,
                    device_name=self.target_device_name or "IOT-N01",
                    address="MOCK-EFR32",
                    rssi=random.randint(-66, -48),
                    source="mock",
                )
                if packet is not None:
                    await self._handle_decoded(packet)

                seq = (seq + 1) & 0xFF
                await asyncio.sleep(1.0)
        except asyncio.CancelledError:
            raise

    def status_dict(self) -> dict[str, Any]:
        return {
            "mode": self.mode,
            "target_device_name": self.target_device_name,
            "last_error": self.last_error,
            "packets_received": self.packets_received,
            "saved_count": self.saved_count,
            "latest_packet": self.latest_packet,
        }
