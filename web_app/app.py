"""FastAPI backend cho IoT Monitor: nhận BLE quảng bá, đồng bộ Supabase và đẩy SSE lên Web."""

from __future__ import annotations

import asyncio
import json
import os
from contextlib import asynccontextmanager
from pathlib import Path
from typing import Any

from dotenv import load_dotenv
from fastapi import FastAPI, Query, Request
from fastapi.responses import FileResponse, StreamingResponse
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel

from ble_scanner import BleManager
from db_store import DataStore

BASE_DIR = Path(__file__).resolve().parent
STATIC_DIR = BASE_DIR / "static"

load_dotenv(BASE_DIR / ".env")


class MockToggleRequest(BaseModel):
    enabled: bool = True


subscribers: set[asyncio.Queue[str]] = set()
shutdown_event = asyncio.Event()

db = DataStore()


def _broadcast_event(payload: dict[str, Any]) -> None:
    if not subscribers:
        return
    message = f"data: {json.dumps(payload, ensure_ascii=False)}\n\n"
    for queue in list(subscribers):
        if queue.full():
            try:
                queue.get_nowait()
            except asyncio.QueueEmpty:
                pass
        try:
            queue.put_nowait(message)
        except asyncio.QueueFull:
            pass


def _build_status_payload() -> dict[str, Any]:
    ble_status = ble.status_dict()
    return {
        "ble_mode": ble_status["mode"],
        "ble_error": ble_status["last_error"],
        "target_device_name": ble_status["target_device_name"],
        "packets_received": ble_status["packets_received"],
        "saved_count": ble_status["saved_count"],
        "latest_packet": ble_status["latest_packet"],
        "db_mode": db.mode,
        "db_online": db.online,
        "db_error": db.last_error,
        "pending_sync": db.pending_count,
    }


async def _on_ble_packet(packet: dict[str, Any], is_new: bool) -> None:
    if is_new:
        await db.save_measurement(packet)
    _broadcast_event(
        {
            "type": "packet",
            "packet": packet,
            "saved": is_new,
            "db_mode": db.mode,
            "db_online": db.online,
            "db_error": db.last_error,
            "pending_sync": db.pending_count,
            "packets_received": ble.packets_received,
            "saved_count": ble.saved_count,
        }
    )


ble = BleManager(
    target_device_name=os.getenv("BLE_DEVICE_NAME", "IOT-N01"),
    on_packet=_on_ble_packet,
)


async def _retry_sync_loop() -> None:
    while not shutdown_event.is_set():
        try:
            await asyncio.wait_for(shutdown_event.wait(), timeout=5.0)
            break
        except asyncio.TimeoutError:
            pass

        if db.pending_count > 0:
            flushed = await db.flush_retry_queue()
            if flushed > 0:
                _broadcast_event({"type": "status", **_build_status_payload()})


@asynccontextmanager
async def lifespan(_app: FastAPI):
    shutdown_event.clear()
    await db.init()
    retry_task = asyncio.create_task(_retry_sync_loop())
    await ble.start_ble()
    try:
        yield
    finally:
        shutdown_event.set()
        await ble.stop()
        retry_task.cancel()
        try:
            await retry_task
        except asyncio.CancelledError:
            pass
        await db.close()


app = FastAPI(title="IoT Monitor - Câu 1", lifespan=lifespan)
app.mount("/static", StaticFiles(directory=STATIC_DIR), name="static")


@app.get("/")
async def index() -> FileResponse:
    return FileResponse(STATIC_DIR / "index.html")


@app.get("/api/status")
async def get_status() -> dict[str, Any]:
    return _build_status_payload()


@app.post("/api/scanner/start")
async def start_scanner() -> dict[str, Any]:
    await ble.start_ble()
    status = _build_status_payload()
    _broadcast_event({"type": "status", **status})
    return status


@app.post("/api/scanner/stop")
async def stop_scanner() -> dict[str, Any]:
    await ble.stop()
    status = _build_status_payload()
    _broadcast_event({"type": "status", **status})
    return status


@app.post("/api/scanner/mock")
async def toggle_mock(body: MockToggleRequest) -> dict[str, Any]:
    if body.enabled:
        await ble.start_mock()
    else:
        await ble.stop()
    status = _build_status_payload()
    _broadcast_event({"type": "status", **status})
    return status


@app.get("/api/history")
async def get_history(
    minutes: int = Query(15, ge=0, le=10080),
    limit: int = Query(300, ge=1, le=2000),
) -> dict[str, Any]:
    items = await db.get_history(minutes=minutes, limit=limit)
    return {
        "items": items,
        "minutes": minutes,
        "db_mode": db.mode,
        "db_online": db.online,
        "db_error": db.last_error,
    }


@app.get("/api/analytics")
async def get_analytics(
    minutes: int = Query(15, ge=0, le=10080),
) -> dict[str, Any]:
    analytics = await db.get_analytics(minutes=minutes)
    return {
        **analytics,
        "minutes": minutes,
        "db_mode": db.mode,
        "db_online": db.online,
        "db_error": db.last_error,
    }


@app.get("/api/stream")
async def stream_events(request: Request) -> StreamingResponse:
    queue: asyncio.Queue[str] = asyncio.Queue(maxsize=100)
    subscribers.add(queue)

    async def event_generator():
        try:
            init_payload = {"type": "status", **_build_status_payload()}
            yield f"data: {json.dumps(init_payload, ensure_ascii=False)}\n\n"

            while not shutdown_event.is_set():
                if await request.is_disconnected():
                    break
                try:
                    msg = await asyncio.wait_for(queue.get(), timeout=15.0)
                    yield msg
                except asyncio.TimeoutError:
                    yield ": keepalive\n\n"
        finally:
            subscribers.discard(queue)

    return StreamingResponse(
        event_generator(),
        media_type="text/event-stream",
        headers={
            "Cache-Control": "no-cache",
            "Connection": "keep-alive",
            "X-Accel-Buffering": "no",
        },
    )


if __name__ == "__main__":
    import uvicorn

    port = int(os.getenv("PORT", "8000"))
    uvicorn.run("app:app", host="127.0.0.1", port=port, reload=False)
