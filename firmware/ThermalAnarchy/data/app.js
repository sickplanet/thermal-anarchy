'use strict';

const $ = id => document.getElementById(id);
const state = {
  status: null, config: null, rooms: [], network: null,
  gatewayOnline: false, refreshing: false, commandBusy: false, updating: false,
  activeRoomId: null, targetDrafts: new Map(), roomDrafts: new Map(),
  scheduleDrafts: new Map(), pendingRooms: new Map(), pendingSchedules: new Map(),
  pendingHeating: null, heatingDraft: null, networkDraft: null,
  activeInfoId: null, notificationsEnabled: false, gatewayFailures: 0, gatewayLossNotified: false
};
let toastTimer;

const finite = value => typeof value === 'number' && Number.isFinite(value);
const temperature = value => finite(value) ? value.toFixed(1) + ' °C' : '--';
const signedTemperature = value => finite(value) ? (value > 0 ? '+' : '') + value.toFixed(1) + ' °C' : '--';
const clockTime = minute => finite(minute) ? String(Math.floor(minute / 60)).padStart(2, '0') + ':' + String(minute % 60).padStart(2, '0') : '';
const delay = ms => new Promise(resolve => setTimeout(resolve, ms));
const canControl = () => state.gatewayOnline && !!state.status?.centralConnected && !!state.config?.synced && !state.commandBusy && !state.updating;
const roomById = id => state.rooms.find(room => room.id === id);

async function api(path, options = {}, timeoutMs = 8000) {
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), timeoutMs);
  try {
    const headers = {...options.headers};
    if ((options.method || 'GET').toUpperCase() !== 'GET') headers['X-ThermalAnarchy-Request'] = '1';
    const response = await fetch(path, {cache: 'no-store', ...options, headers, signal: controller.signal});
    if (response.status === 401) {
      window.location.replace('/login');
      throw new Error('Session expired. Please sign in.');
    }
    const text = await response.text();
    let data;
    try { data = JSON.parse(text); } catch { data = null; }
    if (!response.ok) throw new Error(data?.error || data?.message || `HTTP ${response.status}`);
    if (!data) throw new Error('Invalid response from gateway');
    return data;
  } catch (error) {
    if (error.name === 'AbortError') throw new Error('Gateway request timed out');
    throw error;
  } finally { clearTimeout(timer); }
}

function showResult(id, message, kind = '') {
  const element = $(id);
  element.textContent = message;
  element.className = 'result ' + kind;
}
function toast(message, error = false) {
  const element = $('toast');
  element.textContent = message;
  element.className = 'toast' + (error ? ' error' : '');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => element.classList.add('hidden'), 6000);
}
function notify(message) {
  toast(message);
  if (!state.notificationsEnabled) return;
  try { new Notification('ThermalAnarchy', {body: message}); }
  catch (error) { state.notificationsEnabled = false; toast('Browser notifications are unavailable: ' + error.message, true); }
}
function setBadge(element, text, kind) {
  element.classList.remove('good', 'bad', 'warn', 'muted');
  element.classList.add('badge', kind);
  element.textContent = text;
}
function uptime(seconds) {
  if (!finite(seconds)) return '--';
  return `${Math.floor(seconds / 86400)}d ${Math.floor(seconds % 86400 / 3600)}h ${Math.floor(seconds % 3600 / 60)}m`;
}
function memory(bytes) { return finite(bytes) && bytes > 0 ? `${Math.round(bytes / 1024)} KiB` : '--'; }
function escapeHtml(value) { return String(value == null ? '' : value).replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c])); }
function usableReading(room) {
  return room && room.online && finite(room.rawTemperature) && finite(room.offset);
}
function calibrated(room) {
  return usableReading(room) ? room.rawTemperature + room.offset : null;
}

