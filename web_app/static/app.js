const MAX_POINTS = 300;

const state = {
  minutes: 15,
  bleMode: "stopped",
  bleError: null,
  dbMode: "memory",
  dbOnline: true,
  pendingSync: 0,
  charts: {},
  lastAnalyticsFetch: 0,
  analyticsTimer: null,
};

const el = (id) => document.getElementById(id);

function formatClock(iso) {
  if (!iso) return "--:--:--";
  const d = new Date(iso);
  if (Number.isNaN(d.getTime())) return "--:--:--";
  return d.toLocaleTimeString("vi-VN", { hour12: false });
}

function setBadge(targetEl, text, tone) {
  targetEl.textContent = text;
  targetEl.className = `badge badge-${tone}`;
}

function updateHeader(status) {
  state.bleMode = status.ble_mode ?? state.bleMode;
  state.bleError = status.ble_error ?? null;
  state.dbMode = status.db_mode ?? state.dbMode;
  state.dbOnline = status.db_online ?? state.dbOnline;
  state.pendingSync = status.pending_sync ?? 0;

  const blePill = el("blePill");
  const blePillText = el("blePillText");
  const btnBle = el("btnBleToggle");
  const btnMock = el("btnMockToggle");

  if (state.bleMode === "scanning") {
    blePill.className = "pill pill-ok";
    blePillText.textContent = "Đang quét BLE";
    btnBle.textContent = "Dừng quét";
    btnBle.className = "btn btn-danger";
    btnMock.classList.remove("active");
    btnMock.textContent = "Giả lập";
  } else if (state.bleMode === "mock") {
    blePill.className = "pill pill-info";
    blePillText.textContent = "Chế độ Giả lập";
    btnBle.textContent = "Quét BLE";
    btnBle.className = "btn btn-primary";
    btnMock.classList.add("active");
    btnMock.textContent = "Tắt giả lập";
  } else {
    blePill.className = "pill pill-neutral";
    blePillText.textContent = "BLE đã dừng";
    btnBle.textContent = "Quét BLE";
    btnBle.className = "btn btn-primary";
    btnMock.classList.remove("active");
    btnMock.textContent = "Giả lập";
  }

  const dbPill = el("dbPill");
  const dbPillText = el("dbPillText");
  if (state.dbMode === "supabase") {
    if (state.dbOnline) {
      dbPill.className = "pill pill-ok";
      dbPillText.textContent = "Supabase · Đã kết nối";
    } else {
      dbPill.className = "pill pill-warn";
      dbPillText.textContent =
        state.pendingSync > 0
          ? `Supabase · Chờ đồng bộ (${state.pendingSync})`
          : "Supabase · Mất mạng";
    }
  } else {
    dbPill.className = "pill pill-neutral";
    dbPillText.textContent = "Bộ nhớ tạm";
  }

  const notice = el("noticeBar");
  if (state.bleError && state.bleMode === "stopped") {
    notice.textContent = state.bleError;
    notice.classList.remove("hidden");
  } else {
    notice.classList.add("hidden");
  }
}

