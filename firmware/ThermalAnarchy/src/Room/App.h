#pragma once
#include <Arduino.h>
#include <DHT.h>
#include <Preferences.h>
#include <math.h>
#include "RoomBoardConfig.h"
#include "HeaterRoomRadio.h"
#include "HeaterRoomDisplay.h"
class RoomNodeApp {
 public:void begin();void loop();
 private:DHT*dht_=nullptr;Preferences prefs_;HCRoomRadio radio_;HCRoomDisplay display_;uint8_t centralMac_[6]{};bool macOK_=false,radioOK_=false,paired_=false,internetAccessEnabled_=true,otaRequested_=false,wifiStarted_=false,otaDownloading_=false,otaRestartRequested_=false;float temperature_=NAN,humidity_=NAN;uint32_t lastSensor_=0,lastPair_=0,lastInfo_=0,lastPartitionInfo_=0,lastUi_=0,lastRxSeq_=0,lastRxMs_=0,otaRequestAt_=0,otaRestartAt_=0;String state_="BOOT",otaAssetUrl_;static bool parseMac(const char*,uint8_t[6]);void handleRadio();bool downloadOta();void tickOta();
};
