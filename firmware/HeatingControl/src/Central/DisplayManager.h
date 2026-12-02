#pragma once
#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include "RoomSettings.h"
#include "DeviceRegistry.h"
#include "LogBuffer.h"
#include "MenuController.h"
#include "SensorManager.h"
#include "RelayController.h"
#include "HeatingModeManager.h"
#include "TimeKeeper.h"
#include "OpenWindowDetector.h"
#include "ConfigStore.h"

class DisplayManager {
 public:
  void begin(Adafruit_ST7789& display);
  void drawHome(const RoomSettings&,const DeviceRegistry&,uint8_t selectedId,const LocalSensorData&,
                float controllingTemp,float target,bool usingFallback,const RelayController&,
                HeatingModeManager::Mode,TimeKeeper&,bool seasonalHeatingAllowed,bool windowActive);
  void drawDetails(const RoomSettings&,const DeviceRegistry&,uint8_t id);
  void drawEditor(const RoomSettings&,uint8_t id,MenuController::EditItem item);
  void drawSettings(const CentralConfig&,MenuController::SettingItem,bool pairing);
  void drawLogs(const LogBuffer&,uint8_t index);
 private:
  Adafruit_ST7789* d_=nullptr;
  uint8_t activePage_=0xFF;
  void startPage(uint8_t page,const char* title);
  void textBox(int16_t x,int16_t y,int16_t w,int16_t h,const String& text,
               uint16_t color,uint8_t size,uint16_t background,bool rounded=false);
};