function updateLivePacket(packet) {
  if (!packet) return;

  const status = Number(packet.status || 0);

  // Nhiệt độ cặp nhiệt K
  if (packet.tc_temp !== null && packet.tc_temp !== undefined) {
    el("valTemp").textContent = Number(packet.tc_temp).toFixed(2);
    setBadge(el("tempState"), "Hợp lệ", "ok");
  } else {
    el("valTemp").textContent = "--.--";
    if (status & 0x40) {
      setBadge(el("tempState"), "Hở mạch đầu dò", "warn");
    } else if (status & 0x20) {
      setBadge(el("tempState"), "Lỗi SPI", "err");
    } else {
      setBadge(el("tempState"), "Không có dữ liệu", "muted");
    }
  }

  // Nhịp tim & SpO2
  if (packet.heart_rate !== null && packet.heart_rate !== undefined) {
    el("valHr").textContent = String(packet.heart_rate);
    setBadge(el("hrState"), "Hợp lệ", "ok");
  } else {
    el("valHr").textContent = "--";
    if (status & 0x04) {
      setBadge(el("hrState"), "Chưa đặt ngón tay", "warn");
    } else if (status & 0x10) {
      setBadge(el("hrState"), "Lỗi I2C", "err");
    } else {
      setBadge(el("hrState"), "Đang đo...", "muted");
    }
  }

  if (packet.spo2 !== null && packet.spo2 !== undefined) {
    el("valSpo2").textContent = Number(packet.spo2).toFixed(1);
    setBadge(el("spo2State"), "Hợp lệ", "ok");
  } else {
    el("valSpo2").textContent = "--.-";
    if (status & 0x04) {
      setBadge(el("spo2State"), "Chưa đặt ngón tay", "warn");
    } else if (status & 0x10) {
      setBadge(el("spo2State"), "Lỗi I2C", "err");
    } else {
      setBadge(el("spo2State"), "Đang đo...", "muted");
    }
  }

  // Dải thông tin gói BLE quảng bá
  const idHex = `0x${Number(packet.device_id ?? 1).toString(16).padStart(2, "0").toUpperCase()}`;
  const srcTag = packet.source === "mock" ? " (Giả lập)" : "";
  el("bleDevice").textContent = `${packet.device_name || "IOT-N01"} · ID ${idHex}${srcTag}`;
  el("bleRssi").textContent =
    packet.rssi !== null && packet.rssi !== undefined ? `${packet.rssi} dBm` : "-- dBm";
  el("bleSeq").textContent = packet.seq !== undefined ? String(packet.seq) : "--";
  el("bleRaw").textContent = packet.raw_hex || "--";
  el("bleTime").textContent = formatClock(packet.recorded_at);

  const flagsWrap = el("bleFlags");
  flagsWrap.innerHTML = "";
  const flags = Array.isArray(packet.status_flags) ? packet.status_flags : [];
  if (flags.length === 0) {
    flagsWrap.textContent = `0x${status.toString(16).padStart(2, "0").toUpperCase()}`;
  } else {
    for (const f of flags) {
      const span = document.createElement("span");
      const tone = f.level === "error" ? "err" : f.level || "muted";
      span.className = `badge badge-${tone}`;
      span.textContent = f.label;
      flagsWrap.appendChild(span);
    }
  }
}

function createLineChart(canvasId, label, color, yOptions = {}) {
  const ctx = el(canvasId).getContext("2d");
  return new Chart(ctx, {
    type: "line",
    data: {
      labels: [],
      datasets: [
        {
          label,
          data: [],
          borderColor: color,
          backgroundColor: `${color}1A`,
          borderWidth: 2,
          pointRadius: 2,
          pointHoverRadius: 4,
          tension: 0.25,
          fill: true,
          spanGaps: true,
        },
      ],
    },
    options: {
      responsive: true,
      maintainAspectRatio: false,
      animation: false,
      interaction: {
        mode: "index",
        intersect: false,
      },
      plugins: {
        legend: { display: false },
      },
      scales: {
        x: {
          ticks: {
            maxTicksLimit: 6,
            color: "#64748b",
            font: { size: 11 },
          },
          grid: { display: false },
        },
        y: {
          ticks: {
            color: "#64748b",
            font: { size: 11 },
          },
          grid: { color: "#f1f5f9" },
          ...yOptions,
        },
      },
    },
  });
}

function initCharts() {
  if (typeof Chart === "undefined") return;
  state.charts.temp = createLineChart("chartTemp", "Nhiệt độ (°C)", "#ea580c");
  state.charts.hr = createLineChart("chartHr", "Nhịp tim (bpm)", "#e11d48");
  state.charts.spo2 = createLineChart("chartSpo2", "SpO2 (%)", "#0284c7", {
    suggestedMin: 88,
    suggestedMax: 100,
  });
}

