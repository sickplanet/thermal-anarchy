#pragma once
#include <Arduino.h>
#include "HeatingModeManager.h"

class Thermostat {
 public:
  bool demand(float correctedC,float targetC,float startDiff,float stopDiff,
              HeatingModeManager::Mode mode,bool sensorValid,bool windowBlocked);
 private:
  bool demand_=false;
};
