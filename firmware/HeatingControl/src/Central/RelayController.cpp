#include "RelayController.h"
#include "BoardPins.h"
void RelayController::begin(){pinMode(PIN_RELAY,OUTPUT);digitalWrite(PIN_RELAY,RELAY_INACTIVE_LEVEL);on_=false;lastTransitionMs_=millis()-MIN_OFF_MS;}
bool RelayController::outputEnabled()const{return HC_RELAY_OUTPUT_ENABLED!=0;}
void RelayController::writeOff(){digitalWrite(PIN_RELAY,RELAY_INACTIVE_LEVEL);on_=false;lastTransitionMs_=millis();}
void RelayController::writeOn(){
#if HC_RELAY_OUTPUT_ENABLED
  digitalWrite(PIN_RELAY,RELAY_ACTIVE_LEVEL);on_=true;lastTransitionMs_=millis();
#else
  digitalWrite(PIN_RELAY,RELAY_INACTIVE_LEVEL);on_=false;
#endif
}
void RelayController::setDemand(bool demand,bool emergencyOff){
  if(!demand){if(on_&&(emergencyOff||(uint32_t)(millis()-lastTransitionMs_)>=MIN_ON_MS))writeOff();return;}
  if(!on_&&(uint32_t)(millis()-lastTransitionMs_)>=MIN_OFF_MS)writeOn();
}
const char* RelayController::status()const{
#if HC_RELAY_OUTPUT_ENABLED
  return on_?"ON":"OFF";
#else
  return "DISABLED (SAFE BUILD)";
#endif
}
