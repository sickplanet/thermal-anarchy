#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "HeaterConfig.h"
struct HCNetworkConfig {
  char ssid[33]={0};
  char password[65]={0};
  char apSsid[33]="FallbackHeatControl";
  char apPassword[65]={0};
  uint8_t minSecurity=3;
  bool internetAccessEnabled=true;
  uint8_t updateSource=0; // 0 = github_direct, 1 = server_relay
  char githubUpdateUrl[129]={0};
  char releaseChannel[8]="dev";
};
struct HCDeviceUpdateConfig {
  char profile[16]="";
  bool internetAccessEnabled=true;
};
class HCServerConfigStore {
 public:
  bool begin();bool paired();void setPaired(bool value);uint32_t reserveSequenceStart();
  HCNetworkConfig loadNetwork(const char*,const char*,const char*,const char*);
  bool saveNetwork(const HCNetworkConfig&);
  bool loadThermostat(HCThermostatSettings&);bool hasThermostat();bool saveThermostat(const HCThermostatSettings&);
  bool loadRoom(uint8_t,HCRoomSnapshot&)const;bool saveRoom(uint8_t,const HCRoomSnapshot&);
  HCDeviceUpdateConfig loadDeviceUpdateConfig(uint8_t id);bool saveDeviceUpdateConfig(uint8_t id,const HCDeviceUpdateConfig&);
 private:
  Preferences prefs_;bool ready_=false;HCRoomSnapshot roomCache_[HC_MAX_ROOMS]{};bool roomCacheValid_[HC_MAX_ROOMS]{};
};
