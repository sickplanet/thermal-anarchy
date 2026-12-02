#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <RTClib.h>
#include "HeaterConfig.h"

class TimeKeeper {
 public:
  enum Source:uint8_t { TIME_NONE, TIME_DS3231, TIME_NTP_SERVER };
  bool begin();
  void acceptNtp(const HCTimeSyncPacket& packet);
  bool valid();
  Source source();
  uint32_t epoch();
  bool scheduleAllowed();
  const char* status();
 private:
  RTC_DS3231 rtc_;
  bool rtcDetected_=false,rtcTimeValid_=false,ntpValid_=false;
  uint32_t ntpEpoch_=0,ntpReceivedMs_=0,ntpSequence_=0;
};
