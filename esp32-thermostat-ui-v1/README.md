# ESP32 Multi-Zone Thermostat Web UI Template

Mobile-first, dark-mode-default Bootstrap 5.3 web interface template designed for an ESP32 central thermostat with remote room nodes.

## File Structure
- `index.html` — Main responsive layout, Central Unit dashboard, Connected Rooms grid, System Info panel, and Bootstrap modals/toasts.
- `css/style.css` — Dark-mode color variables, glass navbar, raw/calibrated temperature pills, touch steppers, and heating animations.
- `js/app.js` — Client-side state model, hysteresis & multi-zone demand evaluator, live offset preview calculator, CSV parser/exporter, and toast/modal controllers (no native `alert()` or `confirm()`).
- `data/rooms_config.csv` — Sample CSV file compatible with ESP32 LittleFS/SPIFFS storage and the built-in UI CSV manager.
- `data/system_info.json` — Example JSON schema for hooking up your ESP32 REST endpoints (`/api/status`, `/api/central`, `/api/room`).

## Sensor Offset Display
Each unit and room card renders:
- **Large Calibrated Temperature**: `effectiveTemp = rawTemp + offset`
- **Small Raw & Offset Pill**: Displays the uncalibrated sensor reading (`Raw: 22.8°C`) alongside the applied calibration (`Offset: -0.5°C`) so you can verify sensor drift at a glance.

## Integrating with ESP32 (`ESPAsyncWebServer` / LittleFS)
1. Upload `index.html`, `css/style.css`, `js/app.js`, and `data/rooms_config.csv` to your ESP32 filesystem (or gzip `.html`, `.css`, `.js` to save flash).
2. Replace the `setInterval` simulation loop in `js/app.js` with `fetch('/api/status')` or a WebSocket listener updating `state.central`, `state.system`, and `state.rooms`.
3. Hook the form submit handlers (`central-config-form` and `room-config-form`) to `POST` JSON or CSV updates back to your ESP32.