function renderStatus() {
  const s = state.status, c = state.config, online = state.gatewayOnline;
  const connected = online && !!s?.centralConnected;
  let title = state.gatewayFailures < 3 ? 'Reconnecting' : 'Gateway offline', kind = state.gatewayFailures < 3 ? 'warn' : 'bad', warning = state.gatewayFailures < 3 ? 'Reconnecting to the gateway. Displayed values may be stale.' : 'Cannot reach the gateway. Displayed values are the last received snapshots.';
  if (online && connected) { title = 'Central connected'; kind = 'good'; warning = ''; }
  else if (online && !s.radio) { title = 'Radio unavailable'; warning = 'The gateway radio is unavailable. Check its configuration and channel.'; }
  else if (online && !s.paired) { title = 'Pairing required'; kind = 'warn'; warning = 'Pair the gateway from CentralUnit before managing heating settings.'; }
  else if (online) { title = 'Central not responding'; kind = 'warn'; warning = 'CentralUnit is paired but has not responded recently. Room snapshots may be stale.'; }
  $('headerStatus').className = 'connection-badge ' + kind;
  $('headerStatusText').textContent = title;
  $('headerStatus').title = title;
  $('connectionWarning').textContent = warning;
  $('connectionWarning').classList.toggle('hidden', !warning);
  setBadge($('centralBadge'), connected ? 'ONLINE' : (online && s?.paired ? 'STALE' : 'OFFLINE'), connected ? 'good' : 'warn');
  const central = roomById(0);
  const centralValue = calibrated(central);
  $('centralTemp').textContent = finite(centralValue) ? centralValue.toFixed(1) : '--';
  const pendingCentral = state.pendingRooms.get(0);
  $('centralTarget').textContent = pendingCentral ? Number(pendingCentral.roomTarget).toFixed(1) : (finite(central?.target) ? central.target.toFixed(1) : '--');
  $('centralRaw').textContent = usableReading(central) ? `Raw ${temperature(central.rawTemperature)} · Offset ${signedTemperature(central.offset)}` : 'Reading unavailable';
  $('centralHumidity').textContent = central?.online && finite(central.humidity) ? `Humidity ${Math.round(central.humidity)}%` : 'Humidity --';
  const selected = c?.synced ? roomById(c.selectedRoomId) : null;
  $('controlRoomLabel').textContent = c?.synced ? `Configured control: ${selected?.name || 'Room ' + c.selectedRoomId}${connected ? '' : ' · stale'}` : 'Waiting for controller settings';
  const shownMode = c?.mode;
  $('modeValue').textContent = c?.synced ? (['Off', 'On · force demand', 'Auto · thermostat'][shownMode] || 'Unknown') + (state.pendingHeating ? ' · updating' : (connected ? '' : ' · stale')) : '--';
  document.querySelectorAll('[data-mode]').forEach(button => {
    button.setAttribute('aria-pressed', String(c?.synced && Number(button.dataset.mode) === shownMode));
    button.disabled = !canControl() || !!state.pendingHeating || !!state.heatingDraft;
  });
  $('seasonStatus').textContent = c?.synced ? `Automatic season: ${c.seasonalAllowed ? 'Winter · heating allowed' : 'Summer · heating paused'}${connected ? '' : ' · stale'}` : 'Seasonal state unavailable';
  const relayKnown = connected && typeof s?.relayOn === 'boolean' && typeof s?.relayOutputEnabled === 'boolean';
  const relayText = !relayKnown ? 'Relay unknown' : !s.relayOutputEnabled ? 'Relay disabled' : s.relayOn ? 'Relay on' : 'Relay off';
  $('relayBadgeText').textContent = relayText;
  const heating = relayKnown && s.relayOutputEnabled && s.relayOn;
  $('relayBadge').className = 'connection-badge ' + (!relayKnown ? 'warn' : heating ? 'heating' : 'muted');
  $('relayIndicator').classList.toggle('active', heating);
  $('relayStatus').textContent = 'Boiler ' + relayText.toLowerCase();
  $('relayDescription').textContent = !relayKnown ? 'Waiting for fresh CentralUnit telemetry.' : !s.relayOutputEnabled ? 'Relay output is disabled in the controller firmware.' : 'Reported controller output; actual boiler operation is not measured.';
  $('centralSettingsButton').disabled = !central || !c?.synced;
  $('centralGearButton').disabled = !central || !c?.synced;
  $('heatingButton').disabled = !c?.synced;
  $('quickHeating').disabled = !c?.synced;
  $('pairButton').disabled = !canControl();
  $('wifiStatus').textContent = !online ? 'Unknown' : s.staConnected ? `${s.ssid || 'Connected'} · ${s.rssi} dBm` : (s.wifiConnecting ? 'Connecting' : 'Disconnected');
  $('ipStatus').textContent = !online ? '--' : (s.staConnected ? s.ip : (s.apActive ? s.apIp : '--'));
  $('macStatus').textContent = online ? (s.gatewayMac || '--') : '--';
  $('heapStatus').textContent = online && finite(s?.freeHeap) ? `${Math.round(s.freeHeap / 1024)} KiB` : '--';
  $('apStatus').textContent = !online ? 'Unknown' : (s.apActive ? `Active · ${s.apIp}` : 'Off');
  $('radioStatus').textContent = !online ? 'Unknown' : connected ? `Responding · ${s.lastCentralRx} s ago` : (s.paired ? 'No recent response' : 'Not paired');
  $('gatewaySensor').textContent = !online || !finite(s?.temperature) ? 'Unavailable' : `${temperature(s.temperature)} raw${finite(s.humidity) ? ` · ${Math.round(s.humidity)}%` : ''}`;
  $('timeStatus').textContent = !online ? 'Unknown' : (s.ntp ? 'Gateway NTP synchronized' : 'Gateway NTP unavailable');
  $('uptimeStatus').textContent = uptime(s?.uptime);
  $('networkChannel').textContent = state.network?.channel ?? '--';
  $('gatewayMessage').textContent = online ? (s.message || '') : 'Gateway is unreachable.';
  const diagnostics = [
    ['Central pairing', s?.paired ? 'Paired' : 'Not paired'],
    ['Radio', s?.radio ? 'Ready' : 'Unavailable'],
    ['Last Central packet', s?.lastCentralRx == null ? 'None' : `${s.lastCentralRx} s ago`],
    ['Free heap', finite(s?.freeHeap) ? `${Math.round(s.freeHeap / 1024)} KiB` : '--'],
    ['Display', s?.displayEnabled ? 'Enabled in firmware' : 'Disabled in firmware'],
    ['Configuration revision', c?.synced ? String(c.revision) : '--']
  ];
  const list = $('diagnostics');
  list.replaceChildren(...diagnostics.map(([label, value]) => {
    const item = document.createElement('div'), term = document.createElement('dt'), description = document.createElement('dd');
    term.textContent = label;
    description.textContent = online ? value : '--';
    item.append(term, description);
    return item;
  }));
  if ($('infoDialog').open) renderDeviceInfo();
}

function createRoomCard(id) {
  const card = document.createElement('article');
  card.className = 'card room-card';
  card.dataset.roomId = id;
  card.innerHTML = `
    <div class="room-top"><div class="room-heading"><span class="section-icon blue"><svg class="icon"><use href="#i-room"/></svg></span><div><h3 class="room-name"></h3><p class="room-subtitle"></p></div></div><span class="badge room-badge"></span></div>
    <div class="room-main"><div><span class="field-caption">CALIBRATED</span><div class="room-temperature"><span class="room-temp">--</span><span class="unit"> °C</span></div></div><div class="room-target"><span class="field-caption">BASE TARGET</span><strong class="room-target-value">--</strong></div></div>
    <div class="room-metrics"><span class="raw-pill room-raw"></span><span class="raw-pill room-offset"></span><span class="raw-pill room-humidity"></span></div>
    <div class="room-bottom"><div><div class="stepper"><button class="button button-outline" data-action="down" type="button" aria-label="Decrease base target"><svg class="icon"><use href="#i-minus"/></svg></button><button class="button button-outline" data-action="up" type="button" aria-label="Increase base target"><svg class="icon"><use href="#i-plus"/></svg></button><button class="button button-primary button-small" data-action="apply" type="button">Apply</button></div><span class="draft-label"></span></div><div class="room-actions"><button class="button button-quiet icon-button" data-action="info" type="button" aria-label="Room system information" title="Room system information"><svg class="icon"><use href="#i-info"/></svg></button><button class="button button-secondary button-small" data-action="edit" type="button"><svg class="icon"><use href="#i-settings"/></svg> Configure</button></div></div>`;
  return card;
}

