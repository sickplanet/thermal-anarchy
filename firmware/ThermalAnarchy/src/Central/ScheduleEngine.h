#pragma once
#include <Arduino.h>
#include "HeaterConfig.h"

using DailyRoomSchedule = HCRoomScheduleConfig;

class ScheduleEngine {
 public:
  bool set(uint8_t roomId,const DailyRoomSchedule& s);
  DailyRoomSchedule get(uint8_t roomId)const;
  float targetFor(uint8_t roomId,float baseTarget,uint32_t unixEpoch,bool timeValid)const;
 private:
  DailyRoomSchedule schedules_[HC_MAX_ROOMS]{};
};
