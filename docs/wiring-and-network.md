# RoomUnitServer and RoomNode wiring / network

The following connections are identical for RoomUnitServer and every RoomNode:

| Device | Pin | ESP32 connection |
|---|---|---|
| ST7789V3 | GND | GND |
| ST7789V3 | VCC | 3V3 |
| ST7789V3 | SCL (SPI clock) | GPIO18 |
| ST7789V3 | SDA (SPI MOSI) | GPIO23 |
| ST7789V3 | RES | GPIO22 |
| ST7789V3 | DC | GPIO21 |
| ST7789V3 | CS | GPIO5 |
| ST7789V3 | BLK | 3V3 |
| DHT11 | Pin 1 / VCC | 3V3 |
| DHT11 | Pin 2 / DATA | GPIO4 |
| DHT11 | Pin 3 / NC | No connection |
| DHT11 | Pin 4 / GND | GND |
| 10 kΩ resistor | — | between DHT11 VCC and DATA |

All grounds must be common. TFT BLK is permanently powered from 3V3; disabling the display in firmware does not electrically switch off the backlight.

## Display options

For Server and Room profiles, use `firmware/HeatingControl/src/Server/RoomBoardConfig.h` and `firmware/HeatingControl/src/Room/RoomBoardConfig.h`:

```cpp
#define HC_DISPLAY_ENABLED 1 // 1 = enabled, 0 = compile display code out
#define HC_TFT_ROTATION 1
```

The renderer initializes the 240 x 280 panel in native dimensions and rotates it to a 280 x 240 landscape canvas. Change rotation to 3 only if the physical panel needs that orientation.

## Radio channel

Set `HC_ESPNOW_CHANNEL` consistently as the commissioning/rendezvous value and keep the 2.4 GHz router on a stable compatible channel. Normal associated STA operation follows the AP channel; ESP-NOW peers use channel `0` rather than a stale forced channel.

## Router Wi-Fi security

Only RoomUnitServer joins infrastructure Wi-Fi. Its Network tab changes the minimum accepted router security (default `3`, WPA2-PSK). RoomNode and CentralUnit do not join the router; the router minimum-security setting does not apply to their ESP-NOW link.

## Credentials and pairing

Use one shared 32+ character random `HeatingSecrets::INSTALLATION_PSK` across all firmware targets. Copy `libraries/HeatingSecrets/src/HeatingSecrets.example.h` to `HeatingSecrets.h`, set `CENTRAL_MAC`, and set RoomUnitServer AP/web credentials. Keep the private header out of the repository.

CentralUnit's pairing menu opens a 60-second window. Pair devices individually. Device IDs: 0 CentralUnit local, 1 RoomUnitServer, 2–11 RoomNodes.
