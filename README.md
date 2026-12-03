# ThermalAnarchy

![Thermal Anarchy logo](./thermal_anarchy_readme_logo.jpg)

ThermalAnarchy is one Arduino ESP32 firmware platform with four build profiles:

- `Central`: boiler relay, local sensors, display, buttons and embedded status web page
- `Room`: DHT room sensor and optional display
- `Server`: coordinator, web UI, Wi-Fi and scheduling
- `CentralServer`: combined Central and Server capabilities

CentralUnit remains the final heating authority. Room and Server profiles do not bypass relay safety interlocks.

## Requirements

- ESP32 Arduino core `3.3.12`
- Adafruit GFX, ST7735/ST7789, AHTX0, RTClib, DHT and Unified Sensor libraries
- Arduino CLI for script/CI builds
- One private `libraries/HeatingSecrets/src/HeatingSecrets.h`

Copy the public template before building locally:

```powershell
Copy-Item libraries\HeatingSecrets\src\HeatingSecrets.example.h libraries\HeatingSecrets\src\HeatingSecrets.h
```

Never commit `HeatingSecrets.h`. Public GitHub release builds must leave private Wi-Fi credentials empty.

## VS Code build and flash

Open **Run and Debug** and select one of:

- `ThermalAnarchy: Wizard`
- `ThermalAnarchy: Central`
- `ThermalAnarchy: Server`
- `ThermalAnarchy: Room`
- `ThermalAnarchy: CentralServer`

The launch configurations call [tools/build.ps1](./tools/build.ps1). They compile first and ask whether to flash after a successful build. The Wizard also asks for profile, COM port, custom pin layout and optional LittleFS upload. Use `-BuildOnly` for non-interactive validation.

Terminal examples:

```powershell
powershell.exe -ExecutionPolicy Bypass -File .\tools\build.ps1 -Wizard
powershell.exe -ExecutionPolicy Bypass -File .\tools\build.ps1 -Profile Central
powershell.exe -ExecutionPolicy Bypass -File .\tools\build.ps1 -Profile Server -Port COM3 -Flash -UploadLittleFs
```

## Wiring

The default board layout is in [board_pins.default.json](/d:/repos/HeaterControl/firmware/ThermalAnarchy/boards/doit_esp32_devkit_v1/board_pins.default.json). Custom layouts belong in [pin-layouts/](/d:/repos/ThermalAnarchy/firmware/ThermalAnarchy/pin-layouts/).

- Central ST7789: SCLK GPIO18, MOSI GPIO23, CS GPIO33, DC GPIO27, RST GPIO26
- Central I2C: SDA GPIO21, SCL GPIO22
- Central relay: GPIO25, HIGH = relay ON
- Central buttons: GPIO32 UP, GPIO19 DOWN, GPIO16 LEFT, GPIO17 RIGHT, GPIO13 OK, GPIO14 BACK
- AHT21: `0x38`
- ENS160: `0x52`
- Room/server ST7789V3: SCLK GPIO18, MOSI GPIO23, RST GPIO22, DC GPIO21, CS GPIO5
- DHT11: DATA GPIO4 with 10 kΩ pull-up
- ESP-NOW startup channel: channel 6

The relay is an external safety critical output. Keep the heater disconnected until polarity, transistor driver, isolation, fuse and enclosure are physically verified.

## Partition layout

All approved 4 MB profiles use [partitions.csv](/d:/repos/HeaterControl/firmware/ThermalAnarchy/partitions.csv):

- OTA 0: 1.5 MiB
- OTA 1: 1.5 MiB
- LittleFS: 960 KiB
- NVS and OTA metadata: outside application slots

Application OTA must preserve NVS and LittleFS. Changing the partition layout requires a wired migration.

## Web interface

RoomUnitServer and CentralServer profiles serve the full local UI from LittleFS. Central serves a small authenticated firmware-built status page at its LAN IP; it does not require LittleFS. The web interface includes:

- CentralUnit and room status
- Heating controls and room schedules
- Network and fallback AP settings
- Firmware/update settings
- Preconfigured `https://github.com/sickplanet/thermal-anarchy` update repository
- `dev`/`main` release-channel selection (`dev` is the local default)
- Per-board next-flash profile selection
- Per-board direct-Internet allow/disable policy
- Device diagnostics
- Full-width color-segmented flash partition chart with partition name, offset and size
- Firmware, chip, SDK, reset reason and memory information

