# ESP32 Multi-Room Heating Control — Technical Handoff

## 1. Project goal and architecture

Custom, standalone, expandable multi-room heating control system built with ESP32 devices and programmed in **Arduino IDE (Arduino framework)**. Home Assistant is optional, not a required dependency for basic heating operation.

Profiles:

- **Central** — physical control panel, local sensors, display, buttons and boiler relay.
- **Server** — Wi-Fi/web server, coordination, schedules and room registry.
- **Room** — room sensor, display and ESP-NOW reporting.
- **CentralServer** — combined Central and Server capabilities.

The authoritative entry point is `firmware/ThermalAnarchy/ThermalAnarchy.ino`.
- Do not make the system dependent on an active Home Assistant instance.

## 2. Communication and networking

Requirements:
- CentralUnit must communicate with RoomUnitServer without depending on the home router.
- Prefer a separate direct ESP-to-ESP communication mechanism (for example ESP-NOW), while RoomUnitServer independently maintains normal router Wi-Fi for its web interface.
- The inter-device link should continue working when RoomUnitServer loses router connectivity.
- RoomUnitServer must reconnect automatically after Wi-Fi interruptions.
- If router Wi-Fi remains unavailable for 60 seconds, RoomUnitServer should enable a fallback access point:
  - SSID: `FallbackHeatControl`
- The fallback AP should make local configuration/control possible.
- Configure Wi-Fi channel and minimum supported Wi-Fi security independently for each firmware.
- Avoid coupling room communication to an HTTP request that can block heating-control updates.

**Known behavior:** CentralUnit and RoomUnitServer have successfully communicated even when RoomUnitServer loses router Wi-Fi. However, the exact transport implementation must be checked in the current source code rather than assumed.

**Previously observed issue:** RoomUnitServer could disconnect from router Wi-Fi after some time and fail to reconnect, while inter-device communication continued. This needs to be diagnosed and fixed robustly.

**Hostname issue:** RoomUnitServer was appearing with a generic ESP hostname rather than `roomunit`. Configure a proper hostname and ensure it is applied to the Wi-Fi connection and any relevant DHCP/mDNS services.

## 3. CentralUnit hardware

Controller:
- ESP32-D0WD-V3, revision 3.1
- DOIT ESP32 DEVKIT V1
- Arduino framework
- Serial port previously used: `/dev/ttyUSB0`

### Display
- ST7789 TFT, 240 × 320.
- Tested and working.
- Wiring:
  - SCLK → GPIO18
  - MOSI → GPIO23
  - CS → GPIO33
  - DC → GPIO27
  - RST → GPIO26
- Initialization: `tft.init(240, 320)`
- Rotation: `1`
- Required MADCTL adjustment: `0x20` (mirror/orientation fix).
- Flickering was fixed by avoiding full-screen fills during normal refresh. Use partial redraws/update only changed display areas.

### Environmental sensors
- AHT21 temperature/humidity sensor, I²C address `0x38`.
- ENS160 air-quality sensor, I²C address `0x52`.
- ENS160 INT is unused.
- ENS160 CS is tied to 3.3 V.
- Display temperature, humidity, eCO₂, TVOC and AQI.
- During ENS160 warm-up, readings can be displayed but must be marked invalid/not ready. Never treat warm-up readings as valid air-quality data.
- I²C pins should be checked against the actual firmware configuration; do not assume undocumented assignments.

### Boiler relay
- Output: GPIO25.
- Relay module: HW-307.
- GPIO25 drives a BC547 transistor through a 1 kΩ base resistor.
- Relay activation logic: `HIGH = ON`.
- The transistor driver fixed the previous issue where the relay module input behaved incorrectly when connected directly to the ESP32.
- Boiler connection: Bosch GC2500W, 24 kW, using the TA1 thermostat connection.
- CentralUnit has successfully controlled the boiler through this connection.

Do not change relay polarity, GPIO assignment or driver topology without checking the working hardware/firmware combination.

