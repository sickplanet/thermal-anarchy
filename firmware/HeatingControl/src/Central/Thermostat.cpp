#include "Thermostat.h"
#include <math.h>
bool Thermostat::demand(float temp,float target,float startDiff,float stopDiff,HeatingModeManager::Mode mode,bool valid,bool windowBlocked){
  if(!valid||!isfinite(temp)||!isfinite(target)||mode==HeatingModeManager::MODE_OFF||windowBlocked){demand_=false;return false;}
  if(mode==HeatingModeManager::MODE_ON){demand_=true;return true;}
  const float startAt=target-startDiff,stopAt=target+stopDiff;
  if(!demand_&&temp<=startAt)demand_=true;
  else if(demand_&&temp>=stopAt)demand_=false;
  return demand_;
}