function renderRooms() {
  const rooms = state.gatewayOnline && state.status?.centralConnected ? state.rooms.filter(room => room.id !== 0 && room.online) : [], grid = $('roomGrid');
  $('roomCount').textContent = String(rooms.length);
  const existing = new Map([...grid.querySelectorAll('.room-card')].map(card => [Number(card.dataset.roomId), card]));
  grid.querySelector('.empty-state')?.remove();
  if (!rooms.length) {
    existing.forEach(card => card.remove());
    const empty = document.createElement('div');
    empty.className = 'empty-state';
    empty.textContent = !state.gatewayOnline ? 'Room snapshots are unavailable. Reconnect to the gateway.' : !state.status?.centralConnected ? 'CentralUnit is not responding. Connected rooms are unavailable.' : 'No online rooms. Pair a room node from CentralUnit or check its sensor connection.';
    grid.append(empty);
    return;
  }
  for (const room of rooms) {
    let card = existing.get(room.id);
    if (!card) { card = createRoomCard(room.id); grid.append(card); }
    existing.delete(room.id);
    const fresh = state.gatewayOnline && state.status?.centralConnected;
    const pending = state.pendingRooms.get(room.id);
    const draft = state.targetDrafts.get(room.id);
    if (draft?.confirmed && finite(room.target) && Math.abs(room.target - draft.target) < 0.05) state.targetDrafts.delete(room.id);
    const currentDraft = state.targetDrafts.get(room.id);
    const corrected = calibrated(room);
    card.classList.toggle('stale', !fresh);
    card.classList.toggle('offline', fresh && !room.online);
    card.querySelector('.room-name').textContent = room.name;
    card.querySelector('.room-subtitle').textContent = `ID ${room.id} · ${room.id === 1 ? 'RoomUnitServer' : 'Room node'}${state.config?.selectedRoomId === room.id ? ' · configured control' : ''}`;
    setBadge(card.querySelector('.room-badge'), !fresh ? 'STALE' : (room.online ? 'ONLINE' : 'OFFLINE'), !fresh ? 'warn' : (room.online ? 'good' : 'bad'));
    card.querySelector('.room-temp').textContent = finite(corrected) ? corrected.toFixed(1) : '--';
    card.querySelector('.room-target-value').textContent = temperature(currentDraft ? currentDraft.target : (pending ? Number(pending.roomTarget) : room.target));
    card.querySelector('.room-raw').textContent = `Raw ${usableReading(room) ? temperature(room.rawTemperature) : '--'}`;
    card.querySelector('.room-offset').textContent = `Offset ${signedTemperature(room.offset)}`;
    card.querySelector('.room-humidity').textContent = room.online && finite(room.humidity) ? `Humidity ${Math.round(room.humidity)}%` : 'Humidity --';
    card.querySelector('.draft-label').textContent = currentDraft ? (currentDraft.confirmed ? 'Saved · awaiting snapshot' : 'Unsaved target') : (pending ? 'Saved · awaiting snapshot' : (room.scheduleEnabled ? 'Daily schedule enabled' : 'No schedule'));
    const currentTarget = currentDraft?.target ?? (pending ? Number(pending.roomTarget) : room.target);
    card.querySelector('[data-action="down"]').disabled = !canControl() || !finite(currentTarget) || currentTarget <= 5;
    card.querySelector('[data-action="up"]').disabled = !canControl() || !finite(currentTarget) || currentTarget >= 35;
    card.querySelector('[data-action="apply"]').disabled = !canControl() || !currentDraft || currentDraft.confirmed;
    card.querySelector('[data-action="edit"]').disabled = !state.config?.synced;
  }
  existing.forEach(card => card.remove());
}

async function refreshDashboard() {
  if (document.hidden || state.refreshing || state.commandBusy || state.updating) return;
  state.refreshing = true;
  let snapshot;
  try {
    snapshot = await api('/api/dashboard');
    if (!snapshot.status || !snapshot.config || !Array.isArray(snapshot.rooms) || !snapshot.network) throw new Error('Invalid dashboard snapshot');
  } catch (error) {
    state.gatewayFailures++;
    if (state.gatewayFailures >= 3 && state.status && !state.gatewayLossNotified) {
      state.gatewayLossNotified = true;
      notify('Gateway connection lost.');
    }
    state.gatewayOnline = false;
    $('lastUpdated').textContent = 'Update failed · ' + error.message;
    renderStatus();
    renderRooms();
    return;
  } finally {
    state.refreshing = false;
  }
  const previous = state.status, wasOnline = state.gatewayOnline, {status, config, rooms, network} = snapshot;
  state.status = status; state.config = config; state.rooms = rooms; state.network = network; state.gatewayOnline = true;
  state.gatewayFailures = 0;
  if (state.gatewayLossNotified) notify('Gateway connection restored.');
  else if (wasOnline && previous && previous.centralConnected !== status.centralConnected) notify(status.centralConnected ? 'CentralUnit connection restored.' : 'CentralUnit is not responding.');
  state.gatewayLossNotified = false;
  if (wasOnline && previous && typeof previous.relayOn === 'boolean' && typeof status.relayOn === 'boolean' && previous.relayOn !== status.relayOn) notify(status.relayOn ? 'CentralUnit relay switched on.' : 'CentralUnit relay switched off.');
  reconcileSnapshots();
  updateOpenForms();
  $('lastUpdated').textContent = 'Updated ' + new Date().toLocaleTimeString([], {hour:'2-digit', minute:'2-digit', second:'2-digit'});
  renderStatus();
  renderRooms();
}