Board state is exposed as JSON. `/api/devices` returns local and remote board details, while `/api/device-config?id=<id>` reads or writes the next profile and Internet policy. `/api/update/device` checks the selected release channel and starts OTA for the selected board. ESP-NOW carries authenticated control messages and metadata only; firmware binaries transfer over HTTPS.

Remote profile changes are role changes, not cosmetic labels. Select only profiles compatible with the installed sensors, relay, GPIO wiring and board hardware. Direct Internet disabled rejects direct GitHub OTA; server-relayed firmware streaming remains separate planned work.

When the shared protocol changes, flash Central and Server together over USB, upload Server LittleFS assets, then migrate Room nodes to the matching protocol generation before remote OTA. The current protocol is v7.

## OTA and LittleFS behavior

GitHub updates use the release asset API, not the browser download-page URL. The configured `dev` channel selects `dev-v*` releases; `main` selects stable `v*` releases.

The release workflow publishes:

- the profile application at OTA slot 0,
- bootloader and partition-table images for USB web flashing,
- the OTA boot selector,
- a profile-specific LittleFS image for `Server` and `CentralServer`.

An application OTA does not overwrite NVS. For a Server or CentralServer update, the installer downloads and verifies the application image, then downloads and writes the matching LittleFS image to the data partition before restarting. The authenticated remote OTA message carries both asset URLs, so changing a Central board to CentralServer also installs that profile's web files. If the release contains no LittleFS asset (for example an older release), the firmware reports “application only” and leaves the installed web files unchanged. Central and Room profiles do not install a web filesystem.

OTA is still a staged release feature rather than a guarantee: firmware images are checked for size and ESP32 update verification, but cryptographic release signing and full rollback-health confirmation remain planned.

## GitHub Pages web flasher

[web-flasher/](./web-flasher/) is a static browser installer deployed by [.github/workflows/pages.yml](./.github/workflows/pages.yml). The live page is [https://sickplanet.github.io/thermal-anarchy/](https://sickplanet.github.io/thermal-anarchy/). GitHub Pages is configured to publish from GitHub Actions.

The flasher:

- supports current Chrome/Edge Web Serial;
- reads the board profile and firmware version from boot serial;
- detects the ESP32 chip and 4 MB flash size;
- reads and validates all heater-control partition offsets and sizes;
- warns and requires confirmation for unknown or changed profiles;
- lets the operator choose `dev` or `main`, release version and board profile;
- flashes bootloader, partition table, OTA selector, application and optional LittleFS;
- preserves NVS and does not erase the whole chip.

The flasher requires a GitHub release generated by the updated workflow. Older releases may lack bootloader/LittleFS support assets and are intentionally rejected by the flasher.

## Git and releases

Development happens on `dev`. Stable changes merge to `main`.

- `dev` pushes produce prerelease tags such as `dev-v1.0.3`
- `main` pushes produce stable tags such as `v1.0.3`
- Every commit increments firmware patch/revision state
- Patch/revision digits run `0`–`99`
- At `1.0.99`, the next commit becomes `1.1.00`
- The major component advances after 10,000 commit offsets

The CI workflow in [.github/workflows/firmware.yml](/d:/repos/HeaterControl/.github/workflows/firmware.yml) builds all four profiles, creates profile binaries, and publishes branch-specific GitHub releases.

Configure the GitHub update repository in:

- `libraries/HeatingSecrets/src/HeatingSecrets.h` for build defaults
- the board profile's `github_update_url`
- the Network maintenance page for runtime policy

Do not commit private credentials or OTA signing private keys.

## Safety and reboot troubleshooting

CentralUnit boots relay-OFF and waits for valid persisted configuration. It reports reset reason and watchdog state through serial and device diagnostics.

If CentralUnit reboots:

1. Read serial at 115200 baud.
2. Record `RESET reason`, panic, brownout or task watchdog messages.
3. Keep the heater disconnected.
4. Verify GPIO25 is electrically inactive.
5. Verify sensor I2C wiring and power.
6. Preserve the last known-good binary and configuration before OTA changes.
