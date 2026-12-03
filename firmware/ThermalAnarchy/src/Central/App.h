#pragma once
#include <Arduino.h>
#include <Adafruit_ST7789.h>
#include <Preferences.h>
#include <WebServer.h>
#include "ButtonManager.h"
#include "ConfigStore.h"
#include "DeviceRegistry.h"
#include "DisplayManager.h"
#include "EspNowTransport.h"
#include "HeatingModeManager.h"
#include "LogBuffer.h"
#include "MenuController.h"
#include "OpenWindowDetector.h"
#include "RelayController.h"
#include "RoomSettings.h"
#include "ScheduleEngine.h"
#include "SensorManager.h"
#include "Thermostat.h"
#include "TimeKeeper.h"

class CentralApp {
 public:
  CentralApp();
  void begin();
  void loop();
 private:
  Adafruit_ST7789 display_;
  SensorManager sensors_;
  LocalSensorData local_{};
  ConfigStore configStore_;
  CentralConfig config_{};
  RoomSettings rooms_;
  DeviceRegistry devices_;
  ButtonManager buttons_;
  DisplayManager ui_;
  EspNowTransport radio_;
  TimeKeeper clock_;
  HeatingModeManager heatingMode_;
  Thermostat thermostat_;
  RelayController relay_;
  OpenWindowDetector windowDetector_;
  ScheduleEngine schedules_;
  LogBuffer logs_;
  WebServer web_{80};
  MenuController menu_;
  uint8_t controlRoomId_=0;
  bool fallbackActive_=false,pairing_=false,bootReady_=false,haveLocalState_=false,previousLocalValid_=false,configValid_=false,otaAvailable_=false,otaDownloading_=false,otaRestartRequested_=false,otaRequested_=false;
  uint8_t previousWindowRoomId_=255;
  uint32_t pairingUntil_=0,lastSensorMs_=0,lastControlMs_=0,lastUiMs_=0,lastOnlineMs_=0,bootSafeUntilMs_=0,otaCheckAtMs_=0,otaRestartAtMs_=0;
  String otaLatestTag_,otaAssetUrl_,otaLittleFsUrl_;
  uint8_t stateGatewayMac_[6]{},stateNextRoom_=0;
  bool statePending_=false,stateCentralPending_=false,stateTelemetryPending_=false,statePartitionPending_=false,stateRoomInfoPending_=false,stateRoomPartitionPending_=false;
  uint32_t stateSendAt_=0,lastTelemetryMs_=0;
  float activeTarget_=21.0f,activeCorrected_=NAN;
  void log(const char* text);
  void handleRx();
  void handleFrame(const EspNowRxFrame& frame);
  void sendStateToGateway(const uint8_t mac[6]);
  void tickGatewayState();
  void tickGatewayTelemetry();
  void handleButton(ButtonManager::Button b);
  void tickSensors();
  void tickControl();
  void tickOnline();
  void draw();
  void startPairing();
  void cycleRoom(int direction);
  bool selectedReading(float& raw,float& humidity,bool& online);
  void saveRoom(uint8_t id);
  bool saveConfig();
  bool checkGithubUpdate();
  bool downloadGithubUpdate();
  void tickOta();
  void beginWeb();
  bool webReady_=false;
};
