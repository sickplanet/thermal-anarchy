# Per-room targets and temperature calibration

## Authoritative model

Every room has two independent settings stored by CentralUnit:

- `targetC`: desired temperature for that room (5.0–35.0 °C, UI step 0.5 °C).
- `temperatureOffsetC`: sensor correction (-5.0 to +5.0 °C, UI step 0.1 °C).

Corrected temperature is always `rawTemperatureC + temperatureOffsetC`. RoomNode and
RoomUnitServer transmit raw readings; they must not apply the correction before sending,
otherwise CentralUnit would double-correct. The offset applies to every room, including
the CentralUnit local sensor (device ID 0).

## CentralUnit menu behavior

1. LEFT/RIGHT browse devices/rooms.
2. OK on a device opens that device's menu.
3. Select **Target temperature** or **Sensor offset**; UP/DOWN edits; OK commits;
   BACK cancels/returns.
4. The selected room's target and offset are saved independently. Changing the
   controlling room does not reset either value.

The web UI exposes the same fields. It sends a revision-checked request to CentralUnit;
CentralUnit validates and persists the change, increments config revision, then ACKs.
The web UI must not claim success before that ACK.

## RoomNode

RoomNode sends raw temperature and humidity, device ID, uptime and sequence. It accepts
settings revision notifications for display/diagnostics only. It does not make heating
or calibration decisions.

## RoomUnitServer

RoomUnitServer mirrors room settings and provides per-device editing. It forwards
`targetC` and `offsetC` to CentralUnit. A stale mirror must be refreshed from CentralUnit
on reconnect; the server never overwrites CentralUnit's newer revision.
