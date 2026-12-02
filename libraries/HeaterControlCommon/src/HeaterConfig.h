#pragma once
#include <Arduino.h>
#include <stdint.h>

static constexpr uint8_t HC_MAX_ROOMS = 12;
static constexpr uint8_t HC_NAME_LEN = 20;

struct HCRoomConfig {
  uint8_t deviceId = 0;
  char name[HC_NAME_LEN] = "Room";
  float targetC = 21.0f;
  float temperatureOffsetC = 0.0f;
  bool enabled = true;
};

struct HCRoomReading {
  uint8_t deviceId = 0;
  float rawTemperatureC = NAN;
  float humidityPct = NAN;
  uint32_t receivedAtMs = 0;
  int16_t rssi = -127;
  bool online = false;
};

struct __attribute__((packed)) HCRoomSettingsCommand {
  uint8_t deviceId = 0;
  float targetC = 21.0f;
  float temperatureOffsetC = 0.0f;
  uint32_t configRevision = 0;
  char roomName[HC_NAME_LEN] = {0};
};

struct HCRoomScheduleConfig {
  bool enabled = false;
  uint16_t nightStartMinute = 22 * 60;
  uint16_t dayStartMinute = 7 * 60;
  float nightTargetC = 24.0f;
  float dayTargetC = 21.0f;
};

struct __attribute__((packed)) HCThermostatSettings {
  uint8_t selectedRoomId = 0;
  uint8_t heatingMode = 2;
  uint8_t openWindowDetection = 1;
  uint8_t seasonalHeatingEnabled = 1;
  float startDifferentialC = 0.5f;
  float stopDifferentialC = 0.5f;
  uint32_t revision = 1;
};

struct HCRoomSnapshot {
  HCRoomConfig room;
  HCRoomScheduleConfig schedule;
  float rawTemperatureC = NAN;
  float humidityPct = NAN;
  int16_t rssi = -127;
  uint8_t online = 0;
  uint8_t exists = 0;
};

struct __attribute__((packed)) HCTimeSyncPacket {
  uint32_t magic = 0x4843544D;
  uint32_t unixEpoch = 0;
  uint32_t sequence = 0;
  uint8_t ntpValid = 0;
  uint8_t reserved[3] = {0,0,0};
};
