# ESP32 Multi-Room Heating Control
## Project architecture, firmware logic and OTA design

**Document status:** Architecture baseline / handoff for continued implementation  
**Revision:** 3.1
**Updated:** 2026-12-03
**Target platform:** Arduino framework on ESP32, developed primarily with Arduino IDE 2.x  
**Flash target:** 4 MB per device, subject to verification against each actual board

## Current implementation status (2026-12-03)

- One Arduino sketch builds `Central`, `Room`, `Server` and `CentralServer`.
- The current profiles use protocol v8 and the validated 4 MB dual-OTA/LittleFS layout.
- RoomUnitServer provides authenticated diagnostics, schedules, room control, board telemetry, selected-profile OTA and board update-policy APIs.
- CentralUnit has an authenticated embedded status page and `/api/status` without requiring LittleFS.
- Connected boards report firmware, chip/board, CPU, flash, memory, reset, Wi-Fi and partition information.
- Per-board next-flash profile and direct-Internet policy are persisted by RoomUnitServer. Direct Internet disabled rejects direct GitHub OTA; server-relayed firmware streaming remains planned.
- GitHub OTA defaults to `https://github.com/sickplanet/thermal-anarchy`, uses release channel `dev`, resolves release assets through the GitHub API and uses the ESP32 core's built-in CA bundle.
- Server/CentralServer releases publish a LittleFS image. Server and remote CentralServer updates apply and verify the application image first, then replace the LittleFS data partition and restart. The protocol-v8 OTA command carries both asset URLs and the configured repository/channel policy. NVS is not erased.
- The live GitHub Pages Web Serial flasher at `https://sickplanet.github.io/thermal-anarchy/` selects branch/version/profile, reads firmware identity and partition layout, validates the ESP32 classic 4 MB target, and performs segmented flash writes without full-chip erase.
- CentralUnit and RoomUnitServer are verified over USB as the paired local controller set. Existing Room nodes require a USB migration to protocol v8 before receiving the new remote OTA command.
- OTA no-write verification currently reaches the selected GitHub application asset and reports its size. OTA signature validation, rollback health confirmation and complete mixed-version acceptance testing remain planned.

---

## 0. Purpose and design principles

This project is a custom, expandable, distributed multi-room heating-control system built around ESP32 devices. It must work without Home Assistant and must remain functional when the Internet, router, GitHub, or RoomUnitServer is unavailable.

The original three roles (CentralUnit, RoomUnitServer and RoomUnit) are **presets**, not mutually exclusive firmware families. The authoritative design is one firmware codebase and one application framework with composable capabilities. Approved build profiles such as `Central`, `Room`, `Server` and `CentralServer` select capabilities for a particular board. Any device may combine supported capabilities, subject to flash, RAM, GPIO and radio constraints. A coordinator/server is a software capability, not a mandatory separate physical ESP32.

Every device remains autonomous: it owns and applies its own operational configuration, continues local heating/sensing/network behavior when the coordinator is unavailable, and can be administered locally. Administration is centralized when a coordinator-capable device is present: it can inspect, edit, validate, back up and restore its own configuration and those of enrolled devices. The coordinator is not the sole owner or sole source of truth for live device configuration.

### Non-negotiable principles

- Heating control must not depend on Internet availability.
- CentralUnit owns the physical boiler output and must never blindly obey stale or malformed commands.
- RoomUnitServer is the main coordinator, but it must not be a single point of failure that can leave the boiler output uncontrolled.
- ESP-NOW carries control and telemetry messages. It is not a firmware-file transport.
- All devices support Wi-Fi STA connectivity and should connect to the home 2.4 GHz WLAN by default. Direct Internet services and OTA source are configurable per device/room.
- Devices automatically discover RoomUnitServer over the LAN and ESP-NOW; onboarding must not require manually entering the server IP or peer MAC address.
- Wi-Fi credentials and channel policy are defined once in the shared HeatingSecrets library for local provisioning builds, then stored/managed in NVS at runtime. Public release binaries must not contain reusable home credentials.
- RoomUnitServer fallback AP and first-time provisioning APs must expose a captive portal that directs clients to the thermostat web interface over HTTP.
- Wi-Fi channel management follows the associated router AP. Coordinated channel changes use prepare/acknowledge/commit/recovery; ESP32 single-radio hardware cannot promise literally zero lost radio packets during a channel transition.
- OTA must use dual application slots, image verification and rollback where supported by the selected ESP32 Arduino core/bootloader configuration.
- Configuration must survive firmware updates. NVS and LittleFS are not to be erased during normal application OTA.
- One shared HeatingCore library and one shared local configuration/secrets library are used by all three firmware targets.
- Hardware-specific pin assignments remain in each device's BoardConfig, never in the shared core.
- All long-running operations are asynchronous/state-driven from the application's point of view. Sensor reads, Wi-Fi reconnects, HTTP requests, OTA, display updates and logging must not block time-critical heating logic.

## 1. System architecture

```text
                            INTERNET
                  NTP / GitHub Releases / HTTPS
                              |
                      Home Wi-Fi router
                    (stable 2.4 GHz channel)
                              |
             +----------------+----------------+
             |                |                |
       CentralUnit       RoomUnitServer     RoomUnit nodes
       Wi-Fi STA         Wi-Fi STA          Wi-Fi STA
       Internet ON       Internet ON        Internet ON by default
       LAN discovery     mDNS + UDP         mDNS + UDP discovery
             |                |                |
             +--------- Local LAN -------------+
                              |
                       RoomUnitServer
                  web UI / API / schedules /
                  RTC / config / OTA relay
                              |
                  ESP-NOW local control mesh
                    (same 2.4 GHz radio)
                              |
             +----------------+----------------+
             |                |                |
          CentralUnit      RoomUnit 01      RoomUnit N
          relay output     room sensor       room sensor
```

### 1.1 CentralUnit

Responsibilities:

- Physical user interface: TFT, buttons and local status.
- Local AHT21 and ENS160 measurements.
- Physical boiler relay output on GPIO25 through the existing BC547 driver.
- Wi-Fi STA connection for NTP, direct GitHub OTA and LAN services when enabled.
- Automatic RoomUnitServer discovery over mDNS/UDP and ESP-NOW pairing/discovery.
- Participate in the shared Wi-Fi provisioning and channel-transition protocol.
- ESP-NOW communication with RoomUnitServer and configured peers, including automatic peer discovery and re-pairing after channel changes.
- Receive heating-demand/configuration messages from RoomUnitServer.
- Apply local output safety rules, command validation, stale-command timeout and manual override.
- Keep enough local/cached configuration to enter a defined degraded mode if RoomUnitServer disappears.
- Run its own OTA manager; update source can be direct GitHub or RoomUnitServer relay if configured.

CentralUnit is the final authority over the physical output. RoomUnitServer can request heating demand, but CentralUnit validates the message, freshness, sequence and local safety conditions before changing the relay.

### 1.2 RoomUnitServer

Responsibilities:

- Main coordinator for all room nodes and CentralUnit.
- Complete local web interface for rooms, schedules, configuration, updates, logs and network health.
- Room registry: room ID, name, device MAC/ID, sensor values, target temperature, calibration, online status and firmware version.
- Heating schedule engine and master heating-demand calculation.
- DS3231 RTC integration when the planned module is installed; NTP synchronization when Internet is available.
- Wi-Fi STA with reconnect logic, automatic LAN/ESP-NOW discovery and fallback AP after 60 seconds without router connectivity.
- Fallback AP SSID: `FallbackHeatControl`; its DNS/HTTP captive portal opens the thermostat web interface when the phone/OS supports captive-portal detection.
- Web-based Wi-Fi setup wizard, AP scanning, credential testing, fleet credential provisioning and ESP-NOW pairing/channel diagnostics.
- Direct GitHub update checks and self-update.
- OTA coordinator for room nodes; serve/relay their firmware downloads over the local LAN when they are configured not to use direct Internet services.
- Persist configuration and schedules safely.
- Keep the last 10 log messages accessible from its display/menu and expose richer diagnostics through the web UI.

RoomUnitServer must not block its heating coordination or ESP-NOW event handling while it downloads or relays firmware. OTA is a background state machine with bounded buffers and controlled concurrency.

### 1.3 RoomUnit

Responsibilities:

- Read the room's temperature/humidity sensor.
- Apply its own calibration offset.
- Display room temperature, humidity, target temperature and heating state.
- Maintain Wi-Fi STA connectivity by default, using shared local provisioning defaults or credentials provisioned through the captive portal/web UI and persisted in NVS.
- Automatically discover RoomUnitServer on LAN and ESP-NOW; perform authenticated pairing without hard-coded peer MAC addresses.
- Independently detect/report Wi-Fi link state, actual AP channel, Internet policy/reachability and ESP-NOW peer state.
- Maintain ESP-NOW communication with RoomUnitServer (and only other peers if later required).
- Receive room configuration and time synchronization from RoomUnitServer.
- Support direct GitHub OTA or RoomUnitServer-relayed OTA, selectable per room/device.
- Continue sensing and local display operation if either Internet or ESP-NOW is temporarily unavailable.

A room node's loss of ESP-NOW must not be confused with loss of Wi-Fi. These are separate links and must be shown separately on its display and in server diagnostics.

## 2. Wi-Fi, Internet policy and local update relay

All devices support Wi-Fi STA. By default, all three device types connect to the configured home router and may use Internet services.

However, **Wi-Fi association, LAN connectivity and direct Internet use are separate concepts**. The configuration model must not use a single `wifi_enabled` boolean to represent all of them.

### 2.1 Per-device/per-room network configuration

Recommended configuration fields:

```json
{
  "wifi_sta_enabled": true,
  "internet_access_enabled": true,
  "update_source": "github_direct"
}
```

Definitions:

- `wifi_sta_enabled`: whether the device associates with the home Wi-Fi network. Normally true.
- `internet_access_enabled`: whether this device is allowed by its application policy to initiate external Internet services such as GitHub, public NTP or telemetry. Defaults to true.
- `update_source`: either `github_direct` or `server_relay`.

Valid combinations:

| Wi-Fi STA | Direct Internet policy | Update source | Intended behavior |
|---|---|---|---|
| Enabled | Enabled | `github_direct` | Device joins router and checks/downloads its own release from GitHub. |
| Enabled | Disabled | `server_relay` | Device joins router for LAN access, does not contact public services, and obtains firmware from RoomUnitServer over the LAN. |
| Enabled | Enabled | `server_relay` | Device has Internet capability but deliberately uses the server as its update source. |
| Disabled | Disabled | `server_relay` | Optional future mode. Requires a separate local connection path, such as joining a RoomUnitServer maintenance AP; do not assume normal LAN relay works with Wi-Fi STA disabled. |

**Important semantic distinction:** setting `internet_access_enabled=false` disables direct public-Internet features in the firmware; it does not necessarily turn off the Wi-Fi radio or disconnect the device from the router. Keeping Wi-Fi STA connected allows the device to communicate with a local RoomUnitServer HTTP endpoint while not contacting GitHub itself. If strict network-level Internet isolation is required, enforce it with router/VLAN/firewall rules as well. A firmware preference is not a security firewall.

RoomUnitServer exposes these settings in each room's configuration page. The setting is stored centrally and sent to the relevant RoomUnit. The same policy model can be used for CentralUnit if desired.

### 2.2 Server-relayed OTA flow

For a RoomUnit configured with `internet_access_enabled=false` and `update_source=server_relay`:

1. RoomUnit remains associated with the home router for LAN connectivity.
2. RoomUnit sends an OTA availability request to RoomUnitServer (ESP-NOW control message or local API).
3. RoomUnitServer checks the current release manifest using its own Internet connection.
4. RoomUnitServer returns the selected version, signed manifest data, expected binary size/hash and a local LAN download URL.
5. RoomUnit downloads the binary from RoomUnitServer over local HTTP(S). ESP-NOW is not used to carry the image.
6. RoomUnitServer fetches the GitHub asset upstream and streams it to the node using a bounded buffer. Do not buffer a whole 1–1.5 MB image in RAM or LittleFS.
7. RoomUnit verifies the signed manifest and SHA-256 hash, then writes the image to its inactive OTA slot.
8. Normal OTA validation/reboot/rollback applies.

RoomUnitServer should initially handle one relayed firmware transfer at a time. This keeps memory use and Wi-Fi scheduling predictable. Add bounded timeouts, cancellation, progress reporting and retry support. A future design may cache release files on external storage, but the proposed 960 KiB LittleFS partition is not a reliable place to cache every firmware image.