### Physical buttons
Six-button interface planned:
- UP
- DOWN
- LEFT
- RIGHT
- OK
- SAVE
- BACK

The button count/layout and final GPIO assignments must be checked against the current source/hardware before implementation. UP/DOWN were previously used for basic relay enable/disable testing.

Desired UI behavior:
- LEFT/RIGHT switch between devices/rooms.
- Display the selected room's information.
- Menu allows editing room target temperature and sensor temperature offset.
- OK enters/confirms selections.
- SAVE commits settings.
- BACK exits/goes to the previous menu.
- UP/DOWN navigate or adjust values according to the active screen.

## 4. RoomUnitServer hardware

- ESP32-based controller.
- 1.69-inch TFT, ST7789V3, 240 × 280.
- Uses the same general display layout/concept as the room nodes.
- Must have a display enable/disable setting in firmware.
- RoomUnitServer also operates the Wi-Fi connection and web server.

Display wiring/layout used for the room-server/room-node family:
- GND → GND
- VCC → 3.3 V
- SCL → GPIO18
- SDA → GPIO23
- RES → GPIO22
- DC → GPIO21
- CS → GPIO5
- BLK → 3.3 V

Important: verify the display controller initialization and dimensions for each individual display. CentralUnit has a different 240 × 320 panel and pin assignment.

## 5. RoomUnit nodes

Each additional room node should support:
- Its own room temperature measurement.
- Its own configurable temperature calibration offset.
- Room-specific target temperature.
- Display with enable/disable option.
- Communication with RoomUnitServer.
- Reporting of sensor data and relevant node status.

Previously described room sensor:
- DHT11.
- VCC → 3.3 V
- DATA → GPIO4
- GND → GND
- 10 kΩ pull-up between DATA and 3.3 V.

The room-node display uses the 1.69-inch ST7789V3 wiring described above.

The system must allow the number of room nodes to grow without requiring fundamental changes to CentralUnit.

## 6. Display and UI requirements

CentralUnit home screen should show:
- Local temperature.
- Local relative humidity.
- ENS160 eCO₂.
- ENS160 TVOC.
- ENS160 AQI.
- Selected/remote room temperature and humidity.
- Room target temperature.
- Relevant heating/relay status.
- Sensor validity/warm-up status where applicable.

LEFT/RIGHT should cycle through available devices/rooms.

Menu should allow:
- Room target-temperature changes.
- Individual room sensor temperature-offset adjustment.
- Device/configuration settings.
- Relay/heating control where appropriate.
- Access to recent system logs.

RoomUnitServer and room nodes should have display enable/disable settings. Disabling a display must not disable sensor sampling, communication, scheduling or heating logic.

UI must remain responsive. Avoid blocking display redraws, long delays, full-screen refreshes, and synchronous network operations in the main control loop.

## 7. Scheduling, RTC and timekeeping

Planned RTC:
- DS3231 module ordered/planned; verify whether it has actually been installed.
- Current fallback approach: obtain time through NTP when RoomUnitServer has internet/router access.
- Scheduling must use correct local time, including Romanian timezone/DST behavior.

Important known limitation:
- The previous design depended on NTP/webserver availability. If RoomUnitServer loses connectivity and has no working RTC/time source, schedules can stop working correctly.
- Integrate DS3231 as the persistent time source once available.
- NTP should synchronize the RTC when connectivity is available, not be the only way to know the current time.
- Define safe behavior after power loss, RTC failure and invalid time.

RoomUnitServer must provide complete schedule configuration through its web interface, not just a basic ON/OFF page.

## 8. Web interface and configuration

RoomUnitServer should host a complete configuration interface, including:
- Heating master enable/disable.
- Per-room temperature and target settings.
- Per-room sensor calibration offsets.
- Heating schedules.
- Device/room status.
- Wi-Fi configuration/status.
- Display enable/disable settings where applicable.
- Logs and diagnostic information.

