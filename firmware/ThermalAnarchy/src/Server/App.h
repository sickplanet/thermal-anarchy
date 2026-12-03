#pragma once
#include <Arduino.h>
#include "RoomBoardConfig.h"
#include "HeaterRoomDisplay.h"
#include "SensorManager.h"
#include "ServerConfigStore.h"
#include "WiFiManager.h"
#include "EspNowGateway.h"
#include "TimeSyncService.h"
#include "WebServerManager.h"
class RoomUnitServerApp {
 public:
  void begin();void loop();
  String statusJson();String configJson();String roomsJson();String networkJson();String commandJson();String devicesJson();
  bool submitRoom(uint8_t,float,float,const String&);bool submitThermostat(uint8_t,uint8_t,float,float,bool,bool);bool submitSchedule(uint8_t,const HCRoomScheduleConfig&);
  bool openPairingWindow();bool refreshCentralState();bool submitNetwork(const HCNetworkConfig&);
  bool requestDeviceUpdate(uint8_t deviceId,const char*assetUrl,const char*littleFsUrl){return radio_.requestOta(deviceId,assetUrl,littleFsUrl);}
  HCDeviceUpdateConfig deviceUpdateConfig(uint8_t id){return store_.loadDeviceUpdateConfig(id);}
  bool saveDeviceUpdateConfig(uint8_t id,const HCDeviceUpdateConfig&c){return store_.saveDeviceUpdateConfig(id,c);}
  bool pushDeviceNetworkPolicy(uint8_t id,bool enabled){return radio_.updateNetworkPolicy(id,enabled,networkConfig_.githubUpdateUrl,networkConfig_.releaseChannel);}
  bool apActive()const{return wifi_.isApMode();}
  bool commandPending()const{return radio_.commandPending();}
  uint32_t commandSequence()const{return radio_.commandSequence();}
  void scheduleRestart(){restartRequested_=true;restartAtMs_=millis()+1500;}
  const HCNetworkConfig&networkConfig()const{return networkConfig_;}
 private:
  HCRoomSensorManager sensor_;HCRoomSensorReading reading_{};HCRoomDisplay display_;HCServerConfigStore store_;HCNetworkConfig networkConfig_{};HCRoomWiFiManager wifi_;HCEspNowGateway radio_;HCTimeSyncService timeSync_;HCWebServerManager web_;
  bool wifiReady_=false,radioReady_=false,restartRequested_=false;uint32_t restartAtMs_=0,lastPairMs_=0,lastStateMs_=0,lastDisplayMs_=0,sequenceStart_=1;String lastMessage_="Booting";
  static bool parseMac(const char*,uint8_t[6]);static String jsonEscape(const String&);HCThermostatSettings thermostatSettings();
};
