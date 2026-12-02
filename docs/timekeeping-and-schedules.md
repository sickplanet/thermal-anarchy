# RTC, NTP fallback and schedule policy

CentralUnit clock priority:

1. DS3231 RTC when detected and its oscillator time is valid.
2. NTP time received from RoomUnitServer over the authenticated ESP-NOW link.
3. No valid time.

CentralUnit probes the DS3231 on boot and periodically. Status values are
`AVAILABLE (DS3231)`, `AVAILABLE (NTP)`, or `UNAVAILABLE`. The RoomUnitServer obtains
NTP only while it has internet/network time and broadcasts a time packet every ~15 s.
CentralUnit considers NTP fresh for 90 s. A dead server or stale packets therefore
cause schedule execution to pause automatically.

When neither RTC nor fresh server NTP is available:

- heating remains available in ordinary ON/AUTO thermostat operation using the room's
  base target; no schedule transition is attempted;
- time-of-day schedules are disabled/paused, not evaluated against guessed time;
- display and logs show `SCHEDULE PAUSED - NO TIME`;
- once a valid source returns, schedule evaluation resumes from the current valid time.

When a DS3231 is installed later, it is detected automatically. If it has lost power,
valid server NTP seeds it. A DS3231 that has a valid clock remains preferred even if the
server is offline.
