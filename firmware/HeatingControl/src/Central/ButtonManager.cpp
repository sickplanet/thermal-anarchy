#include "ButtonManager.h"
#include "BoardPins.h"
void ButtonManager::begin(){for(uint8_t i=0;i<COUNT;++i){pinMode(pins_[i],INPUT_PULLUP);stable_[i]=lastRead_[i]=digitalRead(pins_[i]);changedAt_[i]=millis();}}
ButtonManager::Button ButtonManager::poll(){
  for(uint8_t i=0;i<COUNT;++i){bool r=digitalRead(pins_[i]);if(r!=lastRead_[i]){lastRead_[i]=r;changedAt_[i]=millis();}
    if(r!=stable_[i]&&(uint32_t)(millis()-changedAt_[i])>=30){stable_[i]=r;if(!stable_[i])return (Button)(i+1);}}
  return NONE;
}
