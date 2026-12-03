import { ESPLoader, Transport } from "https://unpkg.com/esptool-js@0.4.1/bundle.js";

let REPOSITORY = "";
let DEFAULT_BRANCH = "dev";
const EXPECTED_CHIP = "ESP32";
const FLASH_SIZE = 4 * 1024 * 1024;
const EXPECTED_PARTITIONS = [
  ["nvs", 0x9000, 0x5000],
  ["otadata", 0xe000, 0x2000],
  ["ota_0", 0x10000, 0x180000],
  ["ota_1", 0x190000, 0x180000],
  ["spiffs", 0x310000, 0xf0000],
];
const $ = id => document.getElementById(id);
const state = { releases: [], release: null, port: null, loader: null, transport: null, chip: null, flashSize: 0, partitions: [], currentProfile: null, currentVersion: null };

function log(message) {
  $("log").textContent += `\n${new Date().toLocaleTimeString()}  ${message}`;
  $("log").scrollTop = $("log").scrollHeight;
}
function setLog(message) { $("log").textContent = message; }
function bytes(value) { return `${Math.round(value / 1024)} KiB`; }
function hex(value) { return `0x${Number(value).toString(16).padStart(6, "0")}`; }
async function api(path) {
  const response = await fetch(`https://api.github.com/repos/${REPOSITORY}${path}`, {
    headers: { Accept: "application/vnd.github+json", "X-GitHub-Api-Version": "2022-11-28" }
  });
  if (!response.ok) throw new Error(`GitHub API HTTP ${response.status}`);
  return response.json();
}
async function loadReleases() {
  try {
    const configResponse = await fetch("config.json", { cache: "no-store" });
    if (!configResponse.ok) throw new Error(`Configuration HTTP ${configResponse.status}`);
    const config = await configResponse.json();
    const match = String(config.githubUpdateUrl || "").match(/^https?:\/\/github\.com\/([^/]+\/[^/]+?)(?:\.git)?\/?$/i);
    if (!match) throw new Error("config.json githubUpdateUrl must be a GitHub repository URL");
    REPOSITORY = match[1];
    DEFAULT_BRANCH = config.defaultBranch === "main" ? "main" : "dev";
    $("branch").value = DEFAULT_BRANCH;
    $("repositoryLink").href = config.githubUpdateUrl;
    state.releases = await api("/releases?per_page=50");
    renderVersions();
  } catch (error) {
    $("releaseSummary").textContent = `Could not load releases: ${error.message}`;
    log(error.message);
  }
}
function renderVersions() {
  const dev = $("branch").value === "dev";
  const releases = state.releases
    .filter(release => dev ? release.tag_name.startsWith("dev-v") : release.tag_name.startsWith("v") && !release.tag_name.startsWith("dev-v"))
    .sort((left, right) => right.tag_name.localeCompare(left.tag_name, undefined, { numeric: true }));
  $("version").replaceChildren(...releases.map(release => new Option(`${release.tag_name} · ${new Date(release.published_at).toLocaleDateString()}`, release.tag_name)));
  $("version").disabled = !releases.length;
  if (!releases.length) {
    $("version").append(new Option(`No ${dev ? "dev" : "stable"} releases`, ""));
    $("releaseSummary").textContent = "No compatible GitHub release is available.";
    return;
  }
  selectRelease();
}
function asset(release, suffix) {
  return release.assets.find(item => item.name.endsWith(suffix));
}
function applicationAsset(release, profile) {
  const expression = new RegExp(`^${profile}-[^/]+\\.bin$`);
  return release?.assets.find(item => expression.test(item.name) && !item.name.endsWith(".bootloader.bin") && !item.name.endsWith(".partitions.bin") && !item.name.endsWith(".boot-app0.bin") && !item.name.endsWith(".littlefs.bin"));
}
function selectRelease() {
  state.release = state.releases.find(release => release.tag_name === $("version").value) || null;
  if (!state.release) return;
  const profile = $("profile").value;
  const app = applicationAsset(state.release, profile);
  const littleFs = state.release.assets.find(item => new RegExp(`^${profile}-.*\\.littlefs\\.bin$`).test(item.name));
  $("releaseSummary").textContent = app ? `${app.name} · ${bytes(app.size)}${littleFs ? ` · ${littleFs.name} · ${bytes(littleFs.size)}` : " · application only"}` : `This release has no ${profile} binary.`;
  $("includeLittleFs").disabled = !littleFs;
  updateChecks();
}
function parsePartitions(data) {
  const view = new DataView(data.buffer, data.byteOffset, data.byteLength);
  const decoder = new TextDecoder();
  const partitions = [];
  for (let offset = 0; offset + 32 <= data.length; offset += 32) {
    const magic = view.getUint16(offset, true);
    if (magic === 0xffff) break;
    if (magic !== 0x50aa) continue;
    const labelBytes = data.slice(offset + 12, offset + 28);
    const nul = labelBytes.indexOf(0);
    partitions.push({
      label: decoder.decode(nul >= 0 ? labelBytes.slice(0, nul) : labelBytes),
      offset: view.getUint32(offset + 4, true),
      size: view.getUint32(offset + 8, true),
      type: data[offset + 2],
    });
  }
  return partitions;
}
async function readRunningIdentity(port) {
  let reader;
  const started = performance.now();
  let text = "";
  await port.open({ baudRate: 115200, bufferSize: 65536 });
  try {
    reader = port.readable.getReader();
    await port.setSignals({ dataTerminalReady: true, requestToSend: true });
    await new Promise(resolve => setTimeout(resolve, 100));
    await port.setSignals({ dataTerminalReady: true, requestToSend: false });
    while (performance.now() - started < 3500) {
      const result = await Promise.race([reader.read(), new Promise(resolve => setTimeout(() => resolve({ timeout: true }), 300))]);
      if (result?.timeout) continue;
      if (result.done) break;
      text += new TextDecoder().decode(result.value);
      if (/Profile:\\s*\\w+/.test(text) && /Firmware:\\s*\\S+/.test(text)) break;
    }
  } finally {
    if (reader) {
      try { await reader.cancel(); } catch {}
      reader.releaseLock();
    }
    await port.close();
  }
  state.currentProfile = text.match(/Profile:\\s*(CentralServer|Central|Server|Room)/)?.[1] || null;
  state.currentVersion = text.match(/Firmware:\\s*([^\r\n]+)/)?.[1]?.trim() || null;
  log(state.currentProfile ? `Detected running firmware ${state.currentProfile} ${state.currentVersion || ""}` : "Running firmware identity was not reported; explicit profile confirmation will be required.");
}
async function connectBoard() {
  if (!("serial" in navigator)) throw new Error("Web Serial is unavailable. Use current Chrome or Edge over HTTPS or localhost.");
  $("connect").disabled = true;
  setLog("Select the ESP32 serial port.");
  try {
    state.port = await navigator.serial.requestPort();
    await readRunningIdentity(state.port);
    state.transport = new Transport(state.port, true);
    state.loader = new ESPLoader({
      transport: state.transport,
      baudrate: 115200,
      debugLogging: false,
      terminal: { clean: () => {}, write: message => log(String(message)), writeLine: message => log(String(message)) },
    });
    log("Connecting to ESP32 ROM bootloader…");
    state.chip = await state.loader.main();
    state.flashSize = state.loader.flashSizeBytes(await state.loader.detectFlashSize());
    state.partitions = parsePartitions(await state.loader.readFlash(0x8000, 0x1000));
    renderDevice();
    updateChecks();
    log(`Connected: ${state.chip}, ${bytes(state.flashSize)} flash, ${state.partitions.length} partitions.`);
  } catch (error) {
    log(`Connect failed: ${error.message}`);
    if (state.transport) {
      try { await state.transport.disconnect(); } catch {}
    }
    throw error;
  } finally {
    $("connect").disabled = false;
  }
}
function renderDevice() {
  $("deviceReport").classList.remove("empty");
  $("deviceReport").innerHTML = `<div class="device-grid">
    <div><span>Chip</span><strong>${state.chip || "Unknown"}</strong></div>
    <div><span>Flash</span><strong>${state.flashSize ? bytes(state.flashSize) : "Unknown"}</strong></div>
    <div><span>Installed profile</span><strong>${state.currentProfile || "Not reported"}</strong></div>
    <div><span>Installed version</span><strong>${state.currentVersion || "Not reported"}</strong></div>
    <div><span>Partitions</span><strong>${state.partitions.length || "Unknown"}</strong></div>
    <div><span>Layout</span><strong>${state.partitions.map(p => `${p.label} ${hex(p.offset)}`).join("<br>") || "Unknown"}</strong></div>
  </div>`;
}
function checkItem(kind, text) { return `<div class="check-item ${kind}">${kind === "ok" ? "✓" : kind === "error" ? "✕" : "⚠"} ${text}</div>`; }
function updateChecks() {
  const checks = [];
  const selected = $("profile").value;
  const release = state.release;
  const app = applicationAsset(release, selected);
  const littleFs = release?.assets.find(item => new RegExp(`^${selected}-.*\\.littlefs\\.bin$`).test(item.name));
  if (!state.loader) checks.push(checkItem("pending", "Connect a board to run compatibility checks."));
  else {
    checks.push(checkItem(String(state.chip).includes(EXPECTED_CHIP) ? "ok" : "error", String(state.chip).includes(EXPECTED_CHIP) ? `${state.chip} is supported.` : `${state.chip} is not an ESP32 classic target.`));
    checks.push(checkItem(state.flashSize === FLASH_SIZE ? "ok" : "error", state.flashSize === FLASH_SIZE ? "4 MB flash size matches the release." : `Expected 4 MB flash but detected ${state.flashSize ? bytes(state.flashSize) : "unknown"}.`));
    const layoutMatches = EXPECTED_PARTITIONS.every(expected => state.partitions.some(actual => actual.label === expected[0] && actual.offset === expected[1] && actual.size === expected[2]));
    checks.push(checkItem(layoutMatches ? "ok" : "error", layoutMatches ? "Partition offsets and sizes match heater_control." : "Partition layout differs; stop and migrate with the documented USB recovery process."));
    if (state.currentProfile && state.currentProfile !== selected) checks.push(checkItem("warn", `Installed profile is ${state.currentProfile}; ${selected} is a role-changing flash.`));
    else if (!state.currentProfile) checks.push(checkItem("warn", "Installed profile could not be read. Confirm the wiring and role manually."));
    else checks.push(checkItem("ok", `${selected} matches the installed role.`));
    checks.push(checkItem(state.currentVersion ? "ok" : "warn", state.currentVersion ? `Running firmware version: ${state.currentVersion}` : "Running firmware version could not be read."));
  }
  checks.push(checkItem(app ? "ok" : "error", app ? `Selected application asset: ${app.name} (${bytes(app.size)})` : `No ${selected} application asset in this release.`));
  if (["Server", "CentralServer"].includes(selected)) checks.push(checkItem(littleFs && $("includeLittleFs").checked ? "ok" : "warn", littleFs && $("includeLittleFs").checked ? `LittleFS asset included: ${littleFs.name}` : "This profile has a web UI; LittleFS flashing is disabled or unavailable."));
  $("checks").innerHTML = checks.join("");
  const roleChange = !!state.currentProfile && state.currentProfile !== selected;
  const roleUnknown = !!state.loader && !state.currentProfile;
  $("roleConfirm").classList.toggle("hidden", !state.loader || (!roleChange && !roleUnknown));
  const compatible = state.loader && String(state.chip).includes(EXPECTED_CHIP) && state.flashSize === FLASH_SIZE &&
    EXPECTED_PARTITIONS.every(expected => state.partitions.some(actual => actual.label === expected[0] && actual.offset === expected[1] && actual.size === expected[2]));
  const profileConfirmed = state.currentProfile === selected || (roleChange || roleUnknown) && $("allowProfileChange").checked;
  $("flash").disabled = !(compatible && app && profileConfirmed);
  $("flash").textContent = compatible && app ? `Flash ${selected} ${release.tag_name}` : "Resolve checks before flashing";
}
async function downloadAsset(release, suffix) {
  const item = release.assets.find(candidate => candidate.name.endsWith(suffix));
  if (!item) throw new Error(`Missing release asset: ${suffix}`);
  const response = await fetch(item.url, { headers: { Accept: "application/octet-stream", "X-GitHub-Api-Version": "2022-11-28" } });
  if (!response.ok) throw new Error(`Download failed for ${item.name}: HTTP ${response.status}`);
  return new Uint8Array(await response.arrayBuffer());
}
async function flashBoard() {
  const profile = $("profile").value;
  const version = state.release.tag_name.replace(/^dev-v|^v/, "");
  const files = [
    { suffix: `.bootloader.bin`, address: 0x1000, label: "bootloader" },
    { suffix: `.partitions.bin`, address: 0x8000, label: "partition table" },
    { suffix: `.boot-app0.bin`, address: 0xe000, label: "OTA boot selector" },
    { suffix: `.bin`, address: 0x10000, label: "application" },
  ].map(item => ({ ...item, suffix: `${profile}-${version}${item.suffix}` }));
  if ($("includeLittleFs").checked && ["Server", "CentralServer"].includes(profile)) files.push({ suffix: `${profile}-${version}.littlefs.bin`, address: 0x310000, label: "LittleFS web assets" });
  $("flash").disabled = true;
  $("progressWrap").classList.remove("hidden");
  $("progressBar").style.width = "0%";
  try {
    const fileArray = [];
    for (let index = 0; index < files.length; index++) {
      log(`Downloading ${files[index].label}…`);
      const data = await downloadAsset(state.release, files[index].suffix);
      fileArray.push({ data, address: files[index].address });
      $("progressBar").style.width = `${((index + 1) / files.length) * 10}%`;
    }
    log("Writing flash. Do not disconnect the board.");
    await state.loader.writeFlash({
      fileArray,
      flashMode: "dio",
      flashFreq: "40m",
      flashSize: "4MB",
      eraseAll: false,
      compress: true,
      reportProgress: (_fileIndex, written, total) => {
        $("progressBar").style.width = `${Math.round(10 + written / total * 88)}%`;
      },
    });
    $("progressBar").style.width = "100%";
    log("All images wrote and verified successfully.");
    await state.loader.after("hard_reset");
    await state.transport.disconnect();
    state.loader = null;
    state.transport = null;
    alert("Flash complete. Disconnect USB, reconnect power, and confirm the board boots normally.");
  } catch (error) {
    log(`Flash failed: ${error.message}`);
    alert(`Flash failed: ${error.message}\nKeep the board connected and retry, or use the local USB recovery instructions.`);
  } finally {
    updateChecks();
  }
}

$("branch").addEventListener("change", renderVersions);
$("version").addEventListener("change", selectRelease);
$("profile").addEventListener("change", selectRelease);
$("includeLittleFs").addEventListener("change", updateChecks);
$("allowProfileChange").addEventListener("change", updateChecks);
$("connect").addEventListener("click", () => connectBoard().catch(error => log(error.message)));
$("flash").addEventListener("click", flashBoard);
loadReleases();
