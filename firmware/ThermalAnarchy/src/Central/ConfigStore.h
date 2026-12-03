#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "RoomSettings.h"
#include "ScheduleEngine.h"
#include <HeatingSecrets.h>

struct CentralConfig {
  uint8_t selectedRoomId = 0;
  uint8_t heatingMode = 2; // 0 OFF, 1 ON, 2 AUTO
  float startDifferentialC = 0.5f;
  float stopDifferentialC = 0.5f;
  bool openWindowDetection = true;
  bool seasonalHeatingEnabled = true;
  bool internetAccessEnabled = true;
  char githubUpdateUrl[129] = {};
  char releaseChannel[8] = {};
  uint32_t revision = 1;
};

class ConfigStore {
 public:
  bool begin();
  bool hasConfig();
  void load(RoomSettings& rooms, CentralConfig& config);
  bool saveRoom(const HCRoomConfig& room);
  void loadSchedules(ScheduleEngine& schedules);
  bool saveSchedule(uint8_t roomId,const DailyRoomSchedule& schedule);
  bool saveConfig(const CentralConfig& config);
 private:
  Preferences prefs_;
  bool ready_ = false;
};