async function sendCommand(path, values, expectedType, resultId) {
  if (!canControl()) {
    const message = 'CentralUnit is not responding or another command is in progress.';
    if (resultId) showResult(resultId, message, 'error');
    throw new Error(message);
  }
  state.commandBusy = true;
  renderStatus(); renderRooms();
  if (resultId) showResult(resultId, 'Sending to CentralUnit…');
  let sent = false;
  try {
    const options = {method:'POST'};
    if (values) {
      options.headers = {'Content-Type':'application/x-www-form-urlencoded'};
      options.body = new URLSearchParams(values);
    }
    sent = true;
    const accepted = await api(path, options);
    if (!Number.isInteger(accepted.sequence)) throw new Error('Gateway did not provide a command sequence. The change is not confirmed.');
    const deadline = Date.now() + 15000;
    while (Date.now() < deadline) {
      await delay(500);
      const command = await api('/api/command');
      if (command.sequence !== accepted.sequence || command.type !== expectedType) {
        throw new Error('Command status was replaced by another request. Refresh before retrying.');
      }
      if (command.done) {
        if (!command.ok) throw new Error(command.message || 'CentralUnit rejected the change.');
        if (resultId) showResult(resultId, command.message || 'Saved by CentralUnit.', 'ok');
        return command;
      }
    }
    throw new Error('No matching acknowledgement. The change is not confirmed; refresh before retrying.');
  } catch (error) {
    const message = sent && (error.message === 'Gateway request timed out' || error instanceof TypeError)
      ? 'Connection lost while sending. The change may have been applied; refresh before retrying.'
      : error.message;
    if (resultId) showResult(resultId, message, 'error');
    throw new Error(message);
  } finally {
    state.commandBusy = false;
    renderStatus(); renderRooms();
    setTimeout(refreshDashboard, 1000);
  }
}

function readForm(form) {
  const values = {};
  for (const element of form.querySelectorAll('input, select')) {
    if (!element.id || element.type === 'file') continue;
    values[element.id] = element.type === 'checkbox' ? element.checked : element.value;
  }
  return values;
}
function reconcileSnapshots() {
  for (const [id, values] of state.pendingRooms) {
    const room = roomById(id);
    if (room && room.name === values.roomName && room.target === Number(values.roomTarget) && room.offset === Number(values.roomOffset)) state.pendingRooms.delete(id);
  }
  for (const [id, values] of state.pendingSchedules) {
    const room = roomById(id);
    if (room && !!room.scheduleEnabled === values.scheduleEnabled && clockTime(room.dayStart) === values.dayStart && clockTime(room.nightStart) === values.nightStart && room.dayTarget === Number(values.dayTarget) && room.nightTarget === Number(values.nightTarget)) state.pendingSchedules.delete(id);
  }
  const p = state.pendingHeating, c = state.config;
  if (p && c?.synced && c.selectedRoomId === Number(p.controlRoom) && c.mode === Number(p.heatingMode) && c.startDiff === Number(p.startDiff) && c.stopDiff === Number(p.stopDiff) && !!c.openWindow === p.openWindow) state.pendingHeating = null;
}
function writeForm(values) {
  for (const [id, value] of Object.entries(values)) {
    const element = $(id);
    if (!element) continue;
    if (element.type === 'checkbox') element.checked = value;
    else element.value = value;
  }
}
function openDialog(id) { if (!$(id).open) { $(id).showModal(); $(id).scrollTop = 0; } }

function updateOpenForms() {
  const room = roomById(state.activeRoomId);
  if ($('roomDialog').open && room) {
    $('roomDialogTitle').textContent = room.name;
    $('roomDialogSubtitle').textContent = `Device ID ${room.id} · ${state.status?.centralConnected ? (room.online ? 'online' : 'offline') : 'stale snapshot'}`;
    if (!state.roomDrafts.has(room.id) && !state.pendingRooms.has(room.id) && !state.targetDrafts.has(room.id)) {
      writeForm({roomId:room.id, roomName:room.name, roomTarget:room.target, roomOffset:room.offset});
      updateRoomPreview();
    }
    if (!state.scheduleDrafts.has(room.id) && !state.pendingSchedules.has(room.id)) {
      writeForm({scheduleId:room.id, scheduleEnabled:!!room.scheduleEnabled, dayStart:clockTime(room.dayStart), dayTarget:room.dayTarget, nightStart:clockTime(room.nightStart), nightTarget:room.nightTarget});
    }
  }
  const c = state.config;
  if ($('heatingDialog').open && c?.synced && !state.heatingDraft && !state.pendingHeating) {
    writeForm({controlRoom:c.selectedRoomId, heatingMode:c.mode, startDiff:c.startDiff, stopDiff:c.stopDiff, openWindow:!!c.openWindow});
    $('forceOnWarning').classList.toggle('hidden', Number(c.mode) !== 1);
  }
}