The web interface must remain usable from the normal Wi-Fi connection and fallback AP.

The system should retain configuration across reboots. Use persistent storage appropriately and validate configuration values before applying them.

## 9. Logging and diagnostics

- Provide a menu showing the last 10 log messages.
- Include important events such as Wi-Fi disconnect/reconnect, fallback AP activation, node disconnection/reconnection, sensor errors, schedule transitions and relay changes.
- Logs should be useful for diagnosing intermittent issues without flooding serial output or blocking the control loop.

## 10. Previously encountered issues and fixes

1. **CentralUnit display flickering:** Fixed by avoiding full-screen fills during normal refresh and using partial updates.
2. **CentralUnit display orientation/mirroring:** Fixed with rotation 1 and MADCTL `0x20`.
3. **Relay module input behavior:** Fixed using BC547 and 1 kΩ base resistor; GPIO25 HIGH activates the relay.
4. **Heating relay delay:** A previous 1–5 minute control delay was encountered and subsequently fixed. Do not reintroduce slow polling/blocking communication.
5. **RoomUnitServer Wi-Fi disconnection:** It could lose router Wi-Fi after some time while remaining connected to CentralUnit. Automatic reconnect/fallback behavior needs verification.
6. **RoomUnitServer hostname:** It showed a generic ESP hostname instead of `roomunit`; fix hostname configuration.
7. **Sensor accuracy:** Per-room temperature calibration offsets are required because individual sensors may have different measurement errors.

## 11. Firmware code organization and coding preferences

Preferred Arduino project structure:

```cpp
#include "src/App.h"

CentralApp central;

void setup() {
    central.begin();
}

void loop() {
    central.loop();
}
```

Use equivalent clean entry-point structure for the other firmware projects.

Keep the implementation modular. Separate responsibilities into components/modules for:
- Application startup and main loop.
- Display/UI.
- Buttons/input.
- Sensors.
- Relay/boiler output.
- ESP-to-ESP communication.
- Wi-Fi/network management.
- Web server.
- Heating/scheduling logic.
- Persistent configuration.
- RTC/timekeeping.
- Logging.

Avoid giant monolithic `.ino` files. Keep hardware pin assignments centralized and documented.

When modifying existing firmware:
- Inspect the actual current project/files first.
- Preserve already-working display, sensor and relay behavior.
- Do not invent pin assignments or claim a feature is implemented without checking.
- Provide complete replacement files or a complete patch, not disconnected fragments.
- Explain exactly which files changed and how to compile/flash each device.
- Include shell commands with explicit timeouts when giving commands that may hang.

## 12. Current hardware/software status — verify before continuing

Known working:
- CentralUnit ESP32 boots and runs.
- Central ST7789 display works with the documented orientation correction.
- AHT21 and ENS160 were tested.
- Central relay output works through BC547 and controls the Bosch boiler.
- CentralUnit and RoomUnitServer have communicated even when the server's router connection was lost.

Still requiring verification or completion:
- Current ESP-NOW/direct communication implementation and reliability.
- Robust Wi-Fi reconnect and `FallbackHeatControl` AP behavior.
- Correct `roomunit` hostname.
- Full RoomUnitServer web configuration and schedule functionality.
- DS3231 installation and RTC/NTP synchronization.
- Independent room-node integration and scalability.
- Persistent per-room targets and temperature offsets.
- Last-10-messages log menu.
- Display enable/disable implementation across server and all nodes.

## 13. Instructions for the next coding session

First inspect the currently available project source and determine which features above are already implemented. Do not regenerate the project from scratch or overwrite working code without a reason.

Establish the actual firmware architecture, communication protocol, pin definitions, libraries and current compile status. Then continue from the existing codebase, prioritizing reliability of heating control, direct device communication, Wi-Fi recovery, persistent configuration and scheduling.

Treat this document as the hardware and design baseline, but treat the actual current source code and tested wiring as the authority for implementation details.