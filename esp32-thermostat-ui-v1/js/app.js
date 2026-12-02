/**
 * ESP32 Multi-Zone Thermostat Web Interface Template
 * Pure Bootstrap 5.3 + Vanilla ES6 (No native alert/confirm/prompt)
 */

// ============================================================================
// 1. DEFAULT TEMPLATE STATE (Replace with fetch('/api/status') on ESP32)
// ============================================================================
const state = {
  simulationEnabled: true,
  central: {
    name: "Central Unit (Hallway)",
    rawTemp: 22.8,
    offset: -0.5,
    humidity: 46,
    targetTemp: 22.5,
    hysteresis: 0.3,
    mode: "AUTO",          // AUTO | MANUAL | ECO | OFF
    strategy: "ANY_ROOM",  // ANY_ROOM | CENTRAL_ONLY | WEIGHTED_AVG
    relayGpio: 26,
    relayPolarity: "ACTIVE_HIGH",
    minOnSec: 180,
    minOffSec: 180,
    failsafeTemp: 16.0,
    boilerActive: false,
    demandReason: "All active zones satisfied"
  },
  system: {
    fwVersion: "v1.0.4-esp32",
    wifiSsid: "HomeNet_IoT",
    rssi: -58,
    ip: "192.168.1.140",
    mac: "24:6F:28:A1:9C:04",
    uptimeSec: 1233120,
    freeHeapKb: 184.2,
    mcuTemp: 41.5
  },
  rooms: [
    {
      id: "room_1",
      nodeId: "NODE_LIVING",
      name: "Living Room",
      enabled: true,
      online: true,
      rssi: -61,
      rawTemp: 21.9,
      offset: -0.4,
      humidity: 49,
      humOffset: 0,
      targetTemp: 22.5,
      ecoTemp: 19.5,
      hysteresis: 0.3,
      valveType: "zone_relay"
    },
    {
      id: "room_2",
      nodeId: "NODE_BEDROOM",
      name: "Master Bedroom",
      enabled: true,
      online: true,
      rssi: -67,
      rawTemp: 20.6,
      offset: 0.2,
      humidity: 52,
      humOffset: -1,
      targetTemp: 20.5,
      ecoTemp: 18.0,
      hysteresis: 0.3,
      valveType: "trv"
    },
    {
      id: "room_3",
      nodeId: "NODE_KIDS",
      name: "Kids Room",
      enabled: true,
      online: true,
      rssi: -64,
      rawTemp: 22.4,
      offset: -0.3,
      humidity: 47,
      humOffset: 0,
      targetTemp: 22.0,
      ecoTemp: 19.0,
      hysteresis: 0.2,
      valveType: "trv"
    },
    {
      id: "room_4",
      nodeId: "NODE_BATH",
      name: "Bathroom",
      enabled: false,
      online: true,
      rssi: -72,
      rawTemp: 23.8,
      offset: -0.6,
      humidity: 64,
      humOffset: 2,
      targetTemp: 23.0,
      ecoTemp: 19.0,
      hysteresis: 0.4,
      valveType: "none"
    }
  ]
};

// Bootstrap Modal instances
let roomModalInstance = null;
let centralModalInstance = null;
let csvModalInstance = null;
let confirmModalInstance = null;
let confirmCallback = null;

// ============================================================================
// 2. HELPER UTILITIES
// ============================================================================
function round1(val) {
  return Math.round(val * 10) / 10;
}

function formatSigned(val) {
  const num = round1(val);
  return (num > 0 ? `+${num.toFixed(1)}` : num.toFixed(1)) + "°C";
}

function getEffectiveTemp(rawTemp, offset) {
  return round1(Number(rawTemp) + Number(offset));
}

function formatUptime(totalSec) {
  const days = Math.floor(totalSec / 86400);
  const hours = Math.floor((totalSec % 86400) / 3600);
  const mins = Math.floor((totalSec % 3600) / 60);
  return `${days}d ${String(hours).padStart(2, "0")}h ${String(mins).padStart(2, "0")}m`;
}

/**
 * Non-blocking Bootstrap Toast Notification (Replaces window.alert)
 */
function showToast(message, type = "info") {
  const container = document.getElementById("toast-container");
  const iconMap = {
    success: "bi-check-circle-fill text-success",
    warning: "bi-exclamation-triangle-fill text-warning",
    danger: "bi-x-octagon-fill text-danger",
    info: "bi-info-circle-fill text-info"
  };
  const icon = iconMap[type] || iconMap.info;

  const toastEl = document.createElement("div");
  toastEl.className = "toast align-items-center text-bg-dark border border-secondary-subtle shadow-lg";
  toastEl.setAttribute("role", "alert");
  toastEl.setAttribute("aria-live", "assertive");
  toastEl.setAttribute("aria-atomic", "true");

  toastEl.innerHTML = `
    <div class="d-flex">
      <div class="toast-body d-flex align-items-center gap-2">
        <i class="bi ${icon} fs-5"></i>
        <span>${message}</span>
      </div>
      <button type="button" class="btn-close btn-close-white me-2 m-auto" data-bs-dismiss="toast" aria-label="Close"></button>
    </div>
  `;

  container.appendChild(toastEl);
  const bsToast = new bootstrap.Toast(toastEl, { delay: 3200 });
  bsToast.show();
  toastEl.addEventListener("hidden.bs.toast", () => toastEl.remove());
}

/**
 * Custom Confirmation Modal (Replaces window.confirm)
 */
function showConfirm(title, bodyText, onConfirm) {
  document.getElementById("confirm-modal-title").textContent = title;
  document.getElementById("confirm-modal-body").textContent = bodyText;
  confirmCallback = onConfirm;
  confirmModalInstance.show();
}

// ============================================================================
// 3. THERMOSTAT DEMAND EVALUATION LOGIC
// ============================================================================
function evaluateHeatingDemand() {
  const c = state.central;
  const centralEff = getEffectiveTemp(c.rawTemp, c.offset);

  // Evaluate each room's individual demand
  state.rooms.forEach(room => {
    const eff = getEffectiveTemp(room.rawTemp, room.offset);
    const activeSetpoint = c.mode === "ECO" ? room.ecoTemp : room.targetTemp;
    if (!room.enabled || !room.online || c.mode === "OFF") {
      room.callingHeat = false;
    } else {
      // Hysteresis band check
      if (eff <= activeSetpoint - room.hysteresis) {
        room.callingHeat = true;
      } else if (eff >= activeSetpoint) {
        room.callingHeat = false;
      }
    }
  });

  if (c.mode === "OFF") {
    c.boilerActive = false;
    c.demandReason = "System turned OFF";
    return;
  }

  if (c.strategy === "CENTRAL_ONLY") {
    const target = c.mode === "ECO" ? round1(c.targetTemp - 2.0) : c.targetTemp;
    if (centralEff <= target - c.hysteresis) {
      c.boilerActive = true;
      c.demandReason = `Central temp (${centralEff.toFixed(1)}°C) below ${target.toFixed(1)}°C`;
    } else if (centralEff >= target) {
      c.boilerActive = false;
      c.demandReason = "Central unit target reached";
    }
  } else if (c.strategy === "WEIGHTED_AVG") {
    const activeRooms = state.rooms.filter(r => r.enabled && r.online);
    if (activeRooms.length === 0) {
      c.boilerActive = false;
      c.demandReason = "No active room sensors enabled";
      return;
    }
    const avgTemp = activeRooms.reduce((acc, r) => acc + getEffectiveTemp(r.rawTemp, r.offset), 0) / activeRooms.length;
    const avgTarget = activeRooms.reduce((acc, r) => acc + (c.mode === "ECO" ? r.ecoTemp : r.targetTemp), 0) / activeRooms.length;
    if (avgTemp <= avgTarget - c.hysteresis) {
      c.boilerActive = true;
      c.demandReason = `Zone avg ${avgTemp.toFixed(1)}°C < ${avgTarget.toFixed(1)}°C`;
    } else if (avgTemp >= avgTarget) {
      c.boilerActive = false;
      c.demandReason = `Zone average satisfied (${avgTemp.toFixed(1)}°C)`;
    }
  } else {
    // ANY_ROOM (Default OR Logic)
    const callingRooms = state.rooms.filter(r => r.callingHeat);
    if (callingRooms.length > 0) {
      c.boilerActive = true;
      c.demandReason = `Demand from: ${callingRooms.map(r => r.name).join(", ")}`;
    } else {
      c.boilerActive = false;
      c.demandReason = "All enabled rooms satisfied";
    }
  }
}

// ============================================================================
// 4. UI RENDERING
// ============================================================================
function renderCentralUnit() {
  const c = state.central;
  const effTemp = getEffectiveTemp(c.rawTemp, c.offset);

  document.getElementById("central-name").textContent = c.name;
  const strategyLabels = {
    ANY_ROOM: "Strategy: Any Room Demand",
    CENTRAL_ONLY: "Strategy: Central Sensor Only",
    WEIGHTED_AVG: "Strategy: Active Rooms Average"
  };
  document.getElementById("central-control-mode-label").textContent = strategyLabels[c.strategy] || c.strategy;

  document.getElementById("central-eff-temp").textContent = effTemp.toFixed(1);
  document.getElementById("central-raw-temp").textContent = `${Number(c.rawTemp).toFixed(1)}°C`;
  document.getElementById("central-offset").textContent = formatSigned(c.offset);

  document.getElementById("central-target-temp").textContent = Number(c.targetTemp).toFixed(1);
  document.getElementById("central-humidity").textContent = c.humidity;
  document.getElementById("central-hyst").textContent = Number(c.hysteresis).toFixed(1);
  document.getElementById("central-gpio-badge").textContent = `GPIO ${c.relayGpio}`;

  // Mode radio buttons
  const modeRadio = document.querySelector(`input[name="sysMode"][value="${c.mode}"]`);
  if (modeRadio) modeRadio.checked = true;

  // Boiler Relay Status
  const navBadge = document.getElementById("nav-boiler-badge");
  const navText = document.getElementById("nav-boiler-text");
  const relayCircle = document.getElementById("central-relay-circle");
  const relayTitle = document.getElementById("central-relay-title");
  const demandReason = document.getElementById("central-demand-reason");

  if (c.boilerActive) {
    navBadge.className = "badge rounded-pill status-pill-heating px-3 py-2 d-flex align-items-center gap-1";
    navText.textContent = "HEATING ON";
    relayCircle.classList.add("active");
    relayTitle.textContent = "Boiler Relay: ACTIVE (HEATING)";
    relayTitle.className = "fw-semibold small text-warning";
  } else {
    navBadge.className = "badge rounded-pill status-pill-idle px-3 py-2 d-flex align-items-center gap-1";
    navText.textContent = "IDLE";
    relayCircle.classList.remove("active");
    relayTitle.textContent = "Boiler Relay: STANDBY";
    relayTitle.className = "fw-semibold small text-body";
  }
  demandReason.textContent = c.demandReason;
}

function renderSystemInfo() {
  const s = state.system;
  const onlineRooms = state.rooms.filter(r => r.online).length;

  document.getElementById("nav-fw-version").textContent = s.fwVersion;
  document.getElementById("sys-wifi").textContent = `${s.wifiSsid} (${s.rssi} dBm)`;
  document.getElementById("sys-ip").textContent = `${s.ip} • ${s.mac.slice(-8)}`;
  document.getElementById("sys-uptime").textContent = formatUptime(s.uptimeSec);
  document.getElementById("sys-heap").textContent = `${s.freeHeapKb.toFixed(1)} KB Free`;
  document.getElementById("sys-mcu-temp").textContent = `${s.mcuTemp.toFixed(1)} °C`;
  document.getElementById("sys-nodes-count").textContent = `${onlineRooms} / ${state.rooms.length} Online`;
}

