#pragma once
#include <Arduino.h>
#ifndef HC_DISPLAY_ENABLED
#define HC_DISPLAY_ENABLED 1
#endif
class HCRoomDisplay {
 public:
  void begin();
  void update(const char *name,uint8_t id,float temperature,float humidity,const char *state,const char *detail);
 private:
#if HC_DISPLAY_ENABLED
  class Adafruit_ST7789 *tft_=nullptr;
#endif
  uint32_t lastDrawMs_=0;
  bool started_=false;
};
