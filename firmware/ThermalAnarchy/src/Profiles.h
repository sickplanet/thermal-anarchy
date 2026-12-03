#pragma once

#if !defined(HC_PROFILE_CENTRAL) && !defined(HC_PROFILE_ROOM) && \
    !defined(HC_PROFILE_SERVER) && !defined(HC_PROFILE_CENTRAL_SERVER)
#error "A single HC_PROFILE_* build profile must be supplied."
#endif

#ifndef HAS_BOILER_RELAY
#define HAS_BOILER_RELAY 0
#endif
#ifndef HAS_ROOM_SENSORS
#define HAS_ROOM_SENSORS 0
#endif
#ifndef HAS_AIR_QUALITY
#define HAS_AIR_QUALITY 0
#endif
#ifndef HAS_DISPLAY
#define HAS_DISPLAY 0
#endif
#ifndef HAS_BUTTONS
#define HAS_BUTTONS 0
#endif
#ifndef HAS_RTC
#define HAS_RTC 0
#endif
#ifndef HAS_WIFI
#define HAS_WIFI 0
#endif
#ifndef HAS_ESPNOW
#define HAS_ESPNOW 0
#endif
#ifndef HAS_WEB_SERVER
#define HAS_WEB_SERVER 0
#endif
#ifndef HAS_COORDINATOR
#define HAS_COORDINATOR 0
#endif
#ifndef HAS_SCHEDULER
#define HAS_SCHEDULER 0
#endif
#ifndef HAS_OTA_CLIENT
#define HAS_OTA_CLIENT 0
#endif
#ifndef HAS_OTA_COORDINATOR
#define HAS_OTA_COORDINATOR 0
#endif

#if defined(HC_PROFILE_CENTRAL) || defined(HC_PROFILE_CENTRAL_SERVER)
#define HAS_BOILER_RELAY 1
#define HAS_ROOM_SENSORS 1
#define HAS_AIR_QUALITY 1
#define HAS_DISPLAY 1
#define HAS_BUTTONS 1
#define HAS_RTC 1
#define HAS_ESPNOW 1
#define HAS_WIFI 1
#define HAS_OTA_CLIENT 1
#define HAS_SCHEDULER 1
#define HAS_WEB_SERVER 1
#endif

#if defined(HC_PROFILE_ROOM)
#define HAS_ROOM_SENSORS 1
#define HAS_DISPLAY 1
#define HAS_WIFI 1
#define HAS_ESPNOW 1
#define HAS_OTA_CLIENT 1
#endif

#if defined(HC_PROFILE_SERVER) || defined(HC_PROFILE_CENTRAL_SERVER)
#define HAS_ROOM_SENSORS 1
#define HAS_DISPLAY 1
#define HAS_WIFI 1
#define HAS_ESPNOW 1
#define HAS_WEB_SERVER 1
#define HAS_COORDINATOR 1
#define HAS_SCHEDULER 1
#define HAS_OTA_CLIENT 1
#define HAS_OTA_COORDINATOR 1
#endif