function setChartData(items) {
  if (!state.charts.temp) return;
  const labels = items.map((x) => formatClock(x.recorded_at));

  state.charts.temp.data.labels = [...labels];
  state.charts.temp.data.datasets[0].data = items.map((x) => x.tc_temp ?? null);
  state.charts.temp.update();

  state.charts.hr.data.labels = [...labels];
  state.charts.hr.data.datasets[0].data = items.map((x) => x.heart_rate ?? null);
  state.charts.hr.update();

  state.charts.spo2.data.labels = [...labels];
  state.charts.spo2.data.datasets[0].data = items.map((x) => x.spo2 ?? null);
  state.charts.spo2.update();
}

function appendChartPoint(packet) {
  if (!state.charts.temp || !packet) return;
  const label = formatClock(packet.recorded_at);

  const pushTo = (chart, value) => {
    chart.data.labels.push(label);
    chart.data.datasets[0].data.push(value ?? null);
    if (chart.data.labels.length > MAX_POINTS) {
      chart.data.labels.shift();
      chart.data.datasets[0].data.shift();
    }
    chart.update();
  };

  pushTo(state.charts.temp, packet.tc_temp);
  pushTo(state.charts.hr, packet.heart_rate);
  pushTo(state.charts.spo2, packet.spo2);
}

function fmtStat(val, decimals, unit = "") {
  if (val === null || val === undefined) return "--";
  const num = Number(val).toFixed(decimals);
  return unit ? `${num} ${unit}` : num;
}

function evaluateMetric(kind, stats) {
  if (!stats || !stats.count || stats.avg === null || stats.avg === undefined) {
    return { text: "Chưa có dữ liệu", tone: "muted" };
  }
  const avg = Number(stats.avg);
  if (kind === "spo2") {
    if (avg >= 95) return { text: "Bình thường", tone: "ok" };
    if (avg >= 90) return { text: "Hơi thấp", tone: "warn" };
    return { text: "Thấp", tone: "err" };
  }
  if (kind === "hr") {
    if (avg >= 60 && avg <= 100) return { text: "Bình thường", tone: "ok" };
    if (avg > 100) return { text: "Nhịp nhanh", tone: "warn" };
    return { text: "Nhịp chậm", tone: "warn" };
  }
  const spread = Number(stats.max) - Number(stats.min);
  if (spread <= 2.0) return { text: "Ổn định", tone: "ok" };
  return { text: "Đang biến thiên", tone: "info" };
}

function renderAnalytics(data) {
  const engineEl = el("engineBadge");
  if (data.engine === "supabase_sql") {
    setBadge(engineEl, "Phân tích SQL trên Supabase", "ok");
  } else if (data.engine === "local_fallback") {
    setBadge(engineEl, "Phân tích cục bộ (dự phòng)", "warn");
  } else {
    setBadge(engineEl, "Phân tích trên bộ nhớ tạm", "info");
  }

  el("totalSamples").textContent = `Tổng mẫu: ${data.total_samples ?? 0}`;

  const t = data.tc_temp || {};
  el("avgTemp").textContent = fmtStat(t.avg, 2, "°C");
  el("minTemp").textContent = fmtStat(t.min, 2, "°C");
  el("maxTemp").textContent = fmtStat(t.max, 2, "°C");
  el("stdTemp").textContent = fmtStat(t.stddev, 2);
  el("cntTemp").textContent = String(t.count ?? 0);
  const evalT = evaluateMetric("temp", t);
  setBadge(el("evalTemp"), evalT.text, evalT.tone);

  const h = data.heart_rate || {};
  el("avgHr").textContent = fmtStat(h.avg, 1, "bpm");
  el("minHr").textContent = fmtStat(h.min, 0, "bpm");
  el("maxHr").textContent = fmtStat(h.max, 0, "bpm");
  el("stdHr").textContent = fmtStat(h.stddev, 1);
  el("cntHr").textContent = String(h.count ?? 0);
  const evalH = evaluateMetric("hr", h);
  setBadge(el("evalHr"), evalH.text, evalH.tone);

  const s = data.spo2 || {};
  el("avgSpo2").textContent = fmtStat(s.avg, 1, "%");
  el("minSpo2").textContent = fmtStat(s.min, 1, "%");
  el("maxSpo2").textContent = fmtStat(s.max, 1, "%");
  el("stdSpo2").textContent = fmtStat(s.stddev, 1);
  el("cntSpo2").textContent = String(s.count ?? 0);
  const evalS = evaluateMetric("spo2", s);
  setBadge(el("evalSpo2"), evalS.text, evalS.tone);
}