If RoomUnitServer has no Internet connection and no already-cached image, it cannot fetch a new GitHub release to relay. In that case, report that the update source is unavailable rather than pretending an update exists.

### 2.3 Wi-Fi and ESP-NOW share one radio

ESP-NOW and normal 2.4 GHz Wi-Fi operate on the same ESP32 radio. When a device is associated with an access point, ESP-NOW peers must use the current compatible channel. Use the current radio channel (`channel = 0` in peer configuration where appropriate) and explicitly handle reconnect/channel changes. The router should use a stable 2.4 GHz channel. Test router reconnect, fallback AP activation and channel changes on the actual Arduino-ESP32 core version.

Do not assume ESP-NOW is an independent radio link. Do not perform long work inside ESP-NOW callbacks; callbacks should copy/post data to a queue and return quickly.

### 2.4 RoomUnit display network indicators

Every RoomUnit display must show at least three independent status indicators:

1. **Wi-Fi:** `CONNECTED`, `CONNECTING` or `DISCONNECTED`, preferably with RSSI in dBm and optionally IP address/SSID on a details page.
2. **Internet:** `ALLOWED/ONLINE`, `ALLOWED/OFFLINE`, or `DISABLED`. Do not infer Internet availability merely from Wi-Fi association. Use a lightweight, non-blocking reachability check only when direct Internet is enabled.
3. **ESP-NOW:** `CONNECTED` or `DISCONNECTED`, with last-server-packet age or last-seen indicator.

Examples:

```text
Wi-Fi:    CONNECTED  -61 dBm
Internet: DISABLED
ESP-NOW:  CONNECTED  0.8 s ago
```

```text
Wi-Fi:    CONNECTED  -54 dBm
Internet: ONLINE
ESP-NOW:  DISCONNECTED  18 s ago
```

A node using `server_relay` is expected to show Wi-Fi connected, Internet disabled (by policy), and ESP-NOW connected when the local control link is healthy. Include the current Wi-Fi channel and last successful server heartbeat on a details screen.

### 2.5 Automatic LAN discovery

No device may require the user to type the RoomUnitServer IP address manually during normal onboarding. Use two complementary LAN discovery mechanisms:

1. **mDNS service discovery:** RoomUnitServer advertises a stable service such as `_ThermalAnarchy._tcp.local` with TXT metadata for service schema, server ID, protocol major/minor, hostname and API port. Devices query for this service after they obtain a LAN IP.
2. **UDP subnet discovery:** RoomUnitServer periodically emits a small versioned beacon on a dedicated UDP port; unpaired devices may send a discovery request and listen for a response. This is a same-L2/subnet fallback and is not expected to cross VLANs or routed subnets.

The discovery payload should include only public identity/status metadata: service type, server device ID, protocol compatibility, IP/port, current Wi-Fi channel, pairing-window state and a random boot/session nonce. Never broadcast Wi-Fi passwords, ESP-NOW keys, OTA signing material or other secrets.

Discovery sequence for a newly provisioned RoomUnit:

```text
BOOT -> LOAD NVS -> CONNECT/PROVISION WI-FI -> GET IP
  -> mDNS QUERY -> UDP DISCOVERY FALLBACK
  -> SERVER OFFER -> AUTHENTICATED PAIRING
  -> SAVE SERVER ID/PEER MATERIAL -> ONLINE
```

Retry discovery with bounded exponential backoff and jitter. Cache the last known server identity/address as a hint, not as the only discovery method. Revalidate the server identity after reconnect. mDNS and broadcast discovery may be blocked by guest Wi-Fi/client isolation, VLAN boundaries or router multicast filtering; the web UI must report that condition and offer a manual IP/hostname override for unusual networks. Disable AP/client isolation on the thermostat WLAN if local device-to-device LAN communication is required.

### 2.6 Automatic ESP-NOW discovery and pairing

ESP-NOW discovery must be automatic, but discovery and trusted pairing are separate states.

- RoomUnitServer periodically sends a compact `SERVER_BEACON` broadcast on its current radio channel while the pairing window is open (and may send a lower-rate public presence beacon outside pairing mode).
- A new/unpaired node sends a `DEVICE_HELLO` broadcast on its current channel containing device ID, device role, MAC, hardware revision, firmware/protocol version, capabilities and a random nonce.
- Server responds with `PAIR_OFFER`; the device and server perform a challenge/response. The server UI can require approval for new devices or allow a configurable physical/onboarding pairing window.
- After approval, establish encrypted ESP-NOW unicast using a per-device/per-peer LMK and persist the peer registry. Broadcast discovery packets are not considered authenticated control messages.
- Existing devices automatically re-discover/re-add the server peer after Wi-Fi reconnect, radio-channel change or ESP-NOW restart. Use `channel = 0` for peer configuration when the peer is on the current station/SoftAP channel, rather than hard-coding a stale channel.
- Duplicate IDs, unknown device roles, incompatible protocol major versions and unapproved peers must be rejected or quarantined.

With Wi-Fi STA connected, ESP-NOW discovery occurs on the router AP's current channel. A node without credentials first enters its local provisioning mode (its own setup AP, or an explicitly configured server onboarding AP), receives Wi-Fi credentials through the authenticated setup flow, joins the router and then discovers the server. Do not continuously channel-hop a node while it is associated with the router; that would disrupt its STA connection. A separate bounded scan/rendezvous procedure may be used only while the device is deliberately offline from STA and in commissioning mode.

ESP-NOW is a local radio transport, not a routed mesh. Initially implement a star topology with RoomUnitServer as coordinator and CentralUnit as a directly paired control peer. Do not assume RoomUnits relay packets for distant nodes. Check the actual ESP-NOW peer/encryption limits for the selected ESP32 target and Arduino-ESP32/ESP-IDF version before defining the maximum number of rooms. If the deployment may exceed those limits, use LAN/IP for telemetry and reserve ESP-NOW for a small control/discovery set, or design a deliberate multi-coordinator strategy.

### 2.7 Wi-Fi provisioning and connection wizard

RoomUnitServer web UI must have a dedicated **Network Setup Wizard**. The first-boot/fallback captive portal must expose the same workflow. The wizard should:

1. Scan for 2.4 GHz networks and display SSID, BSSID (where useful), RSSI, authentication mode and observed channel. Allow manual entry for hidden SSIDs.
2. Let the user select an SSID and enter its password. Do not confuse seeing an SSID in a scan with having validated its password.
3. Test the credentials by attempting a real STA association, waiting for DHCP/IP and reading the actual connected AP channel from the STA-connected event/current-channel API. Report authentication failure, no AP, DHCP failure and Internet/DNS failure separately.
4. Store accepted credentials in NVS and keep a previous known-good credential set for rollback. Never log or display the password after saving it.
5. Offer scopes: this device only, selected devices, or all enrolled devices. Send credentials only through authenticated encrypted unicast to enrolled devices; never put credentials in broadcast discovery beacons.
6. Show each device's prepare/test/commit/reconnect result and its current channel. Do not claim success until the device has rejoined the LAN and rediscovered RoomUnitServer.

Use asynchronous scans and short scan dwell times. Do not repeatedly scan during normal heating operation. Espressif documents that scans can be cancelled by channel-switch announcements and that excessively long per-channel active scans can cause station disconnection; perform full scans only when requested or during onboarding/recovery. Free scan-result memory after reading results.

For a fleet-wide credential change, use a staged transaction:

```text
ADMIN SELECTS NEW SSID/PASSWORD
  -> SERVER TESTS NEW CREDENTIALS FIRST
  -> SEND WIFI_PREPARE TO SELECTED DEVICES
  -> EACH DEVICE VALIDATES/STAGES AND ACKS READY
  -> SERVER SENDS COMMIT + ACTIVATION WINDOW
  -> DEVICES TRY NEW NETWORK, KEEP OLD CONFIG AS ROLLBACK
  -> LAN + SERVER DISCOVERY CONFIRMED
  -> COMMIT NEW CREDENTIALS / RETIRE OLD CONFIG
```

The server should test the new credentials before distributing them. A device cannot maintain two independent Wi-Fi associations simultaneously on the single radio; it cannot safely prove a replacement network while remaining connected to the old one. If an individual device fails to connect with the staged credentials, it must retry the old credentials and report failure. For a server's own credential change, keep the fallback AP/captive portal available during the transition; the browser may need to reconnect to that AP if the STA transition changes the shared radio channel.

All devices connect to the configured WLAN by default. `internet_access_enabled` controls external application services, not whether the device should associate with Wi-Fi. A node with Internet services disabled still needs Wi-Fi/LAN for local service discovery and server-relayed OTA. For devices whose SSID/password are empty, start provisioning mode and scan networks; do not loop forever attempting an empty SSID.

### 2.8 Channel policy and first-boot channel detection

Use one channel policy field in shared configuration/runtime settings:

```cpp
enum class WifiChannelPolicy : uint8_t {
    FollowAccessPoint = 0, // default; detect actual channel after STA association
    FixedSoftAp = 1        // commissioning/fallback SoftAP channel only
};
```

For normal STA operation, **the router's actual 2.4 GHz channel is authoritative**. `channel = 0` means automatic/follow the current AP; it does not mean that the ESP32 should select an arbitrary channel or set its station radio to a different channel from the AP. On successful association, record the channel reported by the STA-connected event and/or `esp_wifi_get_channel()`. If a non-zero channel is configured as an expected channel, use it for diagnostics only; warn if it differs from the AP rather than attempting to override the AP while associated.

When SSID is empty or credentials are not yet provisioned, scan available networks in setup mode, allow the user to choose one and test the supplied password by actually connecting. The resulting AP association reveals the real current channel. A pre-connection scan result is only a candidate; the connected AP channel is authoritative. Set the correct country/regulatory configuration and support only channels allowed for the deployed region. The classic ESP32 boards in this project are 2.4 GHz devices; the selected router SSID must expose a compatible 2.4 GHz service.

A fixed channel is appropriate for a standalone fallback/onboarding SoftAP when STA is not associated. In STA+AP mode the radio is shared; do not assume the SoftAP can remain on a different channel from the associated router. The SoftAP may need to follow the STA channel. Re-check the actual behavior for the selected core/IDF version.

### 2.9 Coordinated channel migration and recovery

The requested channel-change protocol must avoid permanently stranding devices and should minimize control interruption. However, the original ESP32 has one 2.4 GHz radio. When it changes channel, it cannot continue receiving ESP-NOW frames on the old channel at the same time. Therefore literal zero packet loss / continuous ESP-NOW connectivity during a channel transition cannot be guaranteed. The achievable target is **coordinated, short, bounded interruption with no lost configuration/state and automatic rejoin**.

For a channel change initiated by a known network reconfiguration, implement a two-phase transaction on the old channel:

**PREPARE phase**

- RoomUnitServer creates a unique `channel_txn_id`, records old/target channel, target AP identity (SSID/BSSID where applicable), expected device list and a bounded deadline.
- Server sends `CHANNEL_PREPARE` to every currently enrolled/online device. The message includes target channel, reason, transaction ID, activation time/window, recovery policy and protocol version.
- Each device validates that the target is legal and compatible with the intended AP, persists a small pending transaction record, and returns `CHANNEL_READY` or `CHANNEL_REJECTED` with a reason. It does not switch yet.
- Server waits for all required online devices to acknowledge. Offline nodes are explicitly shown as not participating; do not silently treat an unknown/offline node as ready. Admin policy decides whether to cancel or proceed without offline nodes.

**COMMIT phase**

- Only after required acknowledgements, RoomUnitServer sends `CHANNEL_COMMIT` with a future activation time and repeats it until the acknowledgement window closes. The server is the final coordinator/last sender: it does not issue commit until every required participant has returned READY.
- Devices arm the same transition and switch/reassociate during the agreed window. Where the channel change is actually an AP channel change, the AP/router controls the station channel; ESP32 stations must reconnect/follow the AP rather than trying to force a conflicting channel with `esp_wifi_set_channel()`.
- Once on the target AP channel, devices use current-channel ESP-NOW peers (`channel = 0`), reinitialize/re-add peers if needed, emit `CHANNEL_REJOIN`/`HELLO`, and confirm `CHANNEL_ONLINE` to RoomUnitServer.
- The server also reconciles LAN/mDNS discovery and waits for expected devices to reappear. Heating demand and room settings remain cached; no safety decision may rely on a channel-change acknowledgement arriving on time.

