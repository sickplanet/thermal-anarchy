# Event log

CentralUnit maintains a RAM ring buffer of the most recent 10 events. The Settings menu
contains **Logs** and displays newest first, with uptime seconds and message. Events
include boot, sensor faults, heater transitions, room online/offline, pairing, config
changes, time-source changes, schedule pause/resume and open-window detection.
The ring buffer is intentionally bounded; it is diagnostic history, not permanent
storage. A future persistent log can be added without changing the menu contract.