async function fetchHistoryAndAnalytics() {
  const [histResp, anaResp] = await Promise.all([
    fetch(`/api/history?minutes=${state.minutes}&limit=${MAX_POINTS}`),
    fetch(`/api/analytics?minutes=${state.minutes}`),
  ]);
  if (histResp.ok) {
    const hist = await histResp.json();
    setChartData(hist.items || []);
  }
  if (anaResp.ok) {
    const ana = await anaResp.json();
    renderAnalytics(ana);
    state.lastAnalyticsFetch = Date.now();
  }
}

function scheduleAnalyticsRefresh() {
  const now = Date.now();
  if (now - state.lastAnalyticsFetch >= 5000) {
    fetch(`/api/analytics?minutes=${state.minutes}`)
      .then((r) => (r.ok ? r.json() : null))
      .then((data) => {
        if (data) {
          renderAnalytics(data);
          state.lastAnalyticsFetch = Date.now();
        }
      })
      .catch(() => {});
  } else if (!state.analyticsTimer) {
    state.analyticsTimer = setTimeout(() => {
      state.analyticsTimer = null;
      scheduleAnalyticsRefresh();
    }, 5000 - (now - state.lastAnalyticsFetch));
  }
}

function bindEvents() {
  el("btnBleToggle").addEventListener("click", async () => {
    const endpoint = state.bleMode === "scanning" ? "/api/scanner/stop" : "/api/scanner/start";
    const resp = await fetch(endpoint, { method: "POST" });
    if (resp.ok) {
      updateHeader(await resp.json());
    }
  });

  el("btnMockToggle").addEventListener("click", async () => {
    const enable = state.bleMode !== "mock";
    const resp = await fetch("/api/scanner/mock", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ enabled: enable }),
    });
    if (resp.ok) {
      updateHeader(await resp.json());
    }
  });

  document.querySelectorAll(".range-btn").forEach((btn) => {
    btn.addEventListener("click", async () => {
      document.querySelectorAll(".range-btn").forEach((b) => b.classList.remove("active"));
      btn.classList.add("active");
      state.minutes = Number(btn.dataset.minutes ?? 15);
      await fetchHistoryAndAnalytics();
    });
  });
}

function connectStream() {
  const es = new EventSource("/api/stream");
  es.onmessage = (evt) => {
    try {
      const msg = JSON.parse(evt.data);
      if (msg.type === "status") {
        updateHeader(msg);
        if (msg.latest_packet) {
          updateLivePacket(msg.latest_packet);
        }
      } else if (msg.type === "packet") {
        updateHeader(msg);
        updateLivePacket(msg.packet);
        if (msg.saved) {
          appendChartPoint(msg.packet);
          scheduleAnalyticsRefresh();
        }
      }
    } catch {
      // Bỏ qua frame lỗi
    }
  };
}

document.addEventListener("DOMContentLoaded", async () => {
  initCharts();
  bindEvents();

  const statusResp = await fetch("/api/status");
  if (statusResp.ok) {
    const st = await statusResp.json();
    updateHeader(st);
    if (st.latest_packet) {
      updateLivePacket(st.latest_packet);
    }
  }

  await fetchHistoryAndAnalytics();
  connectStream();
});