Do **not** implement the proposed literal serial handoff where device A moves, then device B, while the rest remain on the old channel. With one radio and one ESP-NOW channel, once A leaves the old channel the old-channel group cannot communicate with A; if STA is associated, it also cannot freely remain on an arbitrary channel different from the router. A timed coordinated switch after all READY acknowledgements is more reliable. The server being the last sender/commit authority preserves the intended “server changes only after everybody accepts” property without pretending that one radio can bridge both channels.

**Rollback/recovery**

- If COMMIT is not acknowledged by every required participant before the deadline, abort before the activation time.
- If a device misses COMMIT or does not rejoin, it uses the stored transaction record and a bounded recovery sequence: reconnect to the configured SSID, learn the AP's actual channel, then perform LAN and ESP-NOW discovery. It must not stay forever on a stale hard-coded channel.
- Keep the last known-good SSID/credential set and known server identity until rejoin is confirmed. Clear the pending transaction only after stable connection/heartbeat.
- Provide a server UI action to cancel a pending migration and a diagnostic view of device READY/REJECTED/REJOIN status.

### 2.10 Router AUTO-channel changes

A router set to AUTO can change its channel without the thermostat application initiating a transaction. The ESP32 devices cannot veto or delay a router-initiated channel switch and may not receive enough advance notice for the PREPARE/ACK sequence. Treat this as an **externally initiated migration**:

1. Detect STA disconnect/reconnect and read the channel from the new STA-connected event/current radio channel. Record old/new channel and AP BSSID.
2. Allow the Wi-Fi driver to follow the router's channel-switch/reassociation procedure; do not call `esp_wifi_set_channel()` to fight the associated AP.
3. After each device regains IP, re-register mDNS, repeat UDP discovery if needed, re-add ESP-NOW peers using current channel (`channel = 0`) and send `CHANNEL_REJOIN`/heartbeat.
4. RoomUnitServer marks each device as `CHANNEL_RECOVERING` until LAN and ESP-NOW heartbeats are both restored. Keep control/state caches and use stale-command leases during the temporary interruption.
5. If the router repeatedly changes channels or drops clients, show a warning recommending a fixed 2.4 GHz channel. Do not continuously full-scan while connected.

For router AUTO mode, the application can coordinate post-change rejoining and verify that every device has recovered, but cannot guarantee that all devices receive a pre-switch ACK before the router changes channel. The AP owns that decision. This is different from a user-requested coordinated migration where the network operator can prepare the thermostat fleet first.

### 2.11 Fallback AP captive portal and first-time setup

The RoomUnitServer fallback AP must be a real captive portal, not merely an AP with a web server at a known URL. Keep the existing SSID `FallbackHeatControl`. The AP should start after 60 seconds without router connectivity, and also be available during unprovisioned first boot or an explicit physical setup action.

Required behavior:

- Start a SoftAP with a known local gateway address (for example `192.168.4.1`), DHCP service and a secured setup network. Avoid a universal public password; use a device/setup-specific credential or a documented commissioning method.
- Start wildcard DNS: resolve arbitrary hostnames requested by the connected client to the portal IP while captive mode is active.
- Serve the thermostat landing page as the default HTTP page and redirect unknown plain-HTTP paths/hosts to it. Provide a stable direct fallback URL such as `http://192.168.4.1/` and a short local hostname if mDNS is available.
- Handle common captive-portal probes (Android connectivity checks, Apple CNA probes and Windows network-connectivity probes) with responses that make the OS identify a captive network and offer its sign-in/portal window. Do not intercept or forge HTTPS; certificate errors are not an acceptable redirect mechanism.
- Include Wi-Fi scan/SSID selection/password entry, credential test, save/retry, network status, ESP-NOW discovery/pairing and a return-to-normal mode.
- Keep the portal usable if the router/Internet is absent. Show whether Internet is offline by policy or unavailable due to connectivity.
- When STA later reconnects, do not abruptly shut down the setup AP while a provisioning session is active. Use an explicit completion/idle timeout and show the new LAN URL.

Captive-portal auto-launch depends on the phone OS, its probe behavior and user settings. The implementation should trigger the standard captive-network assistant where supported, but must also show the direct `http://192.168.4.1/` address because no ESP32 portal can guarantee that every phone automatically opens a browser window. DNS redirection applies to DNS/HTTP; it must not pretend to transparently proxy HTTPS.

A RoomUnit with empty credentials may optionally expose a temporary per-device setup AP/portal for initial provisioning. Once it receives valid credentials and joins the router, it closes that temporary AP after successful server discovery/pairing unless the user explicitly enables maintenance mode. The normal system management portal remains on RoomUnitServer.

## 3. Shared secrets/configuration library

All firmware targets must consume **one shared local configuration/secrets header**, not three copies.

Recommended common library layout:

```text
Arduino-Sketchbook/
└── libraries/
    ├── HeatingCore/
    │   ├── library.properties
    │   └── src/...
    │
    └── HeatingSecrets/
        ├── library.properties
        └── src/
            ├── HeatingSecrets.h             # local/private file; not committed
            └── HeatingSecrets.example.h     # committed template
```

Each firmware includes the same header:

```cpp
#include <HeatingSecrets.h>
```

`CentralUnit`, `RoomUnitServer` and `RoomUnit` select the settings they need from that one header. They must not carry their own Wi-Fi/GitHub/OTA configuration copies.

### 3.1 Arduino IDE library discovery

Arduino IDE finds user-installed libraries under the `libraries` directory inside the configured Sketchbook location. Set **File → Preferences → Sketchbook location** to the project root if the repository itself contains the `libraries/` directory, or install/link these shared libraries into the currently configured Sketchbook's `libraries/` directory. Restart the IDE after adding a library.

Keep hardware-specific `BoardConfig.h` files inside their respective firmware projects. The shared library must not contain CentralUnit GPIO assignments, RoomUnit display pins or role-specific wiring.

### 3.2 What belongs in HeatingSecrets.h

The single shared `HeatingSecrets.h` is also the one place for the local Wi-Fi provisioning seed and initial channel policy, so the user does not maintain three separate SSID/password/channel files. All firmware targets include the same library and consume only the settings relevant to their role. Example shared values:

- `WIFI_SSID` and `WIFI_PASSWORD` as local-development/initial-provisioning defaults.
- `WIFI_CHANNEL = 0` / `FOLLOW_ACCESS_POINT` by default; zero means detect/follow the AP channel after association.
- GitHub repository owner/name and stable manifest location.
- Default release channel (`stable` or `beta`).
- OTA manifest-signing **public** verification key.
- Fallback AP SSID and non-secret setup parameters.
- Shared build identifiers and protocol defaults.

Example interface (values are placeholders; the actual file is private/local):

```cpp
#pragma once
#include <stdint.h>

namespace HeatingSecrets {
    inline constexpr char WIFI_SSID[] = "YOUR_2G4_SSID";
    inline constexpr char WIFI_PASSWORD[] = "LOCAL_ONLY_PASSWORD";
    inline constexpr uint8_t WIFI_CHANNEL = 0; // 0 = follow/detect AP

    inline constexpr char GITHUB_UPDATE_URL[] =
        "https://github.com/OWNER/ThermalAnarchy";
    inline constexpr char RELEASE_CHANNEL[] = "main";

    // Public verification key only. Never put the signing private key here.
    inline constexpr char OTA_PUBLIC_KEY[] = "PUBLIC_KEY_PLACEHOLDER";
}
```

Use compile-time role selection or small accessors so each target references only the values it needs, but keep the Wi-Fi seed and channel policy defined once. The Wi-Fi values are provisioning defaults: after first connection they are copied into the device's NVS configuration and normal runtime network management reads NVS, not a hard-coded password.

Potential private values such as home Wi-Fi password, fallback AP password and ESP-NOW encryption keys require extra care.

**Security warning:** anything compiled into a firmware image can potentially be extracted from that image. A single shared header avoids maintaining three copies, but it does not make compiled credentials secret. If GitHub Releases are public (or binaries are shared), do not embed the home Wi-Fi password or any reusable private credential in the release binaries. A shared header included by all three firmwares can expose the same credential through any one device image. Never place the OTA signing private key in firmware; devices need only the public verification key.

Recommended production model:

- Keep one local/private `HeatingSecrets.h` containing the Wi-Fi SSID, password and preferred channel policy for local builds and factory provisioning. Add it to `.gitignore`; track only `HeatingSecrets.example.h`.
- Configure the GitHub release build to exclude the private Wi-Fi seed (for example, compile with a release-build define that makes the seed empty). Public release firmware starts unprovisioned if no credentials already exist in NVS and opens provisioning/captive-portal mode. This prevents the GitHub `.bin` files from leaking the home password.
- Store successfully provisioned SSID/password in NVS on each device. The single shared header remains the only source file to edit for local development defaults; the web wizard can update fleet runtime credentials without rebuilding firmware.
- Do not use a universal fallback AP password. Prefer a unique setup credential/pairing code per device or a deliberate commissioning method, with authenticated admin access to configuration.
- Store per-peer ESP-NOW Local Master Keys in device configuration/NVS; use unique per-peer keys where practical. Do not use one universal shared LMK for every peer.
- Send Wi-Fi credentials to enrolled devices only through authenticated encrypted unicast. Never include them in broadcast discovery or ordinary logs.

A single web UI change should be able to update network credentials/policy stored in NVS and distribute the new configuration to selected devices. This avoids editing three source files whenever the router password changes.

## 4. Firmware repository and source organization

Recommended repository:

```text
ThermalAnarchy/
├── CentralUnit/
│   ├── CentralUnit.ino
│   ├── App.h
│   ├── App.cpp
│   ├── BoardConfig.h
│   └── partitions.csv
│
├── RoomUnitServer/
│   ├── RoomUnitServer.ino
│   ├── App.h
│   ├── App.cpp
│   ├── BoardConfig.h
│   └── partitions.csv
│
├── RoomUnit/
│   ├── RoomUnit.ino
│   ├── App.h
│   ├── App.cpp
│   ├── BoardConfig.h
│   └── partitions.csv
│
├── libraries/
│   ├── HeatingCore/
│   │   ├── library.properties
│   │   └── src/
│   │       ├── Core/
│   │       ├── Identity/
│   │       ├── Config/
│   │       ├── Storage/
│   │       ├── Network/
│   │       ├── Transport/
│   │       ├── Time/
│   │       ├── OTA/
│   │       ├── Logger/
│   │       └── Diagnostics/
│   │
│   └── HeatingSecrets/
│       ├── library.properties
│       └── src/
│           ├── HeatingSecrets.example.h
│           └── HeatingSecrets.h             # local-only, ignored by Git
│
├── tools/
│   ├── build-release.ps1
│   ├── build-release.sh
│   ├── generate-manifest.py
│   └── validate-partitions.py
│
├── .github/
│   └── workflows/
│       └── release.yml
│
├── .gitignore
└── README.md
```

The repository can be the Arduino Sketchbook location so Arduino IDE discovers `libraries/HeatingCore` and `libraries/HeatingSecrets` automatically. If the repository is kept outside the Sketchbook, the build scripts must pass the repository `libraries` directory to Arduino CLI; the IDE must have the libraries installed/linked in its Sketchbook library path.

### 4.1 Firmware entry points

Preserve the preferred simple Arduino entry-point style:

```cpp
#include "App.h"

CentralApp central;

void setup() {
    central.begin();
}

void loop() {
    central.loop();
}
```

Equivalent entry points should be used for `ServerApp` and `RoomApp`.

### 4.2 HeatingCore modules

| Module | Responsibility |
|---|---|
| `Core` | Lifecycle, task/state coordination, shared interfaces |
| `Identity` | Device role, ID, hardware revision, firmware/protocol identity |
| `Config` | Validation, defaults, schema versioning and migration |
| `Storage` | NVS and LittleFS abstraction, safe/atomic file writes |
| `Network` | Wi-Fi STA, scan/provisioning wizard, reconnect, mDNS/UDP LAN discovery, fallback AP/captive portal, channel manager and link status |
| `Transport` | ESP-NOW discovery/pairing, framing, encrypted peers, ACK/retry, channel-transition messages and message queues |
| `Time` | RTC, NTP, timezone and time distribution |
| `OTA` | Release manifest, compatibility, signature/hash verification and OTA install |
| `Logger` | Structured log ring buffer and persistent important events |
| `Diagnostics` | Startup checks, health state and rollback validation |

Role applications compose only the modules they need. CentralUnit must not compile the RoomUnitServer web server. RoomUnit must not compile the full schedule editor. This keeps each application small.

### 4.3 Board configuration versus runtime configuration

