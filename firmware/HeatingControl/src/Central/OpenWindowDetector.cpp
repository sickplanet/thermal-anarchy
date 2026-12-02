#include "OpenWindowDetector.h"
#include <math.h>
void OpenWindowDetector::reset(){count_=next_=clearMinutes_=0;lastSampleMs_=0;active_=false;}
bool OpenWindowDetector::sample(float temp,bool heaterOn,uint32_t now){
  if(!isfinite(temp)){reset();return false;}
  // Once tripped, keep monitoring with the heater stopped so the alarm cannot clear
  // immediately just because the relay was switched off.
  if(!heaterOn&&!active_){count_=next_=0;lastSampleMs_=0;return false;}
  if(lastSampleMs_&&(uint32_t)(now-lastSampleMs_)<60000UL)return active_;
  lastSampleMs_=now;samples_[next_]=temp;next_=(next_+1)%WINDOW_SAMPLES;if(count_<WINDOW_SAMPLES)++count_;
  if(count_==WINDOW_SAMPLES){
    const float oldest=samples_[next_];
    const float newest=samples_[(next_+WINDOW_SAMPLES-1)%WINDOW_SAMPLES];
    if(!active_&&heaterOn&&oldest-newest>=0.3f){active_=true;clearMinutes_=0;}
    else if(active_){
      const float previous=samples_[(next_+WINDOW_SAMPLES-2)%WINDOW_SAMPLES];
      if(newest>=previous-0.03f){if(clearMinutes_<20)++clearMinutes_;}else clearMinutes_=0;
      if(clearMinutes_>=20){active_=false;clearMinutes_=0;count_=next_=0;}
    }
  }
  return active_;
}
