# Unified ThermalAnarchy firmware

Build and upload `ThermalAnarchy.ino` as the single application entry point.

```powershell
.\tools\build.ps1 -Board doit_esp32_devkit_v1 -Profile Central
.\tools\build.ps1 -Board doit_esp32_devkit_v1 -Profile Room
.\tools\build.ps1 -Board doit_esp32_devkit_v1 -Profile Server
.\tools\build.ps1 -Board doit_esp32_devkit_v1 -Profile CentralServer
```

The profile is compile-time capability selection. The selected capabilities are
listed in `src/Profiles.h`. Board GPIO assignments remain in
`boards/doit_esp32_devkit_v1/board_pins.default.json` and role-specific
compatibility adapters reuse the existing application modules.

Copy `libraries/HeatingSecrets/src/HeatingSecrets.example.h` to
`libraries/HeatingSecrets/src/HeatingSecrets.h` before a local provisioning build.
Public release builds must leave private Wi-Fi and fallback credentials empty.

Run partition validation with:

```powershell
powershell.exe -ExecutionPolicy Bypass -File .\tools\validate-partitions.ps1
```