- `BoardConfig.h`: immutable hardware facts: board/chip family, flash size, GPIO pins, display model, sensor bus/pins and relay pin.
- NVS/LittleFS configuration: Wi-Fi policy, room ID/name, target temperature, calibration offsets, schedule, display enable, update source and user preferences.
- `HeatingSecrets.h`: one shared source for local Wi-Fi SSID/password provisioning defaults, channel policy (`0` = follow AP), GitHub manifest location, release channel and public OTA verification key; not board pin definitions. Production release builds must omit private Wi-Fi seed values.

## 5. Device identity and protocol compatibility

Every device reports a stable identity:

```text
device_type       = centralunit | roomunit_server | roomunit
hardware_revision = board-specific revision
firmware_version  = semantic version, e.g. 1.2.0
protocol_major    = 1
protocol_minor    = 0
partition_layout  = heater-4mb-ota-v1
chip_model        = actual ESP chip family
flash_size        = detected/configured flash size
device_id         = stable device identifier (MAC-derived or provisioned)
room_id           = configured room ID (RoomUnit only)
```

Do not assume all hardware revisions are identical. OTA compatibility must verify role, chip family, flash size, board/hardware revision where relevant and partition layout before attempting an update.

### 5.1 ESP-NOW message envelope

Use a common versioned message envelope with at least:

- protocol major/minor;
- message type;
- sender device ID;
- destination device ID or broadcast target;
- sequence number;
- timestamp or monotonic age field;
- payload length;
- payload;
- integrity/check field where useful.

Important commands require application-level acknowledgement, retry limits and duplicate suppression. A successful ESP-NOW MAC send callback does not prove that the receiving application processed the command. Do not run lengthy code in ESP-NOW callbacks; enqueue the message and process it in the main loop/task.

Use encrypted ESP-NOW unicast for control messages. ESP-NOW supports a PMK and per-peer LMKs; provision unique LMKs per peer where practical. Do not rely on the default PMK or send sensitive control messages as unencrypted broadcast.

Protocol evolution must permit a mixed-version installation during staged OTA. RoomUnitServer must know which protocol versions each device supports and avoid sending unsupported message types.

Add message types for discovery/provisioning/channel management, including (names are logical protocol names and may be refined in code):

- `SERVER_BEACON`, `DEVICE_HELLO`, `DISCOVERY_REQUEST`, `SERVER_OFFER`.
- `PAIR_CHALLENGE`, `PAIR_RESPONSE`, `PAIR_APPROVED`, `PAIR_REJECTED`.
- `WIFI_PREPARE`, `WIFI_READY`, `WIFI_COMMIT`, `WIFI_RESULT`, `WIFI_ROLLBACK`.
- `CHANNEL_PREPARE`, `CHANNEL_READY`, `CHANNEL_REJECTED`, `CHANNEL_COMMIT`, `CHANNEL_REJOIN`, `CHANNEL_ONLINE`, `CHANNEL_ABORT`.
- `HEARTBEAT`, `TIME_SYNC`, `CONFIG_UPDATE`, `CONFIG_ACK`.

Every transaction must carry a unique transaction ID, sender/destination, expiry/deadline and idempotent semantics. Duplicate PREPARE/COMMIT messages must not apply the same action twice. Persist only the small recovery state needed to survive a reboot; do not write high-frequency heartbeats to flash. Discovery broadcasts must never carry secrets or be treated as trusted pairing.

## 6. Heating logic and failure behavior

### 6.1 Control authority

- RoomUnit nodes report measurements and receive target/configuration values.
- RoomUnitServer calculates scheduled room targets and global demand according to configured policy.
- RoomUnitServer sends a timestamped/sequence-numbered heating-demand request to CentralUnit.
- CentralUnit validates the request and owns the final relay transition.
- CentralUnit applies local safety guards, command expiry, manual override and defined communication-loss behavior.

### 6.2 Stale commands and server loss

CentralUnit must not hold an old server command indefinitely. Heating-demand messages should include a validity/lease period and sequence number. If server communication is lost, CentralUnit enters a documented degraded mode based on locally cached configuration.

The exact fallback policy is a configuration decision and must be finalized before production. It should include:

- what happens immediately after server loss;
- how long the last valid demand can remain in force;
- whether local CentralUnit temperature can provide a limited fallback thermostat;
- whether manual local override remains available;
- what state the relay takes on a watchdog reset or firmware reboot.

Do not silently choose an arbitrary permanent ON or OFF state. Make the policy visible in configuration and diagnostic logs. The relay output must be initialized to its defined safe electrical state early during startup.

### 6.3 OTA safety during heating

- OTA download and image writing should not change the live relay output.
- CentralUnit must not begin a reboot during an unsafe control transition.
- Provide maintenance-window/force-update policy and report why an update is deferred.
- Before reboot, place the relay in its explicitly defined reboot-safe state.
- After reboot, restore normal control only after local initialization and valid configuration.
- A device must never wait for Internet or RoomUnitServer to complete its startup safety sequence.

## 7. Hardware baseline

### 7.1 CentralUnit (confirmed project baseline)

Controller:

- ESP32-D0WD-V3, revision 3.1.
- DOIT ESP32 DEVKIT V1.
- Arduino framework.
- Previously used serial port: `/dev/ttyUSB0` on Linux; Windows enumerated as COM3.
- USB-to-serial bridge identified as CH340.

Display:

- ST7789, 240 × 320.
- SCLK GPIO18, MOSI GPIO23, CS GPIO33, DC GPIO27, RST GPIO26.
- Initialization previously tested: `tft.init(240, 320)`; rotation 1; MADCTL `0x20` orientation/mirror correction.
- Flicker fixed by avoiding full-screen fills during normal refresh and redrawing changed regions only.

Sensors:

- AHT21 at I²C address `0x38`.
- ENS160 at I²C address `0x52`.
- ENS160 INT unused; CS tied to 3.3 V.
- Display temperature, relative humidity, eCO₂, TVOC and AQI.
- ENS160 warm-up readings may be shown but must be marked invalid/not-ready; do not treat them as valid air-quality measurements.
- Verify actual SDA/SCL GPIO assignments in the current source; do not invent them.

Boiler output:

- GPIO25.
- HW-307 relay module.
- GPIO25 drives a BC547 through a 1 kΩ base resistor.
- Existing tested logical state: GPIO HIGH = relay ON.
- Boiler: Bosch GC2500W 24 kW, connected through TA1 thermostat input.
- Preserve the tested output polarity and driver topology unless the actual hardware is deliberately changed.

Buttons/UI:

- User interaction actions: UP, DOWN, LEFT, RIGHT, OK, SAVE and BACK.
- The physical count/pin mapping needs reconciliation in the current source because the earlier notes called this a six-button interface while listing seven actions. SAVE may be a dedicated key or a long-press/action on another key; do not assume.
- LEFT/RIGHT cycle through rooms/devices; UP/DOWN navigate or adjust; OK selects/confirms; SAVE commits; BACK exits.

### 7.2 RoomUnitServer / RoomUnit display family

- 1.69-inch ST7789V3, 240 × 280.
- GND → GND, VCC → 3.3 V.
- SCL → GPIO18, SDA/MOSI → GPIO23, RES → GPIO22, DC → GPIO21, CS → GPIO5, BLK → 3.3 V.
- Verify the display library's expected SPI pin mapping and controller initialization against the actual source and modules.
- Both RoomUnitServer and RoomUnit should support a display enable/disable setting. Disabling a display must not disable sensor sampling, networking, schedules, OTA or heating logic.

### 7.3 RoomUnit sensor baseline

Previously described sensor:

- DHT11.
- VCC → 3.3 V, DATA → GPIO4, GND → GND.
- 10 kΩ pull-up between DATA and 3.3 V.

A room-specific temperature offset is required because individual sensors may have different measurement errors. Store and apply each room's own offset.

### 7.4 Hardware facts requiring verification

- Exact RoomUnitServer ESP32 model and flash capacity.
- Exact RoomUnit ESP32 model and flash capacity.
- Whether all three board types really have 4 MB flash and use compatible partition/bootloader configurations.
- DS3231 installation status and actual I²C wiring.
- Final CentralUnit button GPIO assignments and physical key count.
- Actual current source implementation of ESP-NOW and room/server Wi-Fi behavior.

Do not apply the 4 MB partition table to a device until the physical flash size and chip family have been verified.

## 8. Flash layout and OTA partition plan (4 MB)

A 4 MB ESP32 needs two OTA application slots plus an OTA data partition for normal dual-slot application OTA. The OTA updater writes the inactive slot, verifies it, then updates OTA metadata to boot the new slot. Application rollback is supported when the bootloader/core is configured for it.

### 8.1 Proposed common partition table

This is the recommended starting layout for devices verified to have 4 MB flash:

```csv
# Name,   Type, SubType, Offset,   Size,      Flags
nvs,      data, nvs,     0x9000,   0x5000,
otadata,  data, ota,     0xE000,   0x2000,
ota_0,    app,  ota_0,   0x10000,  0x180000,
ota_1,    app,  ota_1,   0x190000, 0x180000,
spiffs,   data, spiffs,  0x310000, 0x0F0000,
```

Layout totals exactly 4 MiB (`0x400000`):

| Partition | Offset | Size | Purpose |
|---|---:|---:|---|
| NVS | `0x9000` | `0x5000` / 20 KiB | Persistent settings/metadata |
| OTA data | `0xE000` | `0x2000` / 8 KiB | Active OTA slot metadata |
| OTA_0 | `0x10000` | `0x180000` / 1536 KiB | Application slot A |
| OTA_1 | `0x190000` | `0x180000` / 1536 KiB | Application slot B |
| Filesystem | `0x310000` | `0x0F0000` / 960 KiB | LittleFS data partition |

The final partition is declared with the `spiffs` data subtype because the Arduino-ESP32 LittleFS integration uses a data partition declared in the partition table; verify the exact expected subtype/partition label with the installed core version and LittleFS library before flashing. The partition name/label should match the filesystem mount configuration.

### 8.2 Current CentralUnit image headroom

Previously reported application image: **1,125,398 bytes**.

With a 1,572,864-byte (1.5 MiB) slot:

- Slot utilization: approximately 71.6%.
- Remaining space: approximately 447,466 bytes.

This is much more comfortable than the currently reported 1,310,720-byte application limit (approximately 85.9% used). Every target must be measured independently; the other two images may be larger or smaller.

### 8.3 Partition migration

Changing the partition table is a one-time USB migration for each device. It is not a normal application OTA operation. Back up NVS/configuration and any filesystem data first. Reflash the new partition table and initial firmware over USB. Verify both OTA slots and filesystem mounting before relying on remote OTA.

Do not attempt to OTA-update the bootloader or partition table using the ordinary application updater. Changes to bootloader/partition layout require a separate carefully planned wired recovery/provisioning procedure.

### 8.4 Storage allocation

| Data | Storage |
|---|---|
| Small settings and Wi-Fi credentials | NVS |
| Device identity and OTA state metadata | NVS / ESP OTA data partition as appropriate |
| Room registry and schedules | LittleFS, with versioned schema and safe writes |
| Room target temperatures and offsets | NVS or versioned LittleFS configuration |
| Web UI assets | Initially embed in RoomUnitServer firmware, or use a separately managed asset bundle later |
| Last 10 log messages | RAM ring buffer; persist only important events if needed |
| Full firmware images | Stream; do not assume 960 KiB LittleFS can hold all images |

Configuration writes should be atomic where possible: write a new version/temp file, validate it, then replace the old file. Never format LittleFS automatically because mounting failed. Never erase NVS during ordinary app OTA.

## 9. OTA system design

### 9.1 OTA manager

Implement one shared `OtaManager` in HeatingCore. Role-specific code provides device identity and callbacks; the OTA manager performs common release discovery, compatibility checks, integrity verification and installation.

Required flow:

```text
IDLE
  -> CHECKING_MANIFEST
  -> COMPATIBILITY_CHECK
  -> UPDATE_AVAILABLE
  -> WAITING_FOR_SAFE_WINDOW
  -> DOWNLOADING
  -> VERIFYING_SIGNATURE_AND_HASH
  -> INSTALLING_INACTIVE_SLOT
  -> SETTING_BOOT_PARTITION
  -> REBOOTING
  -> FIRST_BOOT_DIAGNOSTICS
       -> CONFIRMED
       -> ROLLED_BACK / FAILED
```

