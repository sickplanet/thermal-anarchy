# System architecture — unified firmware

- **`HeatingControl.ino`** is the only firmware entry point.
- **Central**, **Room**, **Server**, and **CentralServer** are compile-time profiles.

- **CentralUnit** is the only authority for heater relay decisions, room targets/offsets, thermostat settings and time schedules. It keeps operating when the gateway or router is unavailable.
- **RoomUnitServer (ID 1)** provides the DHT11 sensor, optional TFT, Wi-Fi STA/fallback AP, authenticated local web interface, NTP forwarding and ESP-NOW gateway.
- **RoomNode (IDs 2–11)** provide additional raw DHT11 readings and optional TFTs; they do not control heating.
- Room devices transmit raw readings. CentralUnit applies room calibration exactly once.
- Shared protocol-v4 frames are HMAC-authenticated, unicast ESP-NOW peers are encrypted, and web-originated setting commands are acknowledged with the request sequence and persisted configuration revision.

## Configuration authority

Room names, targets, offsets, active control room, heating mode, hysteresis, open-window setting, seasonal state and daily room schedules are persisted by CentralUnit. RoomUnitServer mirrors the current configuration for display/web UI. Router SSID/password, fallback AP credentials and minimum router authentication mode are local gateway settings stored in its NVS.

## Time authority

CentralUnit prefers a valid DS3231. If RTC is unavailable, it accepts fresh time packets forwarded by RoomUnitServer from NTP while the server is connected to an internet-enabled router. When neither source is valid, schedules pause while ordinary thermostat logic continues on the base room target.

## Network

ESP-NOW peers use the current radio channel. `HC_ESPNOW_CHANNEL` is retained as a startup/rendezvous fallback for devices that are not associated with a router. RoomUnitServer follows the router's associated 2.4 GHz channel; CentralUnit and RoomNodes re-add peers using channel `0` when the radio channel is current.

## Safety

Check `HC_RELAY_OUTPUT_ENABLED` in `firmware/HeatingControl/src/Central/BoardPins.h`; the Central profile sets it to `1`. The board default is `firmware/HeatingControl/boards/doit_esp32_devkit_v1/board_pins.default.json`. Validate polarity, transistor/relay driver, electrical isolation, fuse and load rating before connecting a heater. The web server is for trusted LAN use; use a VPN rather than port forwarding for remote access.

## Compatibility

Protocol version 4 is not wire-compatible with protocol-v3 images. Flash all device roles from the same release.