function updateRoomPreview() {
  const room = roomById(state.activeRoomId), raw = usableReading(room) ? room.rawTemperature : null;
  const offsetText = $('roomOffset').value;
  const offset = offsetText === '' ? NaN : Number(offsetText);
  $('roomPreview').textContent = finite(raw) && finite(offset) ? temperature(raw + offset) : '--';
}
function openRoom(id) {
  const room = roomById(id);
  if (!room) { toast('Room snapshot is unavailable.', true); return; }
  state.activeRoomId = id;
  $('roomDialogTitle').textContent = room.name;
  $('roomDialogSubtitle').textContent = `Device ID ${id} · ${state.status?.centralConnected ? (room.online ? 'online' : 'offline') : 'stale snapshot'}`;
  const stagedTarget = state.targetDrafts.get(id);
  const roomValues = state.roomDrafts.get(id) || state.pendingRooms.get(id) || {roomId:id, roomName:room.name, roomTarget:room.target, roomOffset:room.offset};
  writeForm(stagedTarget && !state.roomDrafts.has(id) ? {...roomValues, roomTarget:stagedTarget.target} : roomValues);
  writeForm(state.scheduleDrafts.get(id) || state.pendingSchedules.get(id) || {scheduleId:id, scheduleEnabled:!!room.scheduleEnabled, dayStart:clockTime(room.dayStart), dayTarget:room.dayTarget, nightStart:clockTime(room.nightStart), nightTarget:room.nightTarget});
  showResult('roomResult', state.roomDrafts.has(id) || (stagedTarget && !stagedTarget.confirmed) ? 'Unsaved edits restored.' : (state.pendingRooms.has(id) || stagedTarget?.confirmed ? 'Saved; awaiting updated snapshot.' : ''));
  showResult('scheduleResult', state.scheduleDrafts.has(id) ? 'Unsaved edits restored.' : (state.pendingSchedules.has(id) ? 'Saved; awaiting updated snapshot.' : ''));
  updateRoomPreview();
  openDialog('roomDialog');
}
function openHeating() {
  const c = state.config;
  if (!c?.synced) { toast('No CentralUnit settings snapshot is available yet.', true); return; }
  const select = $('controlRoom');
  select.replaceChildren(...state.rooms.filter(room => room.id === 0 || room.online).map(room => {
    const option = document.createElement('option');
    option.value = room.id; option.textContent = `${room.name} · ID ${room.id}`;
    return option;
  }));
  if (![...select.options].some(option => Number(option.value) === c.selectedRoomId)) {
    const missing = document.createElement('option');
    missing.value = c.selectedRoomId; missing.textContent = `Room ${c.selectedRoomId} · offline or snapshot unavailable`; select.append(missing);
  }
  writeForm(state.heatingDraft || state.pendingHeating || {controlRoom:c.selectedRoomId, heatingMode:c.mode, startDiff:c.startDiff, stopDiff:c.stopDiff, openWindow:!!c.openWindow});
  $('forceOnWarning').classList.toggle('hidden', $('heatingMode').value !== '1');
  showResult('heatingResult', state.heatingDraft ? 'Unsaved edits restored.' : (state.pendingHeating ? 'Saved; awaiting updated snapshot.' : ''));
  openDialog('heatingDialog');
}
function openNetwork() {
  const n = state.network;
  if (state.networkDraft) writeForm(state.networkDraft);
  else if (n) writeForm({staSsid:n.ssid, staPassword:'', apSsid:n.apSsid, apPassword:'', minSecurity:n.minSecurity, internetAccessEnabled:n.internetAccessEnabled?'1':'0', updateSource:n.updateSource||'github_direct', githubUpdateUrl:n.githubUpdateUrl||'https://github.com/sickplanet/thermal-anarchy', releaseChannel:n.releaseChannel||'dev'});
  showResult('networkResult', state.networkDraft ? 'Unsaved edits restored.' : '');
  openDialog('networkDialog');
}
function renderDeviceInfo() {
  const id = state.activeInfoId, s = state.status, room = roomById(id);
  const fresh = state.gatewayOnline && !!s?.centralConnected;
  const values = id === 0 ? [
    ['Device', 'CentralUnit'], ['ESP-NOW MAC', s?.centralMac || '--'],
    ['Firmware', fresh ? (s?.centralFirmware || '--') : '--'], ['Reset reason', fresh ? (s?.centralResetReason || '--') : '--'],
    ['Board', fresh ? (s?.centralBoardModel || '--') : '--'],
    ['Chip', fresh && s?.centralChipModel ? `${s.centralChipModel} · rev ${s.centralChipRevision ?? '--'}` : '--'],
    ['CPU', fresh && finite(s?.centralCpuFreqMHz) ? `${s.centralCpuFreqMHz} MHz · ${s.centralCpuCores || '?'} core(s)` : '--'],
    ['Flash / speed', fresh && finite(s?.centralFlashSize) ? `${memory(s.centralFlashSize)} · ${s.centralFlashSpeedMHz || '--'} MHz` : '--'],
    ['Sketch / free app space', fresh && finite(s?.centralSketchSize) ? `${memory(s.centralSketchSize)} / ${memory(s.centralFreeSketchSpace)}` : '--'],
    ['SDK', fresh ? (s?.centralSdkVersion || '--') : '--'],
    ['Connection', fresh ? 'Responding' : 'Unavailable'],
    ['Uptime', fresh ? uptime(s?.centralUptime) : '--'],
    ['Free heap', fresh ? memory(s?.centralFreeHeap) : '--'],
    ['PSRAM', fresh ? `${memory(s?.centralFreePsram)} free / ${memory(s?.centralPsramSize)} total` : '--'],
    ['Wi-Fi', fresh ? (s?.centralWifiConnected ? `${s.centralWifiSsid || 'Connected'} · ${s.centralWifiRssi} dBm · ch ${s.centralWifiChannel}` : 'Disconnected') : '--'],
    ['IP address', fresh && s?.centralWifiConnected ? (s.centralIp || '--') : '--'],
    ['OTA', fresh ? (s?.centralOtaSupported ? 'Supported' : 'Unavailable') : '--']
  ] : id === 1 ? [
    ['Device', 'RoomUnitServer'], ['ESP-NOW MAC', s?.gatewayMac || '--'],
    ['Firmware', s?.firmwareVersion || '--'], ['Reset reason', s?.resetReason || '--'],
    ['Board', 'DOIT ESP32 DevKit V1'],
    ['Chip', s?.chipModel ? `${s.chipModel} · rev ${s.chipRevision || '--'}` : 'ESP32'],
    ['CPU / flash', s?.cpuFreqMHz ? `${s.cpuFreqMHz} MHz · ${memory(s.flashSize)}` : '--'],
    ['Flash speed', finite(s?.flashSpeedMHz) ? `${s.flashSpeedMHz} MHz` : '--'],
    ['Sketch size', memory(s?.sketchSize)],
    ['SDK', s?.sdkVersion || '--'], ['Free flash', s?.flashSize ? memory(s.flashSize - (s.sketchSize || 0)) : '--'],
    ['Wi-Fi', s?.staConnected ? `${s.ssid} · ${s.rssi} dBm` : (s?.apActive ? 'Fallback AP' : 'Disconnected')],
    ['IP address', s?.staConnected ? s.ip : (s?.apActive ? s.apIp : '--')],
    ['Uptime', uptime(s?.uptime)], ['Free heap', memory(s?.freeHeap)], ['Free PSRAM', memory(s?.gatewayFreePsram)],
    ['OTA', 'Supported']
  ] : [
    ['Device', room?.name || `Room ${id}`], ['ESP-NOW MAC', fresh ? room?.mac || '--' : '--'],
    ['Connection', fresh && room?.online ? 'Online' : 'Unavailable'],
    ['Firmware', room?.firmwareVersion || '--'], ['Reset reason', room?.resetReason || '--'],
    ['Board', room?.boardModel || '--'],
    ['Chip', room?.chipModel ? `${room.chipModel} · rev ${room.chipRevision ?? '--'}` : '--'],
    ['CPU', finite(room?.cpuFreqMHz) ? `${room.cpuFreqMHz} MHz · ${room.cpuCores || '?'} core(s)` : '--'],
    ['Flash / sketch', finite(room?.flashSize) ? `${memory(room.flashSize)} / ${memory(room.sketchSize)}` : '--'],
    ['SDK', room?.sdkVersion || '--'],
    ['Uptime at last reading', fresh ? uptime(room?.nodeUptime) : '--'],
    ['Last sensor reading', fresh && finite(room?.lastSeen) ? `${room.lastSeen} s ago` : '--'],
    ['ESP-NOW RSSI at CentralUnit', fresh && room?.online ? `${room.rssi} dBm` : '--'],
    ['Free heap', fresh ? memory(room?.freeHeap) : '--'], ['PSRAM', fresh ? `${memory(room?.freePsram)} / ${memory(room?.psramSize)}` : '--'],
    ['Wi-Fi', room?.wifiConnected ? `${room.wifiSsid || 'Connected'} · ${room.wifiRssi} dBm · ch ${room.wifiChannel}` : 'Disconnected'],
    ['IP address', room?.wifiConnected ? (room.ipAddress || '--') : '--'],
    ['OTA', room?.otaSupported ? 'Supported' : 'Unavailable']
  ];
  $('infoDialogTitle').textContent = id === 0 ? 'CentralUnit · ESP32 System Info' : `${room?.name || 'Room'} · ESP32 System Info`;
  $('infoDialogSubtitle').textContent = `Device ID ${id}`;
  $('deviceInfo').replaceChildren(...values.map(([label, value]) => {
    const item = document.createElement('div'), term = document.createElement('dt'), description = document.createElement('dd');
    term.textContent = label; description.textContent = value; item.append(term, description); return item;
  }));
  const partitionRoot=$('partitionDiagnostics');
  if(partitionRoot){
    const partitions=id===1?s?.partitions:id===0?s?.centralPartitions:room?.partitions;
    if(Array.isArray(partitions) && partitions.length){
      const total=partitions.reduce((n,p)=>n+(finite(p.size)?p.size:0),0);
      const colors=['#3b82f6','#06b6d4','#8b5cf6','#22c55e','#f59e0b','#ef4444'];
      partitionRoot.innerHTML='<h3>Flash partitions</h3>'+
        '<div class="partition-chart"><div class="partition-labels">'+partitions.map(p=>{
          const percent=total?(p.size/total)*100:0;
          return `<span style="flex:${percent} 1 0" title="${escapeHtml(p.name||'partition')} · ${memory(p.size)}">${escapeHtml(p.name||'partition')} · ${Math.round(p.size/1024)} KiB</span>`;
        }).join('')+'</div><div class="partition-track">'+partitions.map((p,index)=>{
          const percent=total?(p.size/total)*100:0;
          return `<i style="flex:${percent} 1 0;background:${colors[index%colors.length]}" title="${escapeHtml(p.name||'partition')} · ${memory(p.size)}"></i>`;
        }).join('')+'</div></div>'+
        '<table class="partition-table"><thead><tr><th>Name</th><th>Type</th><th>Offset</th><th>Size</th></tr></thead><tbody>'+
        partitions.map(p=>`<tr><td>${escapeHtml(p.name||'')}</td><td>${escapeHtml(p.type||'')}</td><td>0x${Number(p.offset||0).toString(16)}</td><td>${memory(p.size)}</td></tr>`).join('')+
        '</tbody></table>';
    }else{
      partitionRoot.innerHTML='';
    }
  }
  const updateButton=$('deviceUpdateButton');
  const supported=id===1?true:id===0?!!s?.centralOtaSupported:!!room?.otaSupported;
  const configProfile=id===0?s?.centralNextProfile:id===1?s?.serverNextProfile:room?.nextProfile;
  const internetAllowed=id===0?s?.centralInternetAllowed:id===1?s?.serverInternetAllowed:room?.internetAccessEnabled;
  $('deviceNextProfile').value=configProfile|| (id===0?'Central':id===1?'Server':'Room');
  $('deviceInternetAccess').value=internetAllowed?'1':'0';
  updateButton.disabled=state.commandBusy||state.updating||!state.gatewayOnline||(id!==1&& !fresh)||!supported;
  updateButton.textContent=`Update ${id===0?'CentralUnit':id===1?'RoomUnitServer':(room?.name||'this board')} from GitHub`;
  $('deviceUpdateHint').textContent=!supported?'OTA is not reported as supported by this board.':id===0&&s?.relayOn?'CentralUnit OTA is safety-blocked until the boiler relay is off.':'Checks GitHub for the selected board profile, then starts an OTA update without erasing configuration.';
}
function openDeviceInfo(id) {
  state.activeInfoId = id;
  showResult('deviceUpdateResult','');
  showResult('deviceConfigResult','');
  renderDeviceInfo();
  openDialog('infoDialog');
}

