"""Lưu trữ và phân tích dữ liệu cảm biến qua Supabase (PostgreSQL REST) hoặc bộ nhớ tạm."""

from __future__ import annotations

import math
import os
from collections import deque
from datetime import datetime, timedelta, timezone
from typing import Any

import httpx


def _parse_iso(ts: str | None) -> datetime | None:
    if not ts:
        return None
    try:
        normalized = ts.replace("Z", "+00:00")
        dt = datetime.fromisoformat(normalized)
        if dt.tzinfo is None:
            dt = dt.replace(tzinfo=timezone.utc)
        return dt
    except ValueError:
        return None


def _metric_stats(values: list[float], decimals: int) -> dict[str, Any]:
    if not values:
        return {"count": 0, "min": None, "max": None, "avg": None, "stddev": None}

    n = len(values)
    vmin = min(values)
    vmax = max(values)
    mean = sum(values) / n
    variance = sum((x - mean) ** 2 for x in values) / n if n > 1 else 0.0
    stddev = math.sqrt(variance)

    return {
        "count": n,
        "min": round(vmin, decimals),
        "max": round(vmax, decimals),
        "avg": round(mean, decimals),
        "stddev": round(stddev, decimals),
    }


def compute_local_analytics(rows: list[dict[str, Any]]) -> dict[str, Any]:
    """Tính min/max/trung bình/độ lệch chuẩn cục bộ cho danh sách bản ghi."""
    temps = [float(r["tc_temp"]) for r in rows if r.get("tc_temp") is not None]
    hrs = [float(r["heart_rate"]) for r in rows if r.get("heart_rate") is not None]
    spo2s = [float(r["spo2"]) for r in rows if r.get("spo2") is not None]

    timestamps = [r.get("recorded_at") for r in rows if r.get("recorded_at")]

    return {
        "total_samples": len(rows),
        "first_recorded_at": timestamps[0] if timestamps else None,
        "last_recorded_at": timestamps[-1] if timestamps else None,
        "tc_temp": _metric_stats(temps, 2),
        "heart_rate": _metric_stats(hrs, 1),
        "spo2": _metric_stats(spo2s, 1),
    }