- Stream firmware in bounded chunks directly to the inactive OTA partition.
- Do not load the complete binary into RAM.
- Check exact expected image length and SHA-256.
- Verify a digital signature over the manifest using an embedded public key; the private signing key must never be embedded in firmware or committed to the repository.
- Check device role, chip family, hardware revision, flash size, partition layout, minimum bootloader/core requirements and protocol compatibility before writing.
- Use HTTPS with certificate validation. Never use an insecure TLS mode such as `setInsecure()` for production OTA.
- Report progress, errors and the reason an update is deferred.
- Do not erase NVS or LittleFS during an application OTA.

### 9.2 Rollback and first-boot health checks

Use ESP-IDF/Arduino-ESP32 OTA rollback support if available in the selected core/bootloader build. Confirm the exact `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` and application confirmation behavior for the selected Arduino-ESP32 version. Do not assume a generic Arduino `Update` call alone guarantees application-level rollback.

After an OTA boot, run role-specific diagnostics before confirming the new image:

**CentralUnit**
- Relay GPIO initialized in the predefined safe state.
- Configuration loads and validates.
- Display initializes, or reports a configured display fault.
- AHT21/ENS160 initialize or report explicit sensor errors.
- Network manager and ESP-NOW start without blocking the control loop.
- Central application enters the normal control state.

**RoomUnitServer**
- Configuration and room registry load.
- RTC/time state is valid or explicitly marked unavailable.
- Network manager starts and fallback logic is available.
- ESP-NOW starts.
- Heating scheduler initializes.
- Web service starts or reports a recoverable status.

**RoomUnit**
- Configuration and room identity load.
- Temperature sensor initializes or reports an error.
- Wi-Fi manager starts and reports status.
- ESP-NOW starts and reports peer status.
- Display initializes or is intentionally disabled.

Only then mark the new app valid. If diagnostics fail or the application resets before confirmation, roll back to the previous working app where the bootloader supports it.

Important: rollback restores the previous application, not old NVS/LittleFS contents. New firmware must read old configuration schemas, migrate safely and avoid irreversible data changes before app confirmation. Prefer backward-compatible config changes and transactional migrations.

### 9.3 Update initiation and user controls

- Check updates on boot after a randomized delay, then periodically at a configurable interval.
- Provide manual `Check for updates` and `Install` actions from CentralUnit UI and RoomUnitServer web UI.
- Automatic installation should be optional and configurable per device/room.
- RoomUnitServer shows all devices, current version, latest compatible version, update source, Internet policy, update state and last successful check.
- Update one room node at a time initially. Wait for reboot and health/communication confirmation before updating the next.
- Update RoomUnit nodes first, CentralUnit second and RoomUnitServer last during a coordinated fleet rollout. Server-last preserves the coordinator while the other devices update.
- CentralUnit may update independently from GitHub or via RoomUnitServer relay; it must not become dependent on RoomUnitServer availability for its own OTA.

### 9.4 Configuration preservation and breaking-update marker

Every firmware entry in `manifest.json` must explicitly declare how its configuration schema is handled. The default must be `migration: in_place` with `requires_factory_reset: false`. A missing config-policy block is a manifest validation error for production releases.

Example normal migration:

```json
"config": {
  "from_schema_min": 1,
  "to_schema": 2,
  "migration": "in_place",
  "requires_factory_reset": false,
  "erase": []
}
```

Example deliberate breaking change (illustrative only):

```json
"config": {
  "from_schema_min": 2,
  "to_schema": 3,
  "migration": "reset_required",
  "requires_factory_reset": true,
  "erase": ["nvs:app_config", "littlefs:/config"]
}
```

Rules:

- Ordinary OTA must preserve Wi-Fi credentials, room IDs/names, room targets, sensor offsets, schedules, display/network preferences, peer registry and other user settings. Do not erase NVS or LittleFS during normal app OTA.
- Prefer versioned, in-place migrations. Back up the old config, write the converted config to a new namespace/temp file, validate it, then atomically switch a version/active pointer. Keep the old copy until the new application has passed first-boot diagnostics and has been marked valid.
- If a breaking release genuinely requires clearing configuration, its signed manifest must explicitly set `requires_factory_reset: true`, state the exact reset scope in `erase`, and provide a human-readable reason/migration note. The web UI must warn and request explicit administrator approval before the destructive step. Never treat a manifest flag alone as permission to erase user data silently.
- Export a backup before reset where possible. Do not erase the OTA data partition, bootloader, partition table, current/previous app slots or unrelated filesystem areas as part of a configuration reset. Erase only explicitly named config namespaces/files/partitions.
- Preserve the old configuration until the new firmware has booted, migrated into a separate schema namespace and passed health checks. Only then perform any approved cleanup. If the new app fails and rolls back, the previous app must still see its previous configuration.
- RoomUnitServer must display which devices require a reset and whether their configuration backup succeeded. For fleet updates, process one device at a time and do not silently reset every room.
- A rollback must not roll back config destructively. Keep migrations backward-compatible during the validation window or maintain old/new config copies until OTA confirmation.

## 10. GitHub Releases and release manifest

Use one GitHub repository. Each tagged release includes all three firmware binaries plus one manifest.

Example release assets:

```text
CentralUnit-v1.2.0.bin
RoomUnitServer-v1.2.0.bin
RoomUnit-v1.2.0.bin
manifest.json
manifest.sig
```

Stable manifest URL pattern:

```text
https://github.com/OWNER/REPOSITORY/releases/latest/download/manifest.json
```

Release-specific asset URLs are selected from the manifest. Use public release assets unless private-release authentication is deliberately designed; do not bake a GitHub personal access token into any ESP32 binary.

### 10.1 Example manifest shape

```json
{
  "schema": 1,
  "release": "v1.2.0",
  "channel": "stable",
  "partition_layout": "heater-4mb-ota-v1",
  "protocol": {
    "major": 1,
    "minimum_minor": 0
  },
  "devices": {
    "centralunit": {
      "version": "1.2.0",
      "file": "CentralUnit-v1.2.0.bin",
      "url": "https://github.com/OWNER/REPOSITORY/releases/download/v1.2.0/CentralUnit-v1.2.0.bin",
      "size": 1125398,
      "sha256": "GENERATED_SHA256",
      "chip_model": "esp32",
      "flash_size": 4194304,
      "partition_layout": "heater-4mb-ota-v1",
      "protocol_major": 1,
      "protocol_minor": 0,
      "config": {
        "from_schema_min": 1,
        "to_schema": 2,
        "migration": "in_place",
        "requires_factory_reset": false,
        "erase": []
      }
    },
    "roomunit_server": {
      "version": "1.2.0",
      "file": "RoomUnitServer-v1.2.0.bin",
      "url": "https://github.com/OWNER/REPOSITORY/releases/download/v1.2.0/RoomUnitServer-v1.2.0.bin",
      "size": 0,
      "sha256": "GENERATED_SHA256",
      "chip_model": "esp32",
      "flash_size": 4194304,
      "partition_layout": "heater-4mb-ota-v1",
      "protocol_major": 1,
      "protocol_minor": 0,
      "config": {
        "from_schema_min": 1,
        "to_schema": 2,
        "migration": "in_place",
        "requires_factory_reset": false,
        "erase": []
      }
    },
    "roomunit": {
      "version": "1.2.0",
      "file": "RoomUnit-v1.2.0.bin",
      "url": "https://github.com/OWNER/REPOSITORY/releases/download/v1.2.0/RoomUnit-v1.2.0.bin",
      "size": 0,
      "sha256": "GENERATED_SHA256",
      "chip_model": "esp32",
      "flash_size": 4194304,
      "partition_layout": "heater-4mb-ota-v1",
      "protocol_major": 1,
      "protocol_minor": 0,
      "config": {
        "from_schema_min": 1,
        "to_schema": 2,
        "migration": "in_place",
        "requires_factory_reset": false,
        "erase": []
      }
    }
  }
}
```

The zero sizes and placeholder hashes above are schema examples, not real build values. Release tooling must fill them from the actual output binaries.

### 10.2 Security

A SHA-256 hash detects corruption only if the manifest itself is trusted. Sign the manifest (or a canonical payload containing all asset metadata) with a private release-signing key held only by the release workflow/operator. Each device embeds only the corresponding public verification key. Verify signature first, then verify the exact binary size and SHA-256 before installation.

Never put the private signing key, GitHub write token or other release secrets into firmware. For a public repository, avoid embedding Wi-Fi passwords in public release binaries.

### 10.3 Release automation

GitHub Actions should build all three targets from a version tag and:

1. Use pinned Arduino CLI, ESP32 Arduino core and library versions.
2. Compile CentralUnit, RoomUnitServer and RoomUnit with their own `BoardConfig` and the common libraries.
3. Verify each binary fits the selected OTA slot (`0x180000` bytes for this layout).
4. Verify device identity and partition layout metadata.
5. Verify the three partition CSV files are identical (or that any deliberate difference is explicitly declared).
6. Generate SHA-256 hashes and exact file sizes.
7. Generate and sign `manifest.json`.
8. Publish the three binaries, manifest and signature as assets of the same GitHub Release.
9. Fail the release if any target fails or exceeds its partition.

Support `stable` and `beta` release channels. Devices select their channel through runtime configuration.

## 11. Timekeeping

- CentralUnit: Wi-Fi/NTP capable by default. Maintain local time state and accept trusted local time synchronization from RoomUnitServer when appropriate.
- RoomUnitServer: authoritative schedule clock; DS3231 is the persistent time source once installed; NTP synchronizes it when Internet is available.
- RoomUnit: obtains time from NTP if direct Internet services are enabled; otherwise receives time synchronization from RoomUnitServer. It should not need accurate Internet time for basic temperature reporting/control.

Use the correct Romanian timezone and daylight-saving rules. Persist time validity/source metadata. Do not treat a timestamp as valid merely because the device has booted. Scheduling must continue from RTC when Internet is unavailable. If both RTC and NTP are unavailable, explicitly flag invalid time and apply a configured safe scheduling policy.

## 12. Web interface, configuration and user experience

RoomUnitServer must provide a complete responsive local web interface, not just a basic relay page.

Minimum sections:

- **Dashboard:** boiler demand/output, current time validity, system health, network state and device list.
- **Rooms:** name/ID, online state, temperature, humidity, target, offset, display setting, Wi-Fi state, Internet policy, ESP-NOW state and firmware version.
- **Room settings:** target temperature, sensor offset, schedule assignment, display on/off, Wi-Fi STA policy, direct Internet allowed/disabled, update source and update channel.
- **Network wizard:** scan 2.4 GHz SSIDs, show RSSI/auth/channel, enter/test credentials, choose this device/selected devices/all devices, stage and commit credential changes, and show per-device results/rollback.
- **Discovery/pairing:** list discovered LAN/ESP-NOW devices, approve/reject new nodes, open/close pairing window, show server identity, peer ID/MAC, protocol compatibility and last-seen/heartbeat.
- **Channel manager:** current AP channel, channel policy (AUTO/follow AP or commissioning SoftAP channel), expected/actual channel mismatch, pending transaction, READY/REJECTED/REJOIN status and router-AUTO recovery.
- **Fallback portal:** captive-portal URL, AP status, connected clients and setup instructions.
- **Schedules:** weekly/day-based schedules, target values, enable/disable and validation.
- **Devices:** identity, role, hardware revision, IP, RSSI, Wi-Fi channel, last-seen, protocol/firmware version, LAN discovery state, ESP-NOW pairing/link state and diagnostics.
- **Updates:** latest release, per-device compatibility, update source, check/download/install controls, progress, errors and rollback state.
- **Network:** router status, IP, RSSI, current channel, Internet reachability, fallback AP/captive portal status, credentials management and channel migration status.
- **Logs:** recent events and diagnostics.
- **System:** timezone, RTC/NTP, configuration backup/restore and system settings.

The UI must distinguish Wi-Fi association from Internet reachability and from ESP-NOW peer connectivity.

## 13. Logging and diagnostics

Keep a RAM ring buffer for at least the last 10 log messages on CentralUnit/RoomUnitServer/RoomUnit as practical. RoomUnitServer web UI should expose richer log history where storage permits.

Log events:

- Boot/reset reason and firmware/partition identity.
- Configuration loaded/migrated/invalid.
- Wi-Fi connect/disconnect/reconnect, RSSI, IP and channel changes.
- Internet check state or policy disabled.
- Fallback AP/captive portal activation/deactivation, DNS/HTTP portal requests and provisioning sessions (never log passwords).
- mDNS/UDP discovery requests/offers, device pairing approval/rejection and duplicate-ID warnings.
- Wi-Fi scans, credential test results (never log passwords), staged credential changes, commit and rollback.
- ESP-NOW peer online/offline, packet failures, retry/ACK timeout and peer re-add.
- Channel transaction IDs, PREPARE/READY/COMMIT/ABORT, old/new channel, AP BSSID, missed participants and rejoin completion.
- Sensor ready/warm-up/error state.
- Schedule transitions and calculated heating demand.
- Relay state changes and reason.
- OTA check, manifest validation, download, hash/signature result, install, reboot, diagnostics and rollback.
- RTC/NTP sync and clock validity.