$('roomGrid').addEventListener('click', async event => {
  const button = event.target.closest('button[data-action]'), card = event.target.closest('.room-card');
  if (!button || !card) return;
  const id = Number(card.dataset.roomId), room = roomById(id), action = button.dataset.action;
  if (!room) return;
  if (action === 'info') { openDeviceInfo(id); return; }
  if (action === 'edit') { openRoom(id); return; }
  if (!canControl()) { toast('CentralUnit is not responding.', true); return; }
  if (action === 'up' || action === 'down') {
    const pending = state.pendingRooms.get(id);
    const base = state.targetDrafts.get(id)?.target ?? (pending ? Number(pending.roomTarget) : room.target);
    const target = Math.min(35, Math.max(5, Math.round((base + (action === 'up' ? 0.5 : -0.5)) * 10) / 10));
    state.targetDrafts.set(id, {target, confirmed:false});
    renderRooms();
  } else if (action === 'apply') {
    const draft = state.targetDrafts.get(id);
    if (!draft) return;
    try {
      const pending = state.pendingRooms.get(id);
      const name = pending?.roomName ?? room.name, offset = pending?.roomOffset ?? room.offset;
      await sendCommand('/api/room', {id, name, target:draft.target, offset}, 5);
      state.pendingRooms.set(id, {roomId:id, roomName:name, roomTarget:draft.target, roomOffset:offset});
      draft.confirmed = true;
      toast('Target saved by CentralUnit. Waiting for the updated snapshot.');
      renderRooms();
    } catch (error) { toast(error.message, true); }
  }
});