function renderRooms() {
  const grid = document.getElementById("rooms-grid");
  grid.innerHTML = "";

  state.rooms.forEach(room => {
    const effTemp = getEffectiveTemp(room.rawTemp, room.offset);
    const displayHum = Math.max(0, Math.min(100, Number(room.humidity) + Number(room.humOffset || 0)));
    const activeSetpoint = state.central.mode === "ECO" ? room.ecoTemp : room.targetTemp;

    const cardClasses = [
      "card thermo-card room-card h-100",
      room.callingHeat ? "heating-active" : "",
      !room.enabled ? "room-disabled" : ""
    ].join(" ");

    const statusBadge = room.callingHeat
      ? `<span class="badge status-pill-heating"><i class="bi bi-fire me-1"></i>Heating</span>`
      : room.enabled
        ? `<span class="badge bg-secondary-subtle text-secondary-emphasis border border-secondary-subtle">Satisfied</span>`
        : `<span class="badge bg-dark text-secondary border border-secondary-subtle">Monitor Only</span>`;

    const col = document.createElement("div");
    col.className = "col-12 col-md-6";
    col.innerHTML = `
      <div class="${cardClasses}" data-room-id="${room.id}">
        <div class="card-header bg-transparent border-secondary-subtle d-flex justify-content-between align-items-center py-2.5">
          <div class="d-flex align-items-center gap-2">
            <span class="badge rounded-circle p-1 ${room.online ? "bg-success" : "bg-danger"}" title="${room.online ? "Online" : "Offline"}"></span>
            <div>
              <h3 class="h6 mb-0 fw-semibold">${room.name}</h3>
              <small class="text-secondary font-monospace" style="font-size: 0.7rem;">${room.nodeId} • ${room.rssi}dBm</small>
            </div>
          </div>
          <div class="d-flex align-items-center gap-2">
            ${statusBadge}
            <button class="btn btn-sm btn-outline-secondary border-0 px-2 py-1" data-action="configure" data-id="${room.id}" title="Room Settings">
              <i class="bi bi-gear-fill"></i>
            </button>
          </div>
        </div>

        <div class="card-body py-3">
          <div class="d-flex justify-content-between align-items-center gap-2">
            <!-- Left: Calibrated Temp + Small Raw Temp & Offset -->
            <div>
              <div class="d-flex align-items-baseline gap-1">
                <span class="h2 fw-bold mb-0">${effTemp.toFixed(1)}</span>
                <span class="text-secondary">°C</span>
              </div>
              <div class="raw-temp-pill mt-1 d-inline-flex align-items-center gap-2 px-2 py-1 rounded-2">
                <span>Raw: <strong>${Number(room.rawTemp).toFixed(1)}°C</strong></span>
                <span class="text-secondary">|</span>
                <span>Offset: <strong>${formatSigned(room.offset)}</strong></span>
              </div>
            </div>

            <!-- Right: Room Target Stepper -->
            <div class="text-end">
              <span class="text-uppercase text-secondary d-block" style="font-size: 0.66rem; letter-spacing: 0.05em;">
                ${state.central.mode === "ECO" ? "Eco Target" : "Target"}
              </span>
              <div class="d-inline-flex align-items-center gap-2 mt-1">
                <button class="btn btn-outline-secondary btn-stepper btn-stepper-sm rounded-circle" data-action="temp-down" data-id="${room.id}" aria-label="Decrease target">
                  <i class="bi bi-dash"></i>
                </button>
                <span class="fw-bold fs-5 temp-num" style="min-width: 3.1rem; text-align: center;">
                  ${Number(activeSetpoint).toFixed(1)}°
                </span>
                <button class="btn btn-outline-secondary btn-stepper btn-stepper-sm rounded-circle" data-action="temp-up" data-id="${room.id}" aria-label="Increase target">
                  <i class="bi bi-plus"></i>
                </button>
              </div>
            </div>
          </div>
        </div>

        <div class="card-footer bg-transparent border-secondary-subtle py-2 d-flex justify-content-between align-items-center small text-secondary">
          <div>
            <i class="bi bi-droplet-half text-info"></i> ${displayHum}% RH
            <span class="mx-2">•</span>
            <i class="bi bi-plus-slash-minus"></i> ${Number(room.hysteresis).toFixed(1)}°C
          </div>
          <div class="form-check form-switch m-0 d-flex align-items-center gap-1">
            <input class="form-check-input" type="checkbox" role="switch" id="sw-${room.id}" data-action="toggle-enabled" data-id="${room.id}" ${room.enabled ? "checked" : ""}>
            <label class="form-check-label" for="sw-${room.id}" style="font-size: 0.75rem;">Active</label>
          </div>
        </div>
      </div>
    `;
    grid.appendChild(col);
  });
}

function renderAll() {
  evaluateHeatingDemand();
  renderCentralUnit();
  renderSystemInfo();
  renderRooms();
}

// ============================================================================
// 5. MODAL CONTROLLERS (ROOM, CENTRAL UNIT, CSV)
// ============================================================================
function openRoomConfigModal(roomId) {
  const room = state.rooms.find(r => r.id === roomId);
  if (!room) return;

  document.getElementById("cfg-room-id").value = room.id;
  document.getElementById("roomConfigModalLabel").textContent = `Configure: ${room.name}`;
  document.getElementById("room-modal-node-subtitle").textContent = `Node ID: ${room.nodeId}`;

  document.getElementById("cfg-room-name").value = room.name;
  document.getElementById("cfg-room-node").value = room.nodeId;
  document.getElementById("cfg-room-enabled").checked = room.enabled;
  document.getElementById("cfg-room-target").value = room.targetTemp;
  document.getElementById("cfg-room-eco").value = room.ecoTemp;
  document.getElementById("cfg-room-hyst").value = room.hysteresis;
  document.getElementById("cfg-room-valve").value = room.valveType || "none";
  document.getElementById("cfg-room-hum-offset").value = room.humOffset || 0;

  const offsetSlider = document.getElementById("cfg-room-offset");
  offsetSlider.value = room.offset;
  updateRoomOffsetPreview(room.rawTemp, room.offset);

  roomModalInstance.show();
}

function updateRoomOffsetPreview(rawTemp, offset) {
  const eff = getEffectiveTemp(rawTemp, offset);
  document.getElementById("cfg-room-offset-badge").textContent = formatSigned(offset);
  document.getElementById("cfg-room-raw-preview").textContent = `${Number(rawTemp).toFixed(1)}°C`;
  document.getElementById("cfg-room-cal-preview").textContent = `${eff.toFixed(1)}°C`;
}

function openCentralConfigModal() {
  const c = state.central;
  document.getElementById("cfg-central-name").value = c.name;
  document.getElementById("cfg-central-strategy").value = c.strategy;
  document.getElementById("cfg-central-gpio").value = c.relayGpio;
  document.getElementById("cfg-central-polarity").value = c.relayPolarity;
  document.getElementById("cfg-central-hyst").value = c.hysteresis;
  document.getElementById("cfg-central-min-on").value = c.minOnSec;
  document.getElementById("cfg-central-min-off").value = c.minOffSec;
  document.getElementById("cfg-central-failsafe").value = c.failsafeTemp;

  const offsetSlider = document.getElementById("cfg-central-offset");
  offsetSlider.value = c.offset;
  updateCentralOffsetPreview(c.rawTemp, c.offset);

  centralModalInstance.show();
}

function updateCentralOffsetPreview(rawTemp, offset) {
  const eff = getEffectiveTemp(rawTemp, offset);
  document.getElementById("cfg-central-offset-badge").textContent = formatSigned(offset);
  document.getElementById("cfg-central-raw-preview").textContent = `${Number(rawTemp).toFixed(1)}°C`;
  document.getElementById("cfg-central-cal-preview").textContent = `${eff.toFixed(1)}°C`;
}

// ============================================================================
// 6. CSV EXPORT / IMPORT SERIALIZER
// ============================================================================
function roomsToCsv() {
  const headers = ["id", "nodeId", "name", "enabled", "targetTemp", "ecoTemp", "hysteresis", "offset", "humOffset", "valveType"];
  const rows = state.rooms.map(r => [
    r.id,
    r.nodeId,
    `"${r.name.replace(/"/g, '""')}"`,
    r.enabled ? 1 : 0,
    r.targetTemp,
    r.ecoTemp,
    r.hysteresis,
    r.offset,
    r.humOffset || 0,
    r.valveType || "none"
  ].join(","));
  return [headers.join(","), ...rows].join("\n");
}

function parseCsvToRooms(csvText) {
  const lines = csvText.trim().split(/\r?\n/).filter(l => l.trim().length > 0);
  if (lines.length < 2) throw new Error("CSV must contain a header row and at least one room.");

  const headers = lines[0].split(",").map(h => h.trim());
  const newRooms = [];

  for (let i = 1; i < lines.length; i++) {
    // Simple CSV split supporting quoted names
    const cols = lines[i].match(/(".*?"|[^",\s]+)(?=\s*,|\s*$)/g) || lines[i].split(",");
    const row = {};
    headers.forEach((h, idx) => {
      let val = (cols[idx] || "").trim();
      if (val.startsWith('"') && val.endsWith('"')) val = val.slice(1, -1).replace(/""/g, '"');
      row[h] = val;
    });

    const existing = state.rooms.find(r => r.id === row.id || r.nodeId === row.nodeId);
    newRooms.push({
      id: row.id || `room_${i}`,
      nodeId: row.nodeId || `NODE_0${i}`,
      name: row.name || `Room ${i}`,
      enabled: row.enabled === "1" || row.enabled === "true",
      online: existing ? existing.online : true,
      rssi: existing ? existing.rssi : -65,
      rawTemp: existing ? existing.rawTemp : 21.5,
      humidity: existing ? existing.humidity : 50,
      targetTemp: parseFloat(row.targetTemp) || 22.0,
      ecoTemp: parseFloat(row.ecoTemp) || 19.0,
      hysteresis: parseFloat(row.hysteresis) || 0.3,
      offset: parseFloat(row.offset) || 0.0,
      humOffset: parseInt(row.humOffset, 10) || 0,
      valveType: row.valveType || "none"
    });
  }
  state.rooms = newRooms;
}

// ============================================================================
// 7. EVENT LISTENERS & INITIALIZATION
// ============================================================================
document.addEventListener("DOMContentLoaded", () => {
  roomModalInstance = new bootstrap.Modal(document.getElementById("roomConfigModal"));
  centralModalInstance = new bootstrap.Modal(document.getElementById("centralConfigModal"));
  csvModalInstance = new bootstrap.Modal(document.getElementById("csvModal"));
  confirmModalInstance = new bootstrap.Modal(document.getElementById("confirmModal"));

  renderAll();

  // Confirm modal OK button
  document.getElementById("confirm-modal-ok").addEventListener("click", () => {
    confirmModalInstance.hide();
    if (typeof confirmCallback === "function") confirmCallback();
  });

  // Central Unit Target Steppers
  document.getElementById("btn-central-up").addEventListener("click", () => {
    state.central.targetTemp = Math.min(35, round1(state.central.targetTemp + 0.5));
    renderAll();
    showToast(`Central target set to ${state.central.targetTemp.toFixed(1)}°C`, "info");
  });

  document.getElementById("btn-central-down").addEventListener("click", () => {
    state.central.targetTemp = Math.max(5, round1(state.central.targetTemp - 0.5));
    renderAll();
    showToast(`Central target set to ${state.central.targetTemp.toFixed(1)}°C`, "info");
  });

  // Operating Mode Switch
  document.getElementById("central-mode-group").addEventListener("change", (e) => {
    if (e.target.name === "sysMode") {
      state.central.mode = e.target.value;
      renderAll();
      showToast(`System mode switched to ${state.central.mode}`, "success");
    }
  });

  // Open Central Unit Config Modal
  document.getElementById("btn-open-central-cfg").addEventListener("click", openCentralConfigModal);

  // Central Offset Slider Live Preview
  document.getElementById("cfg-central-offset").addEventListener("input", (e) => {
    updateCentralOffsetPreview(state.central.rawTemp, parseFloat(e.target.value));
  });

  // Save Central Unit Configuration
  document.getElementById("central-config-form").addEventListener("submit", (e) => {
    e.preventDefault();
    const c = state.central;
    c.name = document.getElementById("cfg-central-name").value.trim();
    c.strategy = document.getElementById("cfg-central-strategy").value;
    c.relayGpio = parseInt(document.getElementById("cfg-central-gpio").value, 10);
    c.relayPolarity = document.getElementById("cfg-central-polarity").value;
    c.hysteresis = parseFloat(document.getElementById("cfg-central-hyst").value);
    c.minOnSec = parseInt(document.getElementById("cfg-central-min-on").value, 10);
    c.minOffSec = parseInt(document.getElementById("cfg-central-min-off").value, 10);
    c.failsafeTemp = parseFloat(document.getElementById("cfg-central-failsafe").value);
    c.offset = parseFloat(document.getElementById("cfg-central-offset").value);

    // TODO: POST JSON payload to ESP32 endpoint e.g. fetch('/api/central', { method: 'POST', body: JSON.stringify(c) })
    centralModalInstance.hide();
    renderAll();
    showToast("Central unit configuration saved", "success");
  });

  // Reboot ESP32 Action
  document.getElementById("btn-reboot-esp").addEventListener("click", () => {
    centralModalInstance.hide();
    showConfirm(
      "Reboot ESP32 Controller",
      "The boiler relay will temporarily turn OFF during the 5-second restart. Continue?",
      () => {
        // TODO: fetch('/api/reboot', { method: 'POST' })
        showToast("Reboot command sent to ESP32...", "warning");
      }
    );
  });

  // Delegated Room Card Interactions (Steppers, Configure, Enable Switch)
  document.getElementById("rooms-grid").addEventListener("click", (e) => {
    const btn = e.target.closest("[data-action]");
    if (!btn) return;
    const action = btn.dataset.action;
    const room = state.rooms.find(r => r.id === btn.dataset.id);
    if (!room) return;

    if (action === "configure") {
      openRoomConfigModal(room.id);
    } else if (action === "temp-up") {
      const key = state.central.mode === "ECO" ? "ecoTemp" : "targetTemp";
      room[key] = Math.min(35, round1(room[key] + 0.5));
      renderAll();
      showToast(`${room.name} target: ${room[key].toFixed(1)}°C`, "info");
    } else if (action === "temp-down") {
      const key = state.central.mode === "ECO" ? "ecoTemp" : "targetTemp";
      room[key] = Math.max(5, round1(room[key] - 0.5));
      renderAll();
      showToast(`${room.name} target: ${room[key].toFixed(1)}°C`, "info");
    }
  });

  document.getElementById("rooms-grid").addEventListener("change", (e) => {
    const sw = e.target.closest("[data-action='toggle-enabled']");
    if (!sw) return;
    const room = state.rooms.find(r => r.id === sw.dataset.id);
    if (!room) return;
    room.enabled = sw.checked;
    renderAll();
    showToast(`${room.name}: ${room.enabled ? "Active in heating loop" : "Monitor-only mode"}`, "info");
  });

  // Room Modal Offset Slider Live Preview
  document.getElementById("cfg-room-offset").addEventListener("input", (e) => {
    const roomId = document.getElementById("cfg-room-id").value;
    const room = state.rooms.find(r => r.id === roomId);
    const raw = room ? room.rawTemp : 21.5;
    updateRoomOffsetPreview(raw, parseFloat(e.target.value));
  });

  // Save Room Config Form
  document.getElementById("room-config-form").addEventListener("submit", (e) => {
    e.preventDefault();
    const roomId = document.getElementById("cfg-room-id").value;
    const room = state.rooms.find(r => r.id === roomId);
    if (!room) return;

    room.name = document.getElementById("cfg-room-name").value.trim();
    room.nodeId = document.getElementById("cfg-room-node").value.trim();
    room.enabled = document.getElementById("cfg-room-enabled").checked;
    room.targetTemp = parseFloat(document.getElementById("cfg-room-target").value);
    room.ecoTemp = parseFloat(document.getElementById("cfg-room-eco").value);
    room.hysteresis = parseFloat(document.getElementById("cfg-room-hyst").value);
    room.valveType = document.getElementById("cfg-room-valve").value;
    room.offset = parseFloat(document.getElementById("cfg-room-offset").value);
    room.humOffset = parseInt(document.getElementById("cfg-room-hum-offset").value, 10) || 0;

    // TODO: POST JSON payload to ESP32 endpoint e.g. fetch('/api/room', { method: 'POST', body: JSON.stringify(room) })
    roomModalInstance.hide();
    renderAll();
    showToast(`Saved settings for ${room.name}`, "success");
  });

  // Delete Room Button
  document.getElementById("btn-delete-room").addEventListener("click", () => {
    const roomId = document.getElementById("cfg-room-id").value;
    const room = state.rooms.find(r => r.id === roomId);
    if (!room) return;

    roomModalInstance.hide();
    showConfirm(
      `Remove ${room.name}?`,
      `This will remove node ${room.nodeId} from the thermostat dashboard.`,
      () => {
        state.rooms = state.rooms.filter(r => r.id !== roomId);
        renderAll();
        showToast(`Removed ${room.name}`, "warning");
      }
    );
  });

  // Add New Room Node
  document.getElementById("btn-add-room").addEventListener("click", () => {
    const idx = state.rooms.length + 1;
    const newRoom = {
      id: `room_${Date.now()}`,
      nodeId: `NODE_0${idx}`,
      name: `Room ${idx}`,
      enabled: true,
      online: true,
      rssi: -65,
      rawTemp: 21.2,
      offset: 0.0,
      humidity: 48,
      humOffset: 0,
      targetTemp: 22.0,
      ecoTemp: 19.0,
      hysteresis: 0.3,
      valveType: "none"
    };
    state.rooms.push(newRoom);
    renderAll();
    openRoomConfigModal(newRoom.id);
    showToast("New room node added — configure its offset & setpoint", "info");
  });

  // CSV Modal Events
  document.getElementById("csvModal").addEventListener("show.bs.modal", () => {
    document.getElementById("csv-editor-textarea").value = roomsToCsv();
  });

  document.getElementById("btn-apply-csv").addEventListener("click", () => {
    try {
      const text = document.getElementById("csv-editor-textarea").value;
      parseCsvToRooms(text);
      csvModalInstance.hide();
      renderAll();
      showToast("CSV configuration applied", "success");
    } catch (err) {
      showToast(`CSV Parse Error: ${err.message}`, "danger");
    }
  });

  document.getElementById("btn-download-csv").addEventListener("click", () => {
    const csvContent = document.getElementById("csv-editor-textarea").value;
    const blob = new Blob([csvContent], { type: "text/csv;charset=utf-8;" });
    const url = URL.createObjectURL(blob);
    const a = document.createElement("a");
    a.href = url;
    a.download = "rooms_config.csv";
    a.click();
    URL.revokeObjectURL(url);
    showToast("Downloaded rooms_config.csv", "success");
  });

  document.getElementById("csv-file-input").addEventListener("change", (e) => {
    const file = e.target.files[0];
    if (!file) return;
    const reader = new FileReader();
    reader.onload = (ev) => {
      document.getElementById("csv-editor-textarea").value = ev.target.result;
      showToast(`Loaded ${file.name} into editor`, "info");
    };
    reader.readAsText(file);
  });

  // Telemetry Refresh & Dummy Sensor Drift Simulation
  document.getElementById("btn-refresh-sys").addEventListener("click", () => {
    state.system.uptimeSec += 5;
    renderSystemInfo();
    showToast("System telemetry refreshed", "info");
  });

  function toggleSim() {
    state.simulationEnabled = !state.simulationEnabled;
    const label = document.getElementById("sim-status-label");
    if (label) label.textContent = `Live Sim: ${state.simulationEnabled ? "ON" : "OFF"}`;
    showToast(`Sensor drift simulation ${state.simulationEnabled ? "enabled" : "paused"}`, "info");
  }

  document.getElementById("btn-toggle-sim")?.addEventListener("click", toggleSim);
  document.getElementById("btn-toggle-sim-mobile")?.addEventListener("click", toggleSim);

  // Subtle dummy drift every 4 seconds so the template feels alive
  setInterval(() => {
    state.system.uptimeSec += 4;
    if (!state.simulationEnabled) {
      renderSystemInfo();
      return;
    }

    // Drift central raw temp slightly
    const cDrift = (Math.random() - 0.5) * 0.2;
    state.central.rawTemp = round1(Math.max(15, Math.min(30, state.central.rawTemp + cDrift)));

    // Drift room raw temps slightly toward/away from target based on boiler state
    state.rooms.forEach(r => {
      const bias = state.central.boilerActive && r.enabled ? 0.06 : -0.03;
      const noise = (Math.random() - 0.5) * 0.16;
      r.rawTemp = round1(Math.max(14, Math.min(31, r.rawTemp + bias + noise)));
    });

    renderAll();
  }, 4000);
});
