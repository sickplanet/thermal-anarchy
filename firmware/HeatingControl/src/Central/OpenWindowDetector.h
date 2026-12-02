#pragma once
#include <Arduino.h>

class OpenWindowDetector {
 public:
  void reset();
  bool sample(float correctedC,bool heaterWasOn,uint32_t nowMs);
  bool active()const{return active_;}
 private:
  static constexpr uint8_t WINDOW_SAMPLES=21; // one sample each minute, 20-minute span
  float samples_[WINDOW_SAMPLES]{};
  uint8_t count_=0,next_=0;
  uint32_t lastSampleMs_=0;
  uint8_t clearMinutes_=0;
  bool active_=false;
};
