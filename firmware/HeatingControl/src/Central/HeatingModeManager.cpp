#include "HeatingModeManager.h"
#include <math.h>
const char* HeatingModeManager::name()const{switch(mode_){case MODE_OFF:return "OFF";case MODE_ON:return "ON";default:return "AUTO";}}
bool HeatingModeManager::updateSeasonal(float temp,float target,bool heaterOn,uint32_t now){
  if(!isfinite(temp)||!isfinite(target)){coldSinceMs_=summerSinceMs_=0;return false;}
  bool changed=false;
  if(temp<=target-10.0f){
    summerSinceMs_=0;if(!coldSinceMs_)coldSinceMs_=now?now:1;
    if(!seasonalHeatingEnabled_&&(uint32_t)(now-coldSinceMs_)>=8UL*60UL*60UL*1000UL){seasonalHeatingEnabled_=true;changed=true;coldSinceMs_=0;}
  }else coldSinceMs_=0;
  if(temp>=target&&!heaterOn){
    if(!summerSinceMs_)summerSinceMs_=now?now:1;
    if(seasonalHeatingEnabled_&&(uint32_t)(now-summerSinceMs_)>=8UL*60UL*60UL*1000UL){seasonalHeatingEnabled_=false;changed=true;summerSinceMs_=0;}
  }else summerSinceMs_=0;
  return changed;
}