Callbacks should enqueue log records; do not perform filesystem or serial-heavy work inside Wi-Fi/ESP-NOW callbacks.

## 14. Current known issues and historical fixes

- CentralUnit ST7789 flicker was fixed by partial redraw instead of full-screen fills.
- CentralUnit ST7789 orientation was fixed using rotation 1 and MADCTL `0x20`.
- CentralUnit relay input issue was fixed using BC547 plus 1 kΩ base resistor; GPIO25 HIGH activates the relay.
- RoomUnitServer previously experienced router Wi-Fi disconnection while ESP-NOW communication continued. Reconnect logic needs robust verification.
- A previous 1–5 minute relay command delay was encountered and fixed; avoid blocking or slow polling paths.
- RoomUnitServer previously showed a generic hostname instead of `roomunit`; use a deliberate hostname such as `roomunit-server` and verify DHCP/mDNS behavior.
- Per-room temperature offsets are required.
- DS3231 was planned/ordered; installation and wiring status must be checked.
- CentralUnit Windows upload was failing with CH340 `Wrong boot mode detected (0x17)` while Linux auto-upload worked. Pressing BOOT on Windows allowed flashing. Do not change working board hardware to address this without further software-side diagnosis.

## 15. Build, test and implementation strategy

Do not refactor all firmware and introduce OTA simultaneously. Stabilize the baseline incrementally.

### Phase 1 — Inventory and freeze

- Inspect current source folders and actual wiring.
- Record current board models, flash capacities and core/library versions.
- Identify the actual ESP-NOW implementation and current radio channel behavior.
- Inventory existing settings and data formats before migration.
- Separate working behavior from planned/unimplemented behavior.

### Phase 2 — Shared project structure

- Create common repository structure.
- Move reusable code into HeatingCore.
- Create a single HeatingSecrets library/header.
- Put all board pins in role-specific BoardConfig files.
- Keep simple `.ino` entry points.
- Ensure each target compiles before any architecture behavior changes.

### Phase 3 — Network policy, provisioning and discovery

- Implement shared Wi-Fi state machine and consume one common `HeatingSecrets` provisioning seed.
- All devices join STA by default; `WIFI_CHANNEL=0` means follow/detect the actual AP channel.
- Add per-device `internet_access_enabled` and `update_source`; keep LAN reachable in server-relay mode.
- Implement asynchronous Wi-Fi scan/credential test wizard and safe staged credential changes.
- Implement LAN discovery using mDNS plus UDP same-subnet fallback.
- Implement ESP-NOW broadcast discovery, authenticated pairing, persistent peer registry and recovery/re-add.
- Add explicit Wi-Fi, Internet and ESP-NOW status/channel indicators to each RoomUnit display.
- Implement coordinated channel PREPARE/READY/COMMIT/rejoin for planned changes and recovery for router AUTO changes.
- Implement `FallbackHeatControl` DNS/HTTP captive portal and first-boot provisioning.
- Test fallback AP after 60 seconds without router Wi-Fi, including phone captive-portal behavior.

### Phase 4 — Configuration and time

- Version NVS/LittleFS schemas.
- Implement per-room targets and offsets.
- Implement display enable/disable.
- Integrate DS3231 when installed.
- Implement NTP synchronization and local time distribution.
- Test schedules through router/Internet failure.

### Phase 5 — Partition migration

- Verify physical flash size on every device.
- Test the 4 MB partition table separately on each target.
- Back up old configuration/data.
- Perform one-time USB migration.
- Confirm OTA slots, LittleFS and persistent configuration.

### Phase 6 — OTA engine and signed release manifest

- Implement direct GitHub OTA on a test node.
- Add manifest parsing, compatibility and signature checks.
- Add streaming SHA-256 verification and inactive-slot writing.
- Enable/test rollback and application-level diagnostics.
- Add per-firmware configuration schema/migration/reset markers to the signed manifest.
- Test config-preserving migration, explicit approved reset, backup/restore and rollback with old config intact.
- Test corrupted manifest/image, interrupted download, power loss during download and failed first boot.

### Phase 7 — Server relay and fleet orchestration

- RoomUnitServer checks GitHub and relays firmware over LAN.
- RoomUnit can use direct GitHub or server relay based on room configuration.
- Add update state/progress to the web UI and node display.
- Update nodes sequentially, then CentralUnit, then Server for coordinated fleet releases.

### Phase 8 — CI release pipeline and production hardening

- Tag-driven builds for all targets.
- Generate binary sizes, checksums, signed manifest and GitHub Release assets.
- Test mixed firmware/protocol versions.
- Test network loss, server loss, router channel change, fallback AP, RTC invalidity and reboot during heating.
- Test local manual recovery through USB.

## 16. Acceptance criteria

The architecture is considered ready for normal use only when all of the following pass:

### Build and flash
- All three targets compile reproducibly from pinned toolchain/library versions.
- Each binary fits its 1.5 MiB OTA application slot.
- All devices have verified compatible 4 MB partition tables, or a separately documented table for any different hardware.
- NVS and filesystem data survive ordinary application OTA.

### Network
- All devices connect to router Wi-Fi by default using NVS credentials or the single shared local provisioning seed.
- An unprovisioned device scans networks and uses the wizard/captive portal to select an SSID and test the supplied password.
- Devices discover RoomUnitServer over mDNS/UDP on LAN without a manually entered server IP.
- New devices discover RoomUnitServer over ESP-NOW on the current compatible channel and require authenticated pairing approval.
- A room can disable direct Internet services without losing LAN access to RoomUnitServer.
- RoomUnit display shows Wi-Fi link/RSSI/channel, Internet policy/reachability and ESP-NOW status/last-seen independently.
- Network wizard can scan, test, stage and distribute credentials to selected enrolled devices securely.
- Planned channel changes require all selected online devices to return READY before COMMIT; missed devices are shown and handled by explicit policy.
- Router AUTO-channel changes cause automatic STA reconnect, channel re-detection, LAN rediscovery and ESP-NOW peer recovery. A short packet interruption is accepted; permanent node loss is not.
- RoomUnitServer enables `FallbackHeatControl` after 60 seconds without router Wi-Fi and provides wildcard DNS + HTTP captive portal behavior.
- ESP-NOW control communication survives router Internet outage and does not rely on GitHub.

### OTA
- Each device can update directly from GitHub when configured to do so.
- A RoomUnit with Internet disabled can request an update through RoomUnitServer relay.
- Server relay streams firmware without storing the whole image in RAM or the 960 KiB filesystem.
- Wrong-role, wrong-chip, wrong-layout, oversized, bad-signature and bad-hash binaries are rejected.
- Interrupted download leaves the currently running firmware bootable.
- Failed new firmware rolls back where rollback support is enabled.
- A successful new firmware confirms itself only after role-specific health checks.
- OTA does not erase or corrupt room settings/schedules.
- Every release explicitly declares configuration schema migration policy; any reset-required update has a signed marker, exact reset scope, backup and explicit administrator approval.
- A failed first boot/rollback retains the old configuration so the previous firmware can operate.

### Heating operation
- No Internet/GitHub dependency for relay control or schedules.
- CentralUnit validates demand messages and expires stale commands.
- Server loss enters a defined, tested degraded mode.
- OTA/reboot uses a defined relay-safe sequence.
- Display disable does not disable control/network logic.

## 17. Rules for future AI-assisted code changes

When continuing development, the coding assistant must:

1. Inspect the actual current source before changing or regenerating files.
2. Treat this document as architecture intent, but treat the current tested source and wiring as authoritative for implementation details.
3. Never invent GPIO assignments, sensor pins, board models, libraries or existing features.
4. Preserve confirmed working behavior: CentralUnit ST7789 orientation/partial redraw, AHT21/ENS160 behavior, GPIO25/BC547 relay logic and existing ESP-NOW communication unless a deliberate migration is planned.
5. Make changes in small compile-tested steps and provide complete replacement files or a clean patch.
6. Keep common behavior in HeatingCore and board pin mappings in each BoardConfig.
7. Never duplicate shared secrets/config files across the three firmware folders.
8. Keep Wi-Fi, Internet permission, LAN reachability and ESP-NOW as separate states.
9. Never send firmware binaries over ESP-NOW.
10. Never use blocking network operations in the main heating-control path.
11. Never erase NVS/LittleFS during ordinary application OTA.
12. Include explicit build/flash commands and timeouts for commands that may hang.
13. Report what is implemented, what is only designed, and what remains unverified.
14. Do not claim literal zero-packet-loss channel migration is possible on a single-radio ESP32. Use acknowledged preparation, a scheduled coordinated transition and automatic rejoin; treat router AUTO changes as externally initiated recovery.
15. Never manually force an ESP32 STA to a channel different from its associated AP. Detect/follow the AP channel; use fixed channels only for standalone commissioning/SoftAP cases.
16. Never send Wi-Fi passwords or key material in discovery broadcasts or unauthenticated messages.
17. Keep captive portal DNS/HTTP handling separate from HTTPS; never attempt HTTPS interception.
18. Preserve user configuration by default; only reset explicitly named configuration scopes after signed-manifest validation, backup and administrator approval.

---

## 18. Official technical references

These references define the platform constraints used in this architecture. Check the version matching the installed Arduino-ESP32 core before implementation because Arduino-ESP32 wraps ESP-IDF APIs and behavior can vary by core release.

- Espressif ESP-IDF OTA, OTA slots, OTA data partition and rollback: https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/ota.html
- Arduino-ESP32 custom partition tables: https://docs.espressif.com/projects/arduino-esp32/en/latest/tutorials/partition_table.html
- Espressif ESP-NOW API, current-channel peer behavior (`channel = 0`), encryption, peer limits and callbacks: https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/network/esp_now.html
- Espressif ESP-IDF Wi-Fi API, scans, channel get/set behavior and scan/channel-switch constraints: https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/network/esp_wifi.html
- Espressif Wi-Fi event description, including STA connection/channel lifecycle: https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-guides/wifi-driver/overview.html
- Android captive portal detection and captive portal API behavior: https://developer.android.com/about/versions/11/features/captive-portal
- Arduino: locations of sketches, libraries, board cores and configuration: https://support.arduino.cc/hc/en-us/articles/4415103213714-Find-sketches-libraries-board-cores-and-other-files-on-your-computer
- Arduino: Sketchbook location: https://support.arduino.cc/hc/en-us/articles/4412950938514-Open-the-Sketchbook-folder
- GitHub Releases documentation: https://docs.github.com/en/repositories/releasing-projects-on-github/about-releases

---

## 19. Immediate next engineering milestone

Before adding OTA code, perform a source/hardware inventory and create the shared repository structure. Then implement the shared `HeatingSecrets` provisioning seed, NVS credential model, network wizard, LAN/ESP-NOW discovery and authenticated pairing. Add the coordinated channel transaction and router-AUTO recovery, plus the `FallbackHeatControl` captive portal. Verify the 4 MB flash size and partition compatibility of all three physical board types.

Do not implement channel migration as sequential one-node-at-a-time radio switching. The design is PREPARE/READY from all required participants, then a scheduled coordinated transition, followed by automatic LAN/ESP-NOW rejoin. A router-initiated AUTO channel change is handled as an external event; the firmware cannot require pre-change acknowledgements from a router it does not control.

The first OTA proof-of-concept should be performed on one RoomUnit, not on the live CentralUnit boiler controller. Once direct OTA, image verification, rollback, config-preserving migration and health checks are proven, add the RoomUnitServer relay path and then CentralUnit OTA.


---

# Revision 3.0 — authoritative architecture decisions (2026-12-02)

This section records the latest agreed decisions and takes precedence over older wording elsewhere in this document where the two conflict. In particular, references to “three firmware targets” mean three original use cases/presets, not three separate source projects. The implementation is a single configurable firmware platform.

## 20. Core architecture: autonomous devices, centralized administration

**Chosen operating model: autonomous devices, centralized administration.**

