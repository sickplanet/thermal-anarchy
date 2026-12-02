#pragma once
#include <Arduino.h>

class RelayController {
 public:
  void begin();
  // emergencyOff bypasses the normal minimum-on delay (sensor fault/window alarm).
  void setDemand(bool demand, bool emergencyOff=false);
  bool isOn() const { return on_; }
  bool outputEnabled() const;
  const char* status() const;
 private:
  bool on_=false;
  uint32_t lastTransitionMs_=0;
  static constexpr uint32_t MIN_ON_MS=60000UL;
  static constexpr uint32_t MIN_OFF_MS=60000UL;
  void writeOff();
  void writeOn();
};