for (const [formId, save] of [
  ['roomForm', () => state.roomDrafts.set(state.activeRoomId, readForm($('roomForm')))],
  ['scheduleForm', () => state.scheduleDrafts.set(state.activeRoomId, readForm($('scheduleForm')))],
  ['heatingForm', () => { state.heatingDraft = readForm($('heatingForm')); }],
  ['networkForm', () => { state.networkDraft = readForm($('networkForm')); }]
]) {
  $(formId).addEventListener('input', save);
  $(formId).addEventListener('change', save);
}
$('roomOffset').addEventListener('input', updateRoomPreview);
$('heatingMode').addEventListener('change', () => $('forceOnWarning').classList.toggle('hidden', $('heatingMode').value !== '1'));

$('roomForm').addEventListener('submit', async event => {
  event.preventDefault();
  const form = event.currentTarget, values = new FormData(form), id = Number(values.get('id'));
  const name = String(values.get('name')).trim();
  if (!name || new TextEncoder().encode(name).length >= 20) { showResult('roomResult', 'Name must contain 1–19 UTF-8 bytes.', 'error'); toast('Name must contain 1–19 UTF-8 bytes.', true); return; }
  $('roomName').value = name;
  values.set('name', name);
  const submitted = readForm(form);
  submitted.roomName = name;
  try {
    await sendCommand('/api/room', values, 5, 'roomResult');
    state.pendingRooms.set(id, submitted);
    if (JSON.stringify(readForm(form)) === JSON.stringify(submitted)) state.roomDrafts.delete(id);
    else showResult('roomResult', 'Submitted settings saved; newer edits are not saved.', 'ok');
    state.targetDrafts.delete(id);
    toast('Room settings saved by CentralUnit.');
  } catch (error) { toast(error.message, true); }
});
$('scheduleForm').addEventListener('submit', async event => {
  event.preventDefault();
  const form = event.currentTarget, values = new FormData(form), id = Number(values.get('id'));
  values.set('enabled', $('scheduleEnabled').checked ? '1' : '0');
  const submitted = readForm(form);
  try {
    await sendCommand('/api/schedule', values, 10, 'scheduleResult');
    state.pendingSchedules.set(id, submitted);
    if (JSON.stringify(readForm(form)) === JSON.stringify(submitted)) state.scheduleDrafts.delete(id);
    else showResult('scheduleResult', 'Submitted schedule saved; newer edits are not saved.', 'ok');
    toast('Schedule saved by CentralUnit.');
  }
  catch (error) { toast(error.message, true); }
});
$('heatingForm').addEventListener('submit', async event => {
  event.preventDefault();
  const form = event.currentTarget, values = new FormData(form);
  values.set('openWindow', $('openWindow').checked ? '1' : '0');
  values.set('seasonalAllowed', state.config?.seasonalAllowed ? '1' : '0');
  const submitted = readForm(form);
  try {
    await sendCommand('/api/thermostat', values, 9, 'heatingResult');
    state.pendingHeating = submitted;
    if (JSON.stringify(readForm(form)) === JSON.stringify(submitted)) state.heatingDraft = null;
    else showResult('heatingResult', 'Submitted settings saved; newer edits are not saved.', 'ok');
    toast('Heating settings saved by CentralUnit.');
    renderStatus();
  }
  catch (error) { toast(error.message, true); }
});
$('networkForm').addEventListener('submit', async event => {
  event.preventDefault();
  if (state.updating || state.commandBusy) { showResult('networkResult', 'Wait for the current operation to finish.', 'error'); return; }
  const encoder = new TextEncoder();
  for (const [id, limit, label] of [['staSsid',32,'Router SSID'],['apSsid',32,'Fallback AP name'],['staPassword',64,'Router password'],['apPassword',63,'Fallback AP password']]) {
    if (encoder.encode($(id).value).length > limit) { showResult('networkResult', `${label} exceeds ${limit} UTF-8 bytes.`, 'error'); return; }
  }
  const button = event.currentTarget.querySelector('button[type=submit]');
  button.disabled = true;
  try {
    showResult('networkResult', 'Saving; the gateway will restart…');
    await api('/api/network', {method:'POST', headers:{'Content-Type':'application/x-www-form-urlencoded'}, body:new URLSearchParams(new FormData(event.currentTarget))});
    state.networkDraft = null;
    $('staPassword').value = ''; $('apPassword').value = '';
    showResult('networkResult', 'Saved. Reconnect to the router or fallback AP after restart.', 'ok');
    toast('Network settings saved. The gateway is restarting.');
  } catch (error) { showResult('networkResult', error.message + ' Check the connection before retrying.', 'error'); toast(error.message, true); }
  finally { button.disabled = false; }
});
$('checkGithubUpdate').addEventListener('click', async () => {
  const button=$('checkGithubUpdate');
  button.disabled=true;
  $('githubUpdateStatus').textContent='Checking GitHub releases…';
  try {
    const result=await api('/api/update/check');
    $('githubUpdateStatus').textContent=result.available ? `Update available: ${result.tag}` : (result.status||'No compatible release found.');
    $('githubUpdateButton').disabled=!result.available;
  } catch(error) {
    $('githubUpdateStatus').textContent=error.message;
  } finally {
    button.disabled=false;
  }
});
$('githubUpdateButton').addEventListener('click', async () => {
  if(state.updating || state.commandBusy) return;
  state.updating=true;
  $('githubUpdateButton').disabled=true;
  $('githubUpdateStatus').textContent='Downloading and verifying OTA image. Do not disconnect power…';
  try {
    await api('/api/update/github',{method:'POST'},180000);
    $('githubUpdateStatus').textContent='Firmware accepted. The gateway is restarting.';
    toast('GitHub OTA firmware accepted. Restarting.');
  } catch(error) {
    $('githubUpdateStatus').textContent=error.message;
    toast(error.message,true);
  } finally {
    state.updating=false;
  }
});
$('updateForm').addEventListener('submit', async event => {
  event.preventDefault();
  if (state.updating || state.commandBusy) { showResult('updateResult', 'Wait for the current operation to finish.', 'error'); return; }
  state.updating = true;
  const button = event.currentTarget.querySelector('button[type=submit]');
  button.disabled = true;
  renderStatus(); renderRooms();
  try {
    showResult('updateResult', 'Uploading. Do not disconnect power…');
    await api('/api/update', {method:'POST', headers:{'X-ThermalAnarchy-Upload':'1'}, body:new FormData(event.currentTarget)}, 180000);
    showResult('updateResult', 'Firmware accepted. The gateway is restarting.', 'ok');
    toast('Firmware accepted. The gateway is restarting.');
  } catch (error) { showResult('updateResult', error.message + ' Check the gateway before retrying.', 'error'); toast(error.message, true); }
  finally { state.updating = false; button.disabled = false; renderStatus(); renderRooms(); }
});