- Every ESP32 is a first-class device with a unique immutable hardware identity, its own persistent configuration, its own local control loop, local diagnostics and its own ability to recover/rejoin the network.
- A device must not require RoomUnitServer to boot, read sensors, display local information, execute its locally cached safe behavior or maintain a safe relay state.
- A coordinator-capable device provides centralized discovery, administration, scheduling coordination, configuration backup/restore, fleet OTA orchestration and a full web UI.
- The coordinator keeps a cached, revisioned copy of each device configuration. The device's active local configuration remains authoritative for what that device is actually running. A cached server copy must never silently overwrite a newer local revision.
- When the coordinator is offline, devices continue autonomously and remain locally configurable where their web/admin capability is enabled. On reconnection, revisions are compared and conflicts are presented/resolved explicitly.
- A combined `CentralServer` profile is valid: one ESP32 can have the boiler relay, room sensors, display/buttons, coordinator, scheduler and full web server. It manages itself through exactly the same Device Manager and configuration APIs used for remote nodes.
- Multiple coordinator-capable devices require explicit primary/standby election or a manually selected primary. Only one active scheduler/boiler-demand authority may issue authoritative system decisions at a time. Standby takeover must use leases/epochs and stale-command rejection; never allow split-brain schedulers.

### 20.1 One codebase, build profiles and capabilities

Use one Arduino sketch/project entry point and shared application framework. `ThermalAnarchy.ino` should only instantiate the app and call `begin()`/`loop()`. Build scripts select a profile and board, for example:

```powershell
.\tools\build.ps1 -Board doit_esp32_devkit_v1 -Profile Central
.\tools\build.ps1 -Board doit_esp32_devkit_v1 -Profile Room
.\tools\build.ps1 -Board doit_esp32_devkit_v1 -Profile Server
.\tools\build.ps1 -Board doit_esp32_devkit_v1 -Profile CentralServer
.\tools\build.ps1 -Board doit_esp32_devkit_v1 -Profile CentralServer -PinConfig .\pin-layouts\centralserver-rev1.json
```

Profiles are approved combinations, not an unrestricted combinatorial explosion. Build capabilities independently, for example `HAS_BOILER_RELAY`, `HAS_ROOM_SENSORS`, `HAS_AIR_QUALITY`, `HAS_DISPLAY`, `HAS_BUTTONS`, `HAS_RTC`, `HAS_WIFI`, `HAS_ESPNOW`, `HAS_WEB_SERVER`, `HAS_COORDINATOR`, `HAS_SCHEDULER`, `HAS_OTA_CLIENT` and `HAS_OTA_COORDINATOR`. Role labels (`Central`, `Room`, `Server`, `CentralServer`) are convenient presets over these capabilities.

Separate **board profile** from **build profile**:

- Board profile describes chip/module, flash/PSRAM, GPIO capabilities/reservations, peripheral electrical/driver compatibility and default pin layout.
- Build profile selects software capabilities and app composition.
- Runtime configuration controls whether compiled capabilities are enabled and how they behave.
- A runtime UI must never claim it can enable a capability that was not compiled into the binary. Such settings are shown as unavailable/requires firmware rebuild.

Use explicit module registration/composition, not a monolithic application full of scattered `#ifdef` blocks. Each optional module must compile out cleanly when its capability is absent. Shared core services include identity, configuration, storage, logging, diagnostics, network, discovery, ESP-NOW, OTA and time. Hardware drivers remain isolated behind interfaces.

## 21. Board profiles, pin layouts and persistent pin configuration

Pin assignments are not global constants in shared application code. Every device has a board profile and a persistent per-device pin map.

Recommended source layout:

```text
ThermalAnarchy/
  ThermalAnarchy.ino
  boards/
    doit_esp32_devkit_v1/
      board.json
      board_pins.default.json
    <other-board-id>/
      board.json
      board_pins.default.json
  pin-layouts/
    centralserver-rev1.json
    room-display-rev1.json
    custom-installation.json
  profiles/
    Central.h
    Room.h
    Server.h
    CentralServer.h
  libraries/
    HeatingCore/
    HeatingSecrets/
  tools/
    build.ps1
    build.sh
    release.py
```

`board.json` describes the physical board and its GPIO rules: chip/module, flash size, PSRAM, input-only pins, flash/PSRAM-reserved pins, strapping-pin cautions, UART/debug reservations, output capability, peripheral/bus support and board revision. These rules must be chip/board-specific; do not assume ESP32 classic restrictions apply to every ESP32 variant.

`board_pins.default.json` is the factory/developer default pin map for that board. A build may optionally pass `-PinConfig <file>` to provide a custom pin layout. The selected map is embedded as **factory defaults** and identified by a hash/build metadata. It is not a command to overwrite a device's active configuration on every boot or OTA update.

At first initialization only, the device imports the selected build pin map into persistent storage. Thereafter `/config/board_pins.config` (JSON content; `.config` filename) is the active per-device map and survives normal firmware OTA. The factory default and active user configuration must remain distinct. A firmware update may offer a new factory default, but must not replace the active map without an explicit migration/administrator action.

Pin maps should model shared buses once and peripherals by reference, e.g. SPI bus `spi0` with SCLK/MOSI/MISO and display CS/DC/RESET; I2C bus `i2c0` with SDA/SCL and AHT21/ENS160/DS3231 devices. Include enable flags, driver/type, electrical polarity, dimensions/orientation and relevant bus settings. Do not duplicate shared bus pin definitions inside every peripheral object.

### 21.1 Configuration layers

Keep these distinct and independently versioned:

1. `board_pins.config`: physical GPIO/bus/peripheral wiring for this device.
2. `device_config.json`: room identity/name, enabled runtime features, display preferences, network policy, room target, sensor calibration/offsets and other operational preferences.
3. `schedule.json` (or equivalent schedule store): calendar rules, exceptions and overrides.
4. NVS: credentials, cryptographic keys, compact security/boot metadata and small critical key-value state.
5. Factory/build metadata: board ID, profile ID, compiled capability list, factory pin-map hash, firmware version and partition-layout ID. This is diagnostic metadata, not mutable user configuration.

Use atomic writes (write temporary file, validate, flush, then rename/swap), schema versions, checksums and a last-known-good snapshot. Never format LittleFS automatically because a mount or parse failed. Recover from backup or enter configuration recovery mode.

### 21.2 Web pin editor and transactional application

Every device with Wi-Fi and the admin UI capability exposes local authenticated configuration pages. A coordinator-capable device exposes the full system UI and can edit its own pins or remotely edit any enrolled device's pins through the same configuration API. Non-coordinator devices expose a smaller local UI with the same authentication system and relevant device-level settings.

The pin editor must show GPIO availability and restrictions, bus sharing, occupied pins, input/output suitability, boot-strapping cautions, unsupported pins and detected conflicts. Validate in both browser and firmware; browser validation is convenience, firmware validation is authoritative. Never permit unsafe GPIO assignments merely because a client submitted them.

Pin changes are transactional:

1. Read current active config and revision.
2. Edit a staged candidate.
3. Validate board restrictions, conflicts, peripheral compatibility and safety constraints.
4. Save as pending config without destroying the active config.
5. Put outputs into defined safe states, reboot and initialize from pending config.
6. Run hardware/communication diagnostics and expose a confirmation window (nominally 60 seconds, configurable).
7. On confirmation, promote pending to active and preserve the previous snapshot. On timeout, failed initialization or explicit rejection, restore the previous config and reboot/recover.

The physical boiler relay must be driven to its documented safe state before GPIO reconfiguration and before application services start. Relay output must not pulse during pin changes. Some peripherals cannot be fully self-tested electrically; show “not verified” rather than claiming success. Provide a physical/recovery mechanism if a bad pin map disables the normal web UI.

## 22. Device identity, enrollment and authentication

Use the ESP32 factory/base MAC derived from eFuse as the stable hardware identity, not an arbitrary active STA/AP interface MAC that may be changed. Store a canonical device ID such as `ESP32-AABBCCDDEEFF`, plus board ID, profile ID, hardware revision, firmware version and protocol version.

MAC is an identifier, not authentication. During authenticated enrollment, provision a per-device key/credential and establish encrypted/authenticated management. Do not trust a device solely because it announces a known MAC. Support credential rotation and revocation. Never broadcast Wi-Fi passwords, admin passwords or private keys. ESP-NOW management/control should use encrypted unicast with per-peer keys where supported; LAN APIs must use authenticated sessions and replay protection.

Use a common administrator identity across local device interfaces, but do not hardcode a reusable plaintext password into public firmware. The coordinator securely provisions verifier/credential material to enrolled devices. Devices retain enough local authentication material to allow local administration while the coordinator is offline. Password reset/recovery must be explicit and auditable.

## 23. Centralized Device Manager, local UI and backup/restore

The full web interface is enabled by `HAS_WEB_SERVER` + `HAS_COORDINATOR` (or the chosen explicit full-admin capability). It includes itself as a normal device entry. Selecting “this device” opens the same pin/configuration editor used for remote devices. Selecting a remote node invokes its authenticated configuration API through LAN; the server does not edit an unrelated device's flash directly.

A non-server node exposes a lightweight local web UI after the shared login page: device status, pin/bus assignment, sensor/display/RTC settings, network policy, firmware/version, configuration import/export and reboot/recovery. The full coordinator UI adds fleet view, schedules, remote configuration, backup/restore, OTA orchestration, logs and device enrollment.

The Device Manager stores a revisioned cache of every device's exported config, with `device_id`, board ID, profile, schema versions, config revision, active/pending state, timestamp and checksum. It displays last-seen and whether the cache matches the live device. It must not silently overwrite a newer device revision. Remote changes are staged on the target, validated there, applied/rebooted there and confirmed by that target.

Provide a ZIP backup containing a manifest and one directory per device ID, for example:

```text
ThermalAnarchy_Backup_<timestamp>.zip
  manifest.json
  coordinator/<device-id>/device_info.json
  coordinator/<device-id>/board_pins.config
  coordinator/<device-id>/device_config.json
  coordinator/<device-id>/schedule.json
  devices/<factory-mac-id>/identity.json
  devices/<factory-mac-id>/board_pins.config
  devices/<factory-mac-id>/device_config.json
  devices/<factory-mac-id>/schedule.json
  devices/<factory-mac-id>/calibration.json
  checksums.sha256
```

Backups exclude firmware binaries and private keys/passwords by default. Offer a separate explicitly enabled encrypted secrets backup for disaster recovery; never put secrets in an ordinary ZIP. Backup export must clearly label unavailable/offline devices and stale cached copies.

Restore modes: restore all matching enrolled devices; restore selected devices; restore a logical room configuration to a replacement board. A normal restore must match factory MAC/device identity. Never silently apply one device's physical pin map to another MAC. Replacement workflow explicitly maps old logical room identity/settings to the new physical MAC, then validates/adapts pin map against the new board profile and performs fresh key enrollment. A raw full-flash dump is not the normal backup format.

## 24. Dynamic configuration registry and complete web UI

Every compiled module registers its available settings with a common Configuration Registry. Metadata includes stable option ID, category, type, default, bounds/enum, description, sensitivity, required capability, validation rule and whether reboot is required. The web UI builds forms from this registry, so all supported runtime settings are accessible without hand-writing a separate page for each option.

Separate settings by behavior:

- Runtime setting: apply immediately when safe.
- Hardware/pin setting: staged transaction and reboot.
- Build-time capability: read-only status; changing it requires a new firmware build.
- Secret: write/replace only; never return plaintext through read APIs.

Show unavailable capabilities and explain that a rebuild is required. Use one registry for local and centralized UI, with role-based authorization and audit logging. Do not expose debug-only or unsafe factory actions to ordinary users.

## 25. Calendar-based scheduling engine

Scheduling is a first-class local subsystem, not just a weekly time/temperature table. It must support:

- Day-of-week selection and multiple intervals per day.
- Month selection, seasonal enable/disable and date ranges.
- Specific dates, annual recurrence, day-of-month and nth/last weekday rules where practical.
- Holiday/vacation periods and explicit date exceptions.
- Per-room, room-group and whole-system rules.
- Target temperature, operating mode and bounded temporary actions.
- Manual overrides with explicit expiration (duration or end time).
- Winter/summer profiles and frost-protection behavior.
- Rule priority, enabled state, labels and audit/history.
- Import/export and schema migration of schedules.

Represent schedules as versioned data rules, not hardcoded `if` statements or only cron expressions. Evaluation must be deterministic. Recommended precedence: (1) safety/frost protections and hard limits; (2) authenticated emergency override; (3) active time-limited manual override; (4) date-specific exception; (5) seasonal rule; (6) regular weekly schedule; (7) room default target. Define conflict resolution for equal-priority rules and show the winning rule/reason in diagnostics.