class DataStore:
    """Quản lý ghi/đọc/phân tích dữ liệu với Supabase + hàng đợi thử lại + bộ nhớ tạm."""

    def __init__(self, max_memory: int = 2000, max_retry: int = 500) -> None:
        self.supabase_url = os.getenv("SUPABASE_URL", "").strip().rstrip("/")
        self.supabase_key = os.getenv("SUPABASE_KEY", "").strip()
        self.mode = "supabase" if (self.supabase_url and self.supabase_key) else "memory"

        self.online = self.mode == "memory"
        self.last_error: str | None = None

        self._memory: deque[dict[str, Any]] = deque(maxlen=max_memory)
        self._retry_queue: deque[dict[str, Any]] = deque(maxlen=max_retry)
        self._client: httpx.AsyncClient | None = None

    @property
    def pending_count(self) -> int:
        return len(self._retry_queue)

    def _headers(self) -> dict[str, str]:
        return {
            "apikey": self.supabase_key,
            "Authorization": f"Bearer {self.supabase_key}",
            "Content-Type": "application/json",
            "Prefer": "return=minimal",
        }

    @staticmethod
    def _to_db_row(packet: dict[str, Any]) -> dict[str, Any]:
        return {
            "recorded_at": packet.get("recorded_at"),
            "device_name": packet.get("device_name", "IOT-N01"),
            "device_id": packet.get("device_id", 1),
            "seq": packet.get("seq", 0),
            "status": packet.get("status", 0),
            "tc_temp": packet.get("tc_temp"),
            "heart_rate": packet.get("heart_rate"),
            "spo2": packet.get("spo2"),
            "rssi": packet.get("rssi"),
            "raw_hex": packet.get("raw_hex"),
            "source": packet.get("source", "ble"),
        }

    async def init(self) -> None:
        self._client = httpx.AsyncClient(timeout=8.0)
        if self.mode != "supabase":
            self.online = True
            self.last_error = None
            return

        try:
            resp = await self._client.get(
                f"{self.supabase_url}/rest/v1/sensor_measurements",
                params={"select": "id", "limit": "1"},
                headers=self._headers(),
            )
            if resp.status_code < 300:
                self.online = True
                self.last_error = None
            else:
                self.online = False
                self.last_error = f"Supabase HTTP {resp.status_code}: {resp.text[:160]}"
        except Exception as exc:
            self.online = False
            self.last_error = f"Không kết nối được Supabase: {exc}"

    async def close(self) -> None:
        if self.mode == "supabase" and self._retry_queue and self._client is not None:
            try:
                await self.flush_retry_queue()
            except Exception:
                pass
        if self._client is not None:
            await self._client.aclose()
            self._client = None

    async def save_measurement(self, packet: dict[str, Any]) -> bool:
        row = self._to_db_row(packet)
        self._memory.append(row)

        if self.mode != "supabase":
            self.online = True
            return True

        if self._client is None:
            self._retry_queue.append(row)
            self.online = False
            return False

        try:
            resp = await self._client.post(
                f"{self.supabase_url}/rest/v1/sensor_measurements",
                headers=self._headers(),
                json=row,
            )
            if resp.status_code < 300:
                self.online = True
                self.last_error = None
                return True

            self.online = False
            self.last_error = f"Ghi Supabase lỗi HTTP {resp.status_code}: {resp.text[:160]}"
            self._retry_queue.append(row)
            return False
        except Exception as exc:
            self.online = False
            self.last_error = f"Mất kết nối Supabase: {exc}"
            self._retry_queue.append(row)
            return False

    async def flush_retry_queue(self) -> int:
        if self.mode != "supabase" or self._client is None or not self._retry_queue:
            return 0

        flushed = 0
        while self._retry_queue:
            batch: list[dict[str, Any]] = []
            while self._retry_queue and len(batch) < 50:
                batch.append(self._retry_queue.popleft())

            try:
                resp = await self._client.post(
                    f"{self.supabase_url}/rest/v1/sensor_measurements",
                    headers=self._headers(),
                    json=batch,
                )
                if resp.status_code < 300:
                    flushed += len(batch)
                    self.online = True
                    self.last_error = None
                else:
                    # Hoàn lại hàng đợi theo đúng thứ tự
                    for item in reversed(batch):
                        self._retry_queue.appendleft(item)
                    self.online = False
                    self.last_error = f"Đồng bộ Supabase lỗi HTTP {resp.status_code}"
                    break
            except Exception as exc:
                for item in reversed(batch):
                    self._retry_queue.appendleft(item)
                self.online = False
                self.last_error = f"Mất kết nối Supabase: {exc}"
                break

        return flushed

    def _filter_memory(self, minutes: int, limit: int = 300) -> list[dict[str, Any]]:
        rows = list(self._memory)
        if minutes > 0:
            cutoff = datetime.now(timezone.utc) - timedelta(minutes=minutes)
            filtered: list[dict[str, Any]] = []
            for r in rows:
                dt = _parse_iso(r.get("recorded_at"))
                if dt is not None and dt >= cutoff:
                    filtered.append(r)
            rows = filtered

        if limit > 0 and len(rows) > limit:
            rows = rows[-limit:]
        return rows

    async def get_history(self, minutes: int = 15, limit: int = 300) -> list[dict[str, Any]]:
        if self.mode != "supabase" or self._client is None:
            return self._filter_memory(minutes=minutes, limit=limit)

        params: dict[str, str] = {
            "select": "recorded_at,device_name,device_id,seq,status,tc_temp,heart_rate,spo2,rssi,raw_hex,source",
            "order": "recorded_at.desc",
            "limit": str(max(1, limit)),
        }
        if minutes > 0:
            cutoff_iso = (
                (datetime.now(timezone.utc) - timedelta(minutes=minutes))
                .isoformat(timespec="milliseconds")
                .replace("+00:00", "Z")
            )
            params["recorded_at"] = f"gte.{cutoff_iso}"

        try:
            resp = await self._client.get(
                f"{self.supabase_url}/rest/v1/sensor_measurements",
                headers=self._headers(),
                params=params,
            )
            if resp.status_code < 300:
                self.online = True
                self.last_error = None
                items = resp.json()
                items.reverse()
                return items

            self.online = False
            self.last_error = f"Đọc lịch sử Supabase lỗi HTTP {resp.status_code}"
        except Exception as exc:
            self.online = False
            self.last_error = f"Không đọc được Supabase: {exc}"

        return self._filter_memory(minutes=minutes, limit=limit)

    async def get_analytics(self, minutes: int = 15) -> dict[str, Any]:
        if self.mode != "supabase" or self._client is None:
            rows = self._filter_memory(minutes=minutes, limit=0)
            result = compute_local_analytics(rows)
            result["engine"] = "local_memory"
            return result

        try:
            resp = await self._client.post(
                f"{self.supabase_url}/rest/v1/rpc/analyze_measurements",
                headers={
                    "apikey": self.supabase_key,
                    "Authorization": f"Bearer {self.supabase_key}",
                    "Content-Type": "application/json",
                },
                json={"minutes_back": minutes},
            )
            if resp.status_code < 300:
                data = resp.json()
                if isinstance(data, dict) and "total_samples" in data:
                    self.online = True
                    self.last_error = None
                    data["engine"] = "supabase_sql"
                    return data

            self.last_error = f"RPC analyze_measurements lỗi HTTP {resp.status_code}"
        except Exception as exc:
            self.online = False
            self.last_error = f"Không gọi được Supabase RPC: {exc}"

        rows = self._filter_memory(minutes=minutes, limit=0)
        result = compute_local_analytics(rows)
        result["engine"] = "local_fallback"
        return result
