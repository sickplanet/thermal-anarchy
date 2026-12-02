# Hardware notes

## RoomUnitServer / RoomNode

- ESP32 board with one 2.4 GHz Wi-Fi radio for Wi-Fi STA/AP and ESP-NOW.
- DHT11 on GPIO4, powered from 3V3, with a 10 kΩ DATA-to-VCC pull-up as specified by the user.
- ST7789V3 240 x 280 SPI display: SCK GPIO18, MOSI GPIO23, RESET GPIO22, DC GPIO21, CS GPIO5, BLK 3V3.
- `HC_DISPLAY_ENABLED` and `HC_TFT_ROTATION` are separately configurable in each target's `src/RoomBoardConfig.h`.
- Because BLK is wired to 3V3, the display compile-time option controls the driver, not backlight power.

## CentralUnit

Use the board default in `firmware/ThermalAnarchy/boards/doit_esp32_devkit_v1/board_pins.default.json` and the profile's Central pin module at `firmware/ThermalAnarchy/src/Central/BoardPins.h`; verify all assignments against physical wiring. The central display controller/panel geometry is independent of the 240 x 280 remote-panel geometry.

Check `HC_RELAY_OUTPUT_ENABLED` in `firmware/ThermalAnarchy/src/Central/BoardPins.h`; the consolidated source sets it to `1`. The active board pin map is `firmware/ThermalAnarchy/boards/doit_esp32_devkit_v1/board_pins.default.json`. Never connect mains/heater load until its driver, polarity, isolation, protection and enclosure have been checked physically.