$('centralSettingsButton').addEventListener('click', () => openRoom(0));
$('centralGearButton').addEventListener('click', () => openRoom(0));
$('centralInfoButton').addEventListener('click', () => openDeviceInfo(0));
$('saveDeviceConfig').addEventListener('click', async () => {
  const id=state.activeInfoId,button=$('saveDeviceConfig');
  if(id===null||id===undefined)return;
  button.disabled=true;
  try{
    const result=await api('/api/device-config',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams({id,profile:$('deviceNextProfile').value,internetAccessEnabled:$('deviceInternetAccess').value})});
    showResult('deviceConfigResult',Number.isInteger(result.sequence)?'Policy saved and command sent to the board.':'Board update policy saved.','ok');
    await refreshDashboard();renderDeviceInfo();
  }catch(error){showResult('deviceConfigResult',error.message,'error');toast(error.message,true);}
  finally{button.disabled=false;}
});
$('deviceUpdateButton').addEventListener('click', async () => {
  const id=state.activeInfoId,button=$('deviceUpdateButton');
  if(id===null||id===undefined||button.disabled)return;
  button.disabled=true;showResult('deviceUpdateResult','Checking GitHub and starting the selected board update…');
  try{
    if(id===1){
      state.updating=true;
      const result=await api('/api/update/device',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams({id})},180000);
      showResult('deviceUpdateResult',`Firmware ${result.tag||''} accepted. RoomUnitServer is restarting.`,'ok');
    }else{
      await sendCommand('/api/update/device',{id},19);
      showResult('deviceUpdateResult','Update request accepted by CentralUnit. The target board is downloading firmware.','ok');
    }
  }catch(error){showResult('deviceUpdateResult',error.message,'error');toast(error.message,true);}
  finally{state.updating=false;button.disabled=false;renderDeviceInfo();}
});
document.querySelectorAll('[data-mode]').forEach(button => button.addEventListener('click', async () => {
  const c = state.config, mode = Number(button.dataset.mode);
  if (!c?.synced || mode === c.mode || !canControl() || state.pendingHeating || state.heatingDraft) return;
  const submitted = {controlRoom:c.selectedRoomId, heatingMode:mode, startDiff:c.startDiff, stopDiff:c.stopDiff, openWindow:!!c.openWindow};
  try {
    await sendCommand('/api/thermostat', {selectedRoom:c.selectedRoomId, mode, startDiff:c.startDiff, stopDiff:c.stopDiff, openWindow:c.openWindow ? '1' : '0', seasonalAllowed:c.seasonalAllowed ? '1' : '0'}, 9);
    state.pendingHeating = submitted;
    toast('Mode saved by CentralUnit; waiting for its updated state.');
    renderStatus();
  } catch (error) { toast(error.message, true); }
}));
$('notificationsButton').addEventListener('click', async () => {
  if (!window.isSecureContext || !('Notification' in window)) {
    toast('Browser notifications require a supported browser and HTTPS or localhost. In-page toasts remain available.', true);
    return;
  }
  try {
    const permission = await Notification.requestPermission();
    state.notificationsEnabled = permission === 'granted';
    $('notificationsButton').querySelector('strong').textContent = state.notificationsEnabled ? 'Notifications enabled' : 'Enable notifications';
    toast(state.notificationsEnabled ? 'Browser notifications enabled while this page is open.' : 'Browser notifications were not enabled.', !state.notificationsEnabled);
  } catch (error) { toast('Could not enable notifications: ' + error.message, true); }
});
for (const id of ['heatingButton','quickHeating']) $(id).addEventListener('click', openHeating);
for (const id of ['networkButton','detailsButton','quickNetwork']) $(id).addEventListener('click', openNetwork);
document.querySelectorAll('[data-close]').forEach(button => button.addEventListener('click', () => {
  if (state.commandBusy || state.updating) { toast('Wait for the current operation to finish.'); return; }
  $(button.dataset.close).close();
}));
document.querySelectorAll('dialog').forEach(dialog => dialog.addEventListener('cancel', event => {
  if (state.commandBusy || state.updating) { event.preventDefault(); toast('Wait for the current operation to finish.'); }
}));
$('refreshButton').addEventListener('click', refreshDashboard);
$('logoutButton').addEventListener('click', async () => {
  try { await api('/api/logout', {method:'POST'}); window.location.replace('/login'); }
  catch (error) { toast(error.message, true); }
});
$('requestStateButton').addEventListener('click', async () => {
  if (state.commandBusy || state.updating) { showResult('refreshResult', 'Wait for the current operation to finish.', 'error'); return; }
  try {
    await api('/api/refresh', {method:'POST'});
    showResult('refreshResult', 'CentralUnit snapshot requested.', 'ok');
    setTimeout(refreshDashboard, 1200);
  } catch (error) { showResult('refreshResult', error.message, 'error'); }
});
$('pairButton').addEventListener('click', async () => {
  try { await sendCommand('/api/pair', null, 14); toast('Pairing window opened for 60 seconds. Start pairing on the room node.'); }
  catch (error) { toast(error.message, true); }
});

refreshDashboard();
setInterval(refreshDashboard, 5000);
document.addEventListener('visibilitychange', () => { if (!document.hidden) refreshDashboard(); });
