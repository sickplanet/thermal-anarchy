#pragma once

#include <stdint.h>

#ifndef HC_FIRMWARE_VERSION
#define HC_FIRMWARE_VERSION "1.0.0"
#endif

enum class HeatingProfile : uint8_t {
  Central = 1,
  Room = 2,
  Server = 3,
  CentralServer = 4
};

struct HeatingCapabilities {
  uint16_t flags = 0;
};

namespace HeatingCore {
static constexpr uint16_t CAP_BOILER_RELAY = 1u << 0;
static constexpr uint16_t CAP_ROOM_SENSORS = 1u << 1;
static constexpr uint16_t CAP_AIR_QUALITY = 1u << 2;
static constexpr uint16_t CAP_DISPLAY = 1u << 3;
static constexpr uint16_t CAP_BUTTONS = 1u << 4;
static constexpr uint16_t CAP_RTC = 1u << 5;
static constexpr uint16_t CAP_WIFI = 1u << 6;
static constexpr uint16_t CAP_ESPNOW = 1u << 7;
static constexpr uint16_t CAP_WEB_SERVER = 1u << 8;
static constexpr uint16_t CAP_COORDINATOR = 1u << 9;
static constexpr uint16_t CAP_SCHEDULER = 1u << 10;
static constexpr uint16_t CAP_OTA_CLIENT = 1u << 11;
static constexpr uint16_t CAP_OTA_COORDINATOR = 1u << 12;

constexpr bool hasCapability(uint16_t flags, uint16_t capability) {
  return (flags & capability) != 0;
}
}
