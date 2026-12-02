#pragma once
#include <Arduino.h>
class HeatingModeManager {
 public:
  enum Mode:uint8_t { MODE_OFF=0, MODE_ON=1, MODE_AUTO=2 };
  void setMode(Mode m){mode_=m;}
  Mode mode()const{return mode_;}
  const char* name()const;
  void setSeasonalHeatingEnabled(bool enabled){seasonalHeatingEnabled_=enabled;}
  bool seasonalHeatingEnabled()const{return seasonalHeatingEnabled_;}
  // Returns true only when the persisted seasonal state changes.
  bool updateSeasonal(float correctedC,float targetC,bool heaterOn,uint32_t nowMs);
 private:
  Mode mode_=MODE_AUTO;
  bool seasonalHeatingEnabled_=true;
  uint32_t coldSinceMs_=0,summerSinceMs_=0;
};