Use the IANA timezone `Europe/Bucharest`, including daylight-saving transitions, repeated local times and nonexistent local times. Store recurrence in local civil time with timezone identity; use UTC/monotonic time for durations and expiry. The scheduler continues without Internet using valid RTC/last-known time. If time validity is lost, define safe behavior and expose clock quality; do not silently execute an uncertain calendar schedule. Server may coordinate schedules, but each device retains the last valid schedule/config cache required for autonomous behavior. CentralUnit remains final authority for its physical relay and safety limits.

## 26. Display configuration and status

Display hardware support is build-time; display enabled/disabled is runtime. Build metadata selects driver/controller support. Per-device configuration selects panel width/height, rotation, offsets if needed, theme preference, rounded-corner style/radius and brightness. Validate geometry against the selected driver and panel. UI layout must query display dimensions and adapt; shared screens must not assume 240x320 or 240x280.

Room node status must display Wi-Fi link/RSSI/channel, Internet policy/reachability and ESP-NOW link/peer/last-seen as independent indicators. Wi-Fi connected does not mean Internet is reachable; Internet disabled by policy does not mean Wi-Fi/LAN is disconnected; ESP-NOW availability is a separate radio/peer state.

## 27. 4 MB flash and 1.5 MiB application-slot budget

The planned 4 MB layout remains:

```csv
# Name,   Type, SubType, Offset,   Size,      Flags
nvs,      data, nvs,     0x9000,   0x5000,
otadata,  data, ota,     0xE000,   0x2000,
ota_0,    app,  ota_0,   0x10000,  0x180000,
ota_1,    app,  ota_1,   0x190000, 0x180000,
spiffs,   data, spiffs,  0x310000, 0x0F0000,
```

The two app slots are each `0x180000` = 1,572,864 bytes (1.5 MiB). Filesystem is `0x0F0000` = 983,040 bytes (960 KiB). Metadata consumes the remaining 24 KiB in the defined layout. Verify exact alignment and partition table acceptance with the selected Arduino-ESP32 core/partition generator before flashing. The SPIFFS partition subtype can be mounted through the selected Arduino LittleFS integration only if that core/library configuration supports it; confirm with an actual format/mount/read/write test before production.

**Important size reality:** one prior CentralUnit build reported 1,125,398 bytes. That is about 71.6% of a 1.5 MiB slot, leaving 447,466 bytes before the partition limit. It does not prove that the full feature-rich `CentralServer` build, other board variants or future releases will fit. The full server profile (web UI, TLS/HTTPS client, JSON, scheduler, discovery, ESP-NOW, sensors and display) is the likely largest image and must be measured independently.

Hard build gates:

- Every published binary must be strictly smaller than 1,572,864 bytes; fail the release if it is equal to or larger.
- Set a preferred warning threshold at 1,400,000 bytes (~89% of slot). Builds above it require explicit review; target meaningful headroom for future features.
- CI/build script records binary size for every approved `(board, profile)` combination and compares against previous release. Fail or require review on unexpected growth (suggested review trigger: >5% increase).
- Compile optional capabilities out when absent. Do not link web-server, display, air-quality, RTC or coordinator modules into profiles that do not use them.
- Keep HTML/CSS/JS assets out of firmware where practical. For the server, serve compressed/minified web assets from LittleFS or a compact embedded asset bundle only after measuring the tradeoff. Do not assume 960 KiB is enough for all UI assets plus schedules/config/logs; budget and measure filesystem separately.
- Avoid large dynamic JSON documents, duplicate TLS stacks/libraries, verbose embedded strings and unnecessary fonts/icons. Use streaming HTTP/OTA and bounded JSON parsing. Never load a full firmware image into RAM.
- Use compile-time feature selection and linker map inspection. Record `.text`, `.rodata`, `.data`, `.bss`, heap/stack and worst-case OTA memory requirements. OTA flash size and runtime RAM are separate constraints.
- Keep the same partition layout across compatible boards only when their actual flash size and bootloader support it. Reject 4 MB partition layout on boards with less than 4 MB flash; do not assume every ESP32 board has 4 MB.
- No release is “guaranteed to fit” until all approved profile/board combinations have been built by the pinned toolchain and their actual `.bin` sizes checked. If CentralServer exceeds the budget, reduce/compile out features, optimize assets/libraries, or define a separately approved reduced profile; do not silently shrink OTA slots.

Build output should include a machine-readable report with board ID, profile ID, capability list, toolchain/core versions, partition layout, app binary size, maximum size, percentage, filesystem asset size and build hash.

## 28. Configuration-preserving OTA and schema migration

Normal OTA changes the inactive app slot only. It must preserve NVS, LittleFS, `board_pins.config`, device settings, schedules, calibration, network settings and credentials. Firmware must never treat the embedded factory pin map as an update-time replacement for the active pin map.

Every release manifest declares configuration compatibility/migration metadata, for example:

```json
{
  "config_migration": {
    "required": true,
    "from_schema_min": 1,
    "from_schema_max": 3,
    "to_schema": 4,
    "reset_required": false,
    "reset_scopes": [],
    "backup_required": true
  }
}
```

A destructive/breaking update must explicitly mark `reset_required: true`, enumerate exact reset scopes (never a vague “erase config”), state why, require a successful backup and explicit administrator approval, and preserve unrelated scopes. Manifest must be authenticated by a trusted digital signature; SHA-256 alone is not authenticity. If signature, migration path, backup or approval is missing, reject the destructive update. Migration is transactional: snapshot, migrate to staged files, validate, commit; on failure restore old files/schema. OTA rollback does not automatically roll back NVS/LittleFS, so config migration must be backward-compatible or have its own reversible snapshot/restore mechanism.

## 29. Migration plan from current working firmware to unified platform

Do not begin by rewriting the firmware. First preserve and inventory the known-working projects and physical boards.

**Stage 0 — freeze and backup**
- Copy the complete current CentralUnit, RoomUnitServer and RoomUnit source trees, library versions, Arduino core version, build logs, partition settings and known-good binaries into a dated immutable archive.
- Export current NVS/LittleFS configuration where possible. Record which settings are stored only in source code.
- Photograph/document actual wiring and label each physical ESP32. Record factory/base MAC, board/module, flash size and profile currently installed.
- Do not overwrite or reflash production boards during inventory.

**Stage 1 — extract existing hardware configuration**
- Inspect every `.ino`, `.h`, `.cpp`, build flag and initialization path for GPIO use, SPI/I2C/UART buses, display driver/geometry/rotation, relay polarity, sensor addresses, RTC, buttons, backlight and optional pins.
- Cross-check source findings against physical wiring and previously verified project notes. Mark each assignment `verified`, `source-only`, `physical-only` or `unknown`; never invent missing pins.
- Identify shared buses and conflicts. Check GPIO restrictions against the exact ESP32 chip/module, not just generic board names.
- Generate one `board.json` and one `board_pins.default.json` per real board revision, plus per-installation custom pin layouts where boards of the same model are wired differently.
- Export each installed device's active map to `/config/board_pins.config` JSON style, associated with its factory MAC and board revision. Create a ZIP snapshot and checksum report.

**Stage 2 — establish baseline measurements**
- Build each existing firmware with its current toolchain and save exact binary size, partition table, linker map, RAM/heap data and compile flags.
- Record current behavior and acceptance tests: relay safe/active polarity, sensor readings, display rendering, button mapping, ESP-NOW message behavior, Wi-Fi reconnect and scheduler behavior.
- Verify actual flash size of each physical board. A 4 MB label/assumption is not sufficient.

**Stage 3 — introduce configuration compatibility layer**
- Add board/profile metadata and a loader that reads the exported active pin config while preserving the existing application logic.
- On first boot only, initialize missing active config from the board default or selected build-time custom pin layout.
- Add schema validation, atomic writes, snapshots and recovery. Confirm OTA does not overwrite the active map.
- Keep existing GPIO behavior unchanged; compare old and new pin maps and run hardware regression tests.

**Stage 4 — modularize incrementally**
- Extract common code into HeatingCore in small compile-tested steps: identity/config/storage/logger/diagnostics first, then network/discovery/ESP-NOW, OTA, sensors/display/relay, web UI and scheduler.
- Introduce build profiles and capability gates. Preserve the existing three use cases as presets, then add `CentralServer` composition.
- Avoid changing pin assignments, radio protocol and heating control semantics in the same patch as structural refactors.

**Stage 5 — management and web UI**
- Implement the Configuration Registry, local lightweight UI, full coordinator UI, self-device configuration, remote pin edits, transactional reboot/rollback, ZIP backup/restore and MAC-bound replacement workflow.
- Add calendar scheduler rules and migration only after storage/schema/versioning is stable.

**Stage 6 — OTA and release automation**
- Validate the 4 MB partition layout on one non-critical RoomUnit first; prove USB migration, OTA A/B install, interrupted download behavior, rollback, health checks and configuration preservation.
- Add signed manifest, release build matrix, size gates and server-relayed OTA. Only then enable OTA on CentralUnit/boiler controller.

At every stage, preserve a known-good USB recovery path and retain old firmware binaries and configuration archives.

## 30. Updated release/build matrix and acceptance gates

The release pipeline builds only approved board/profile pairs, for example:

| Board | Profile | Expected capability set | Required checks |
|---|---|---|---|
| DOIT ESP32 DevKit V1 | Central | Relay, room sensors, display/buttons, Wi-Fi, ESP-NOW, OTA client | Relay safety, sensor/display, size, OTA |
| DOIT ESP32 DevKit V1 | Room | Room sensor, optional display/RTC, Wi-Fi, ESP-NOW, OTA client | Pin validation, discovery, status UI, size |
| DOIT ESP32 DevKit V1 | Server | Room + coordinator, web, scheduler, RTC, OTA coordinator | Full UI, calendar rules, size/RAM, OTA relay |
| DOIT ESP32 DevKit V1 | CentralServer | Central + Server capabilities | Self-management, single-authority control, largest image size |

The table is illustrative; only combinations with verified wiring, memory and flash support may be marked release-supported. Each release manifest identifies `board_id`, `hardware_revision` constraints, `profile_id`, capability set, chip/flash requirements, partition layout, firmware version, protocol compatibility, binary size/hash and signed configuration migration policy.

Release acceptance includes:
- Every image fits its 1.5 MiB app slot with the defined warning threshold.
- Every board/profile pair passes GPIO and bus conflict validation.
- Active pin config and all runtime settings survive normal OTA and rollback.
- Server can configure itself and remote enrolled devices using the same API.
- Devices remain autonomous during coordinator/router/Internet loss.
- CentralUnit remains final safe authority for the boiler relay.
- LAN and ESP-NOW discovery recover after reboot/channel changes.
- Backup identifies live versus stale cached configuration and restores only to intended identities.
- Scheduler handles Europe/Bucharest DST, exceptions, overlapping rules and loss of Internet time.

## 31. Updated instructions for future AI-assisted development

In addition to the earlier rules in Section 17:

1. Treat Revision 3.0 and this section as authoritative: one codebase, approved build profiles, composable capabilities, autonomous devices and centralized administration.
2. Do not create/maintain three duplicated firmware source trees. Preserve `Central`, `Room` and `Server` as profile presets and support combined profiles such as `CentralServer`.
3. Keep board hardware limits, default pin layout, custom build pin layout and active persistent pin map separate.
4. Never overwrite active `board_pins.config` or runtime configuration during ordinary OTA. Factory defaults are first-install defaults only.
5. Always inspect and migrate the actual current pin assignments before changing source structure. Unknown GPIOs must remain explicitly unknown until verified.
6. Every pin edit must be validated on-device, staged, applied transactionally and reversible after failed boot/health checks.
7. The coordinator must be able to administer itself using the same Device Manager/configuration API as remote nodes.
8. The device's active local configuration is authoritative; coordinator copies are revisioned backups/caches, not silent remote authority.
9. Implement the calendar scheduler with deterministic precedence and Europe/Bucharest timezone/DST behavior; do not reduce it to a weekly-only table.
10. Build and measure every approved board/profile binary. A 1.5 MiB slot is a hard limit, not a promise that all capability combinations fit. Fail builds above the limit and review builds above 1,400,000 bytes.
11. Do not claim the full CentralServer build fits until its actual binary has been built with the pinned toolchain and measured.
12. Keep web assets and optional drivers out of profiles that do not need them; use linker maps and binary-size reports to control growth.
13. Continue to include command timeouts in container/build commands and preserve USB recovery instructions.
