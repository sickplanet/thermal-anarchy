#include "App.h"
#include "BoardPins.h"
#include <WiFi.h>
#include <SPI.h>
#include <esp_wifi.h>
#include <math.h>
#include <time.h>
#include <esp_system.h>
#include <HeatingCore.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Update.h>
#include <LittleFS.h>
#include <HeatingSecrets.h>
#include "../FirmwareVersion.h"

CentralApp::CentralApp():display_(PIN_TFT_CS,PIN_TFT_DC,PIN_TFT_RST){}
void CentralApp::log(const char*t){logs_.add(t);Serial.printf("[EVENT] %s\n",t);}
void CentralApp::begin(){
  Serial.begin(115200);delay(100);
  esp_reset_reason_t resetReason=esp_reset_reason();
  Serial.printf("[RESET] reason=%d\n",(int)resetReason);
  bootSafeUntilMs_=millis()+10000UL;
  setenv("TZ",HC_POSIX_TZ,1);tzset(); // RTC/NTP store UTC; schedules use local civil time
  relay_.begin(); // output is forced inactive before any other application startup
  SPI.begin(PIN_TFT_SCK,-1,PIN_TFT_MOSI);display_.init(240,320);display_.setRotation(HC_TFT_ROTATION);display_.invertDisplay(false);ui_.begin(display_);
  Wire.begin(PIN_I2C_SDA,PIN_I2C_SCL);
  Wire.setClock(100000);
  Wire.setTimeOut(100);
  sensors_.begin(Wire);clock_.begin();
  configStore_.begin();configStore_.load(rooms_,config_);configStore_.loadSchedules(schedules_);devices_.begin();
  configValid_=configStore_.hasConfig();
  if(!configValid_)config_.heatingMode=0;
  if(!rooms_.find(0))rooms_.set(0,21.0f,0.0f);
  tickSensors();lastSensorMs_=millis();
  buttons_.begin();menu_.setSelectedDeviceId(0);controlRoomId_=0;
  heatingMode_.setMode((HeatingModeManager::Mode)config_.heatingMode);heatingMode_.setSeasonalHeatingEnabled(config_.seasonalHeatingEnabled);
  radio_.begin();
  if(HC_WIFI_SSID[0]){
    WiFi.persistent(false);
    WiFi.setSleep(false);
    WiFi.setAutoReconnect(true);
    WiFi.begin(HC_WIFI_SSID,HC_WIFI_PASSWORD);
  }
  #if defined(HC_PROFILE_CENTRAL)
  beginWeb();
  #endif
  otaCheckAtMs_=millis()+60000UL;
  Serial.printf("[MAC] CentralUnit STA MAC: %s\n", WiFi.macAddress().c_str());
  if(radio_.ready()){for(uint8_t i=0;i<devices_.count();++i){const RegisteredDevice*d=devices_.byIndex(i);if(d)radio_.addEncryptedPeer(d->mac);}}
  log("CentralUnit booted; relay held inactive");
  if(local_.ahtReady)log("AHT temperature/humidity sensor detected");else log("AHT sensor NOT detected");
  if(local_.ensReady)log("ENS160 air-quality sensor detected");else log("ENS160 not detected");
  log(clock_.status());
  if(!radio_.ready())log("ESP-NOW not ready; check HeatingSecrets / radio");
  bootReady_=true;draw();
}
void CentralApp::loop(){
  if(webReady_)web_.handleClient();
  handleRx();
  tickGatewayState();
  tickGatewayTelemetry();
  const uint32_t now=millis();
  if(now-lastSensorMs_>=HC_SENSOR_POLL_MS){lastSensorMs_=now;tickSensors();}
  if(now-lastOnlineMs_>=1000){lastOnlineMs_=now;tickOnline();}
  if(now-lastControlMs_>=1000){lastControlMs_=now;tickControl();}
  if(now-lastUiMs_>=HC_UI_REFRESH_MS){lastUiMs_=now;draw();}
  if(pairing_&&(int32_t)(now-pairingUntil_)>=0){pairing_=false;log("Pairing window closed");}
  ButtonManager::Button b=buttons_.poll();if(b!=ButtonManager::NONE)handleButton(b);
  tickOta();
  delay(2);
}
void CentralApp::tickSensors(){
  sensors_.update(local_);
  if(haveLocalState_&&local_.valid!=previousLocalValid_)log(local_.valid?"Local sensor recovered":"Local sensor fault; relay forced OFF");
  previousLocalValid_=local_.valid;haveLocalState_=true;
  if(local_.valid){
    if(!rooms_.find(0))rooms_.set(0,21.0f,0.0f);
  }else{relay_.setDemand(false,true);}
}
void CentralApp::tickOnline(){devices_.refreshOnlineStates(millis(),HC_ONLINE_TIMEOUT_MS);}
bool CentralApp::selectedReading(float&raw,float&humidity,bool&online){
  const uint8_t id=controlRoomId_;
  if(id==0){raw=local_.temperatureC;humidity=local_.humidityPct;online=local_.valid;return local_.valid;}
  const RegisteredDevice*d=devices_.byId(id);if(!d){online=false;return false;}
  raw=d->reading.rawTemperatureC;humidity=d->reading.humidityPct;online=d->reading.online;return online;
}
void CentralApp::tickControl(){
  if((int32_t)(millis()-bootSafeUntilMs_)<0){relay_.setDemand(false,true);return;}
  if(!configValid_){relay_.setDemand(false,true);return;}
  const uint8_t requested=config_.selectedRoomId;
  const RegisteredDevice*remote=requested?devices_.byId(requested):nullptr;
  fallbackActive_=requested!=0&&(!remote||!remote->reading.online);
  controlRoomId_=fallbackActive_?0:requested;
  if(previousWindowRoomId_!=controlRoomId_){windowDetector_.reset();previousWindowRoomId_=controlRoomId_;}
  float raw=NAN,humidity=NAN;bool online=false;selectedReading(raw,humidity,online);
  activeCorrected_=rooms_.correctedTemperature(controlRoomId_,raw);
  const HCRoomConfig*r=rooms_.find(controlRoomId_);const float base=r?r->targetC:21.0f;
  activeTarget_=schedules_.targetFor(controlRoomId_,base,clock_.epoch(),clock_.scheduleAllowed());
  const bool sensorOK=online&&isfinite(activeCorrected_);
  if(heatingMode_.updateSeasonal(activeCorrected_,activeTarget_,relay_.isOn(),millis())){config_.seasonalHeatingEnabled=heatingMode_.seasonalHeatingEnabled();saveConfig();log(config_.seasonalHeatingEnabled?"AUTO seasonal state: WINTER / heating allowed":"AUTO seasonal state: SUMMER / heating disabled");}
  const bool wasWindow=windowDetector_.active();
  const bool window=config_.openWindowDetection&&windowDetector_.sample(activeCorrected_,relay_.isOn(),millis());
  if(window&&!wasWindow)log("Open-window detected; heating stopped");
  if(!window&&wasWindow)log("Open-window condition cleared");
  if(window){relay_.setDemand(false,true);return;}
  const bool relayWasOn=relay_.isOn();
  HeatingModeManager::Mode effectiveMode=heatingMode_.mode();
  if(effectiveMode==HeatingModeManager::MODE_AUTO&&!heatingMode_.seasonalHeatingEnabled())effectiveMode=HeatingModeManager::MODE_OFF;
  const bool demand=thermostat_.demand(activeCorrected_,activeTarget_,config_.startDifferentialC,config_.stopDifferentialC,effectiveMode,sensorOK,false);
  if(!sensorOK||effectiveMode==HeatingModeManager::MODE_OFF){relay_.setDemand(false,true);}
  else relay_.setDemand(demand,false);
  if(relayWasOn!=relay_.isOn())log(relay_.isOn()?"Relay switched ON":"Relay switched OFF");
}
void CentralApp::handleRx(){EspNowRxFrame f;while(radio_.pop(f))handleFrame(f);}
void CentralApp::sendStateToGateway(const uint8_t mac[6]){
  memcpy(stateGatewayMac_,mac,6);
  statePending_=true;stateCentralPending_=true;stateTelemetryPending_=true;statePartitionPending_=false;stateRoomInfoPending_=false;stateRoomPartitionPending_=false;stateNextRoom_=0;
  stateSendAt_=millis()+100;
}
void CentralApp::tickGatewayState(){
  if(!statePending_||(int32_t)(millis()-stateSendAt_)<0)return;
  bool sent=false;
  if(stateCentralPending_){
    HCThermostatSettings settings{};
    settings.selectedRoomId=config_.selectedRoomId;settings.heatingMode=config_.heatingMode;
    settings.openWindowDetection=config_.openWindowDetection?1:0;settings.seasonalHeatingEnabled=config_.seasonalHeatingEnabled?1:0;
    settings.startDifferentialC=config_.startDifferentialC;settings.stopDifferentialC=config_.stopDifferentialC;settings.revision=config_.revision;
    sent=radio_.sendCentralState(stateGatewayMac_,1,settings);
    if(sent)stateCentralPending_=false;
  }else if(stateTelemetryPending_){
    sent=radio_.sendCentralTelemetry(stateGatewayMac_,relay_.isOn(),relay_.outputEnabled());
    if(sent){stateTelemetryPending_=false;statePartitionPending_=true;lastTelemetryMs_=millis();}
  }else if(statePartitionPending_){
    sent=radio_.sendPartitionInfo(stateGatewayMac_,0);
    if(sent)statePartitionPending_=false;
  }else{
    while(stateNextRoom_<HC_MAX_ROOMS&&(!rooms_.find(stateNextRoom_)||(stateNextRoom_!=0&&!devices_.byId(stateNextRoom_))))++stateNextRoom_;
    if(stateNextRoom_>=HC_MAX_ROOMS){statePending_=false;return;}
    const uint8_t id=stateNextRoom_;
    const RegisteredDevice*d=id?devices_.byId(id):nullptr;
    if(stateRoomPartitionPending_&&d){
      sent=radio_.sendPartitionInfo(stateGatewayMac_,*d);
      if(sent){stateRoomPartitionPending_=false;++stateNextRoom_;}
    }else if(stateRoomInfoPending_&&d){
      sent=radio_.sendRoomInfo(stateGatewayMac_,*d);
      if(sent){stateRoomInfoPending_=false;if(d->partitionCount)stateRoomPartitionPending_=true;else ++stateNextRoom_;}
    }else{
      HCRoomSnapshot s{};s.room=*rooms_.find(id);s.schedule=schedules_.get(id);s.exists=1;
      if(id==0){s.rawTemperatureC=local_.temperatureC;s.humidityPct=local_.humidityPct;s.online=local_.valid?1:0;s.rssi=0;}
      else if(d){s.rawTemperatureC=d->reading.rawTemperatureC;s.humidityPct=d->reading.humidityPct;s.online=d->reading.online?1:0;s.rssi=d->reading.rssi;}
      sent=radio_.sendRoomState(stateGatewayMac_,1,s);
      if(sent){if(d)stateRoomInfoPending_=true;else ++stateNextRoom_;}
    }
  }
  if(!sent)Serial.println("[RADIO] State send failed; retrying");
  stateSendAt_=millis()+(sent?100:1000);
}
void CentralApp::tickGatewayTelemetry(){
  if(statePending_||!radio_.ready()||radio_.recentlySent(100)||(uint32_t)(millis()-lastTelemetryMs_)<HC_TELEMETRY_INTERVAL_MS)return;
  const RegisteredDevice*gateway=devices_.byId(1);
  if(!gateway)return;
  lastTelemetryMs_=millis();
  if(!radio_.sendCentralTelemetry(gateway->mac,relay_.isOn(),relay_.outputEnabled()))Serial.println("[RADIO] Central telemetry send failed");
}

void CentralApp::handleFrame(const EspNowRxFrame&f){
  if(f.length<sizeof(HCPacketHeader))return;
  const HCPacketHeader*h=(const HCPacketHeader*)f.data;
  if(h->magic!=HC_PACKET_MAGIC||h->version!=HC_PROTOCOL_VERSION||h->length!=f.length||!radio_.verify(f))return;
  if(h->type==HC_PAIR_REQUEST&&f.length==sizeof(HCPairRequestPacket)){
    const auto*p=(const HCPairRequestPacket*)f.data;
    if(p->deviceId==0||p->deviceId>=HC_MAX_ROOMS)return;
    const RegisteredDevice*existing=devices_.byId(p->deviceId);
    if(existing&&memcmp(existing->mac,f.mac,6)==0&&
       (!pairing_||(int32_t)(millis()-pairingUntil_)>=0)){
      if(!radio_.addEncryptedPeer(f.mac)||!radio_.sendPairAccept(f.mac,p->deviceId,config_.revision))
        Serial.println("[RADIO] Could not resend pairing confirmation");
      return;
    }
    if(!pairing_||(int32_t)(millis()-pairingUntil_)>=0)return;
    char name[HC_NAME_LEN+1];memcpy(name,p->deviceName,HC_NAME_LEN);name[HC_NAME_LEN]=0;
    if(!name[0])snprintf(name,sizeof(name),"Room %u",p->deviceId);
    if(!devices_.addPaired(p->deviceId,f.mac,name))return;
    if(!radio_.addEncryptedPeer(f.mac)){devices_.remove(p->deviceId);return;}
    if(!rooms_.find(p->deviceId))rooms_.set(p->deviceId,21.0f,0.0f);
    if(HCRoomConfig*r=rooms_.find(p->deviceId))snprintf(r->name,sizeof(r->name),"%s",name);
    if(const HCRoomConfig*r=rooms_.find(p->deviceId)){configStore_.saveRoom(*r);}
    ++config_.revision;saveConfig();if(!radio_.sendPairAccept(f.mac,p->deviceId,config_.revision))Serial.println("[RADIO] Pairing confirmation send failed");pairing_=false;
    log("Remote sensor paired and stored");if(p->deviceId==1)sendStateToGateway(f.mac);return;
  }
  RegisteredDevice*source=devices_.byMac(f.mac);
  if(!source||!devices_.acceptSequence(source->id,f.mac,h->sequence))return;
  if(h->type==HC_SENSOR&&f.length==sizeof(HCSensorPacket)){
    const auto*p=(const HCSensorPacket*)f.data;if(p->deviceId!=source->id)return;
    devices_.acceptSensor(p->deviceId,f.mac,h->sequence,p->rawTemperatureC,p->humidityPct,p->uptimeSeconds,f.rssi);return;
  }
  if(h->type==HC_NODE_INFO&&f.length==sizeof(HCNodeInfoPacket)){
    const auto*p=(const HCNodeInfoPacket*)f.data;if(p->deviceId!=source->id)return;
    source->freeHeap=p->freeHeap;source->freePsram=p->freePsram;source->psramSize=p->psramSize;source->flashSize=p->flashSize;source->sketchSize=p->sketchSize;
    source->resetReason=p->resetReason;memcpy(source->firmwareVersion,p->firmwareVersion,sizeof(source->firmwareVersion));
    memcpy(source->chipModel,p->chipModel,sizeof(source->chipModel));memcpy(source->boardModel,p->boardModel,sizeof(source->boardModel));memcpy(source->sdkVersion,p->sdkVersion,sizeof(source->sdkVersion));
    source->chipRevision=p->chipRevision;source->cpuFreqMHz=p->cpuFreqMHz;source->cpuCores=p->cpuCores;source->otaSupported=p->otaSupported;
    memcpy(source->wifiSsid,p->wifiSsid,sizeof(source->wifiSsid));memcpy(source->ipAddress,p->ipAddress,sizeof(source->ipAddress));
    source->wifiRssi=p->wifiRssi;source->wifiConnected=p->wifiConnected;source->wifiChannel=p->wifiChannel;
    source->infoReceivedAtMs=millis();source->hasMemoryInfo=true;return;
  }
  if(h->type==HC_PARTITION_INFO&&f.length==sizeof(HCPartitionInfoPacket)){
    const auto*p=(const HCPartitionInfoPacket*)f.data;if(p->deviceId!=source->id||p->count>6)return;
    source->partitionCount=p->count;if(p->count)memcpy(source->partitions,p->partitions,sizeof(HCPartitionWire)*p->count);return;
  }
  if(h->type==HC_TIME_SYNC&&f.length==sizeof(HCTimePacket)){
    const auto*p=(const HCTimePacket*)f.data;if(source->id==1&&p->gatewayDeviceId==1)clock_.acceptNtp(p->time);return;
  }
  if(source->id!=1)return;
  if(h->type==HC_NETWORK_POLICY&&f.length==sizeof(HCNetworkPolicyPacket)){
    const auto*p=(const HCNetworkPolicyPacket*)f.data;
    if(p->targetDeviceId==0){
      CentralConfig previous=config_;
      config_.internetAccessEnabled=p->internetAccessEnabled!=0;
      snprintf(config_.githubUpdateUrl,sizeof(config_.githubUpdateUrl),"%s",p->githubUpdateUrl[0]?p->githubUpdateUrl:HeatingSecrets::GITHUB_UPDATE_URL);
      snprintf(config_.releaseChannel,sizeof(config_.releaseChannel),"%s",p->releaseChannel[0]?p->releaseChannel:HeatingSecrets::RELEASE_CHANNEL);
      ++config_.revision;
      if(!saveConfig()){config_=previous;saveConfig();radio_.sendAck(f.mac,HC_NETWORK_POLICY,3,config_.revision,h->sequence);return;}
      radio_.sendAck(f.mac,HC_NETWORK_POLICY,0,config_.revision,h->sequence);log(config_.internetAccessEnabled?"Direct Internet access enabled":"Direct Internet access disabled");return;
    }
    RegisteredDevice*target=devices_.byId(p->targetDeviceId);
    if(!target||!radio_.sendNetworkPolicy(target->mac,p->targetDeviceId,*p)){radio_.sendAck(f.mac,HC_NETWORK_POLICY,1,config_.revision,h->sequence);return;}
    radio_.sendAck(f.mac,HC_NETWORK_POLICY,0,config_.revision,h->sequence);return;
  }
  if(h->type==HC_OTA_REQUEST&&f.length==sizeof(HCOtaRequestPacket)){
    const auto*p=(const HCOtaRequestPacket*)f.data;
    RegisteredDevice*target=p->targetDeviceId?devices_.byId(p->targetDeviceId):nullptr;
    if(p->targetDeviceId==0){
      if(relay_.isOn()){radio_.sendAck(f.mac,HC_OTA_REQUEST,2,config_.revision,h->sequence);log("Remote OTA rejected while boiler relay is on");return;}
      otaAssetUrl_=p->assetUrl;otaLittleFsUrl_=p->littleFsUrl;otaLatestTag_="remote request";otaAvailable_=true;otaRequested_=true;
      radio_.sendAck(f.mac,HC_OTA_REQUEST,0,config_.revision,h->sequence);log("Remote OTA requested by RoomUnitServer");return;
    }
    if(!target||!target->reading.online||!radio_.sendOtaRequest(target->mac,p->targetDeviceId,p->assetUrl,p->littleFsUrl)){
      radio_.sendAck(f.mac,HC_OTA_REQUEST,1,config_.revision,h->sequence);return;
    }
    radio_.sendAck(f.mac,HC_OTA_REQUEST,0,config_.revision,h->sequence);log("OTA request forwarded to remote board");return;
  }
  if(h->type==HC_PAIR_WINDOW&&f.length==sizeof(HCPairWindowPacket)){
    const auto*p=(const HCPairWindowPacket*)f.data;
    if(p->gatewayDeviceId!=1||p->seconds==0||p->seconds>60){radio_.sendAck(f.mac,HC_PAIR_WINDOW,1,config_.revision,h->sequence);return;}
    pairing_=true;pairingUntil_=millis()+(uint32_t)p->seconds*1000UL;
    radio_.sendAck(f.mac,HC_PAIR_WINDOW,0,config_.revision,h->sequence);log("Pairing window opened by RoomUnitServer");return;
  }
  if(h->type==HC_STATE_REQUEST&&f.length==sizeof(HCStateRequestPacket)){
    const auto*p=(const HCStateRequestPacket*)f.data;
    if(p->gatewayDeviceId!=1){radio_.sendAck(f.mac,HC_STATE_REQUEST,1,config_.revision,h->sequence);return;}
    radio_.sendAck(f.mac,HC_STATE_REQUEST,0,config_.revision,h->sequence);sendStateToGateway(f.mac);return;
  }
  if(h->type==HC_ROOM_SETTINGS&&f.length==sizeof(HCRoomSettingsPacket)){
    const auto*p=(const HCRoomSettingsPacket*)f.data;const auto &v=p->settings;
    HCRoomConfig*old=rooms_.find(v.deviceId);
    if(p->gatewayDeviceId!=1||!old||!isfinite(v.targetC)||!isfinite(v.temperatureOffsetC)||v.targetC<5||v.targetC>35||v.temperatureOffsetC< -5||v.temperatureOffsetC>5){radio_.sendAck(f.mac,HC_ROOM_SETTINGS,1,config_.revision,h->sequence);return;}
    HCRoomConfig previous=*old;
    if(!rooms_.set(v.deviceId,v.targetC,v.temperatureOffsetC)){radio_.sendAck(f.mac,HC_ROOM_SETTINGS,1,config_.revision,h->sequence);return;}
    if(v.roomName[0]){char name[HC_NAME_LEN+1];memcpy(name,v.roomName,HC_NAME_LEN);name[HC_NAME_LEN]=0;if(HCRoomConfig*r=rooms_.find(v.deviceId))snprintf(r->name,sizeof(r->name),"%s",name);}
    const HCRoomConfig*changed=rooms_.find(v.deviceId);const uint32_t oldRev=config_.revision;++config_.revision;
    if(!changed||!configStore_.saveRoom(*changed)||!saveConfig()){
      rooms_.set(previous.deviceId,previous.targetC,previous.temperatureOffsetC);if(HCRoomConfig*r=rooms_.find(previous.deviceId))*r=previous;
      config_.revision=oldRev;configStore_.saveRoom(previous);saveConfig();radio_.sendAck(f.mac,HC_ROOM_SETTINGS,3,config_.revision,h->sequence);return;
    }
    radio_.sendAck(f.mac,HC_ROOM_SETTINGS,0,config_.revision,h->sequence);log("Gateway updated room target/offset/name");sendStateToGateway(f.mac);return;
  }
  if(h->type==HC_THERMOSTAT_SETTINGS&&f.length==sizeof(HCThermostatSettingsPacket)){
    const auto*p=(const HCThermostatSettingsPacket*)f.data;const auto&v=p->settings;
    if(p->gatewayDeviceId!=1||v.selectedRoomId>=HC_MAX_ROOMS||!rooms_.find(v.selectedRoomId)||v.heatingMode>2||!isfinite(v.startDifferentialC)||!isfinite(v.stopDifferentialC)||v.startDifferentialC<.5f||v.startDifferentialC>5||v.stopDifferentialC<.5f||v.stopDifferentialC>5){radio_.sendAck(f.mac,HC_THERMOSTAT_SETTINGS,1,config_.revision,h->sequence);return;}
    CentralConfig previous=config_;config_.selectedRoomId=v.selectedRoomId;config_.heatingMode=v.heatingMode;
    config_.openWindowDetection=v.openWindowDetection!=0;
    config_.startDifferentialC=v.startDifferentialC;config_.stopDifferentialC=v.stopDifferentialC;++config_.revision;
    heatingMode_.setMode((HeatingModeManager::Mode)config_.heatingMode);heatingMode_.setSeasonalHeatingEnabled(config_.seasonalHeatingEnabled);
    if(!saveConfig()){config_=previous;heatingMode_.setMode((HeatingModeManager::Mode)config_.heatingMode);heatingMode_.setSeasonalHeatingEnabled(config_.seasonalHeatingEnabled);saveConfig();radio_.sendAck(f.mac,HC_THERMOSTAT_SETTINGS,3,config_.revision,h->sequence);return;}
    radio_.sendAck(f.mac,HC_THERMOSTAT_SETTINGS,0,config_.revision,h->sequence);log("Gateway updated thermostat settings");sendStateToGateway(f.mac);return;
  }
  if(h->type==HC_SCHEDULE_SETTINGS&&f.length==sizeof(HCScheduleSettingsPacket)){
    const auto*p=(const HCScheduleSettingsPacket*)f.data;
    if(p->gatewayDeviceId!=1||p->roomId>=HC_MAX_ROOMS||!rooms_.find(p->roomId)){radio_.sendAck(f.mac,HC_SCHEDULE_SETTINGS,1,config_.revision,h->sequence);return;}
    HCRoomScheduleConfig value{};value.enabled=p->enabled!=0;value.nightStartMinute=p->nightStartMinute;value.dayStartMinute=p->dayStartMinute;value.nightTargetC=p->nightTargetC;value.dayTargetC=p->dayTargetC;
    DailyRoomSchedule previous=schedules_.get(p->roomId);const uint32_t oldRev=config_.revision;
    if(!schedules_.set(p->roomId,value)){radio_.sendAck(f.mac,HC_SCHEDULE_SETTINGS,1,config_.revision,h->sequence);return;}
    ++config_.revision;
    if(!configStore_.saveSchedule(p->roomId,value)||!saveConfig()){schedules_.set(p->roomId,previous);config_.revision=oldRev;configStore_.saveSchedule(p->roomId,previous);saveConfig();radio_.sendAck(f.mac,HC_SCHEDULE_SETTINGS,3,config_.revision,h->sequence);return;}
    radio_.sendAck(f.mac,HC_SCHEDULE_SETTINGS,0,config_.revision,h->sequence);log("Gateway updated room schedule");sendStateToGateway(f.mac);return;
  }
}

void CentralApp::startPairing(){pairing_=true;pairingUntil_=millis()+HC_PAIR_WINDOW_MS;log("Pairing window opened for 60 seconds");}
void CentralApp::saveRoom(uint8_t id){const HCRoomConfig*r=rooms_.find(id);if(r){configStore_.saveRoom(*r);++config_.revision;saveConfig();}}
bool CentralApp::saveConfig(){bool ok=configStore_.saveConfig(config_);if(ok)configValid_=true;return ok;}
bool CentralApp::checkGithubUpdate(){
  if(!config_.internetAccessEnabled)return false;
  if(WiFi.status()!=WL_CONNECTED)return false;
  WiFiClientSecure secure;
  secure.useBuiltinCACertBundle();
  HTTPClient http;
  http.setTimeout(15000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  String repository=config_.githubUpdateUrl;repository.trim();
  int githubPrefix=repository.indexOf("github.com/");
  if(githubPrefix>=0)repository=repository.substring(githubPrefix+11);
  else if(repository.startsWith("https://")){repository.remove(0,8);int slash=repository.indexOf('/');repository=slash>=0?repository.substring(slash+1):String();}
  if(repository.endsWith(".git"))repository.remove(repository.length()-4);
  while(repository.endsWith("/"))repository.remove(repository.length()-1);
  if(repository.indexOf('/')<1)return false;
  String api="https://api.github.com/repos/"+repository+"/tags?per_page=100";
  if(!http.begin(secure,api))return false;
  http.addHeader("Accept","application/vnd.github+json");
  http.addHeader("User-Agent","ThermalAnarchy-Central");
  int code=http.GET();
  if(code!=200){http.end();return false;}
  String body=http.getString();
  http.end();
  String bestTag;
  int pos=0;
  while(pos<(int)body.length()){
    int tagPos=body.indexOf("\"name\":\"",pos);
    if(tagPos<0)break;
    int tagStart=tagPos+8,tagEnd=body.indexOf('"',tagStart);
    if(tagEnd<0)break;
    String tag=body.substring(tagStart,tagEnd);
    bool devChannel=strcmp(config_.releaseChannel,"dev")==0;
    bool channelOk=devChannel?tag.startsWith("dev-v"):tag.startsWith("v")&&!tag.startsWith("dev-v");
    if(channelOk&&(!bestTag.length()||tag>bestTag))bestTag=tag;
    pos=tagEnd+1;
  }
  if(!bestTag.length()||bestTag==String("dev-v")+HC_FIRMWARE_VERSION||bestTag==String("v")+HC_FIRMWARE_VERSION)return false;
  if(!http.begin(secure,String("https://api.github.com/repos/")+repository+"/releases/tags/"+bestTag))return false;
  http.addHeader("Accept","application/vnd.github+json");http.addHeader("User-Agent","ThermalAnarchy-Central");
  code=http.GET();if(code!=200){http.end();return false;}
  body=http.getString();http.end();
  String profilePrefix="\"name\":\"Central-";
  pos=body.indexOf(profilePrefix);String bestAssetUrl;
  while(pos>=0){
    int nameEnd=body.indexOf('"',pos+8);String assetName=body.substring(pos+8,nameEnd);
    if(assetName.endsWith(".bin")&&!assetName.endsWith(".bootloader.bin")&&!assetName.endsWith(".partitions.bin")&&!assetName.endsWith(".boot-app0.bin")&&!assetName.endsWith(".littlefs.bin")){
      int urlPos=body.lastIndexOf("\"url\":\"",pos);if(urlPos>=0){bestAssetUrl=body.substring(urlPos+7,body.indexOf('"',urlPos+7));break;}
    }
    pos=body.indexOf(profilePrefix,nameEnd);
  }
  otaLatestTag_=bestTag;otaAssetUrl_=bestAssetUrl;
  otaAvailable_=otaAssetUrl_.length()>0&&bestTag!=String("dev-v")+HC_FIRMWARE_VERSION&&bestTag!=String("v")+HC_FIRMWARE_VERSION;
  return otaAvailable_;
}
bool CentralApp::downloadGithubUpdate(){
  if(!otaAvailable_||otaAssetUrl_.length()==0||relay_.isOn())return false;
  otaDownloading_=true;
  WiFiClientSecure secure;
  secure.useBuiltinCACertBundle();
  HTTPClient http;
  http.setTimeout(30000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if(!http.begin(secure,otaAssetUrl_)){otaDownloading_=false;return false;}
  http.addHeader("Accept","application/octet-stream");
  http.addHeader("X-GitHub-Api-Version","2022-11-28");
  http.addHeader("User-Agent","ThermalAnarchy-Central");
  int code=http.GET();
  if(code!=200){http.end();otaDownloading_=false;return false;}
  int total=http.getSize();
  if(total<=0||total>1572864){http.end();otaDownloading_=false;return false;}
  if(!Update.begin(total,U_FLASH)){http.end();otaDownloading_=false;return false;}
  WiFiClient*stream=http.getStreamPtr();
  uint8_t buffer[1024];
  int remaining=total;
  relay_.setDemand(false,true);
  while(remaining>0){
    int got=stream->readBytes(buffer,(remaining<1024)?remaining:1024);
    if(got<=0)break;
    if(Update.write(buffer,(size_t)got)!=(size_t)got){Update.abort();otaDownloading_=false;http.end();return false;}
    remaining-=got;
  }
  http.end();
  if(remaining!=0||!Update.end(true)){Update.abort();otaDownloading_=false;return false;}
  if(otaLittleFsUrl_.length()){
    WiFiClientSecure fsSecure;fsSecure.useBuiltinCACertBundle();HTTPClient fsHttp;fsHttp.setTimeout(30000);fsHttp.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    if(!fsHttp.begin(fsSecure,otaLittleFsUrl_)){otaDownloading_=false;return false;}
    fsHttp.addHeader("Accept","application/octet-stream");fsHttp.addHeader("X-GitHub-Api-Version","2022-11-28");fsHttp.addHeader("User-Agent","ThermalAnarchy-Central");
    int fsCode=fsHttp.GET(),fsTotal=fsHttp.getSize();
    if(fsCode!=200||fsTotal<=0||fsTotal>983040){fsHttp.end();otaDownloading_=false;return false;}
    LittleFS.end();if(!Update.begin(fsTotal,U_SPIFFS)){fsHttp.end();otaDownloading_=false;return false;}
    WiFiClient*fsStream=fsHttp.getStreamPtr();int fsRemaining=fsTotal;
    while(fsRemaining>0){int got=fsStream->readBytes(buffer,(fsRemaining<1024)?fsRemaining:1024);if(got<=0)break;if(Update.write(buffer,got)!=(size_t)got){Update.abort();fsHttp.end();otaDownloading_=false;return false;}fsRemaining-=got;}
    fsHttp.end();if(fsRemaining!=0||!Update.end(true)){Update.abort();otaDownloading_=false;return false;}
  }
  otaDownloading_=false;
  otaRestartRequested_=true;
  otaRestartAtMs_=millis()+3000;
  relay_.setDemand(false,true);
  log("GitHub OTA image accepted; reboot scheduled");
  return true;
}
void CentralApp::tickOta(){
  uint32_t now=millis();
  if(otaRestartRequested_&&(int32_t)(now-otaRestartAtMs_)>=0){relay_.setDemand(false,true);ESP.restart();return;}
  if(otaRequested_){
    if(otaDownloading_)return;
    if(WiFi.status()!=WL_CONNECTED||relay_.isOn())return;
    otaRequested_=false;
    if(!downloadGithubUpdate())log("Remote OTA download failed; current firmware retained");
    return;
  }
  if((int32_t)(now-otaCheckAtMs_)<0)return;
  otaCheckAtMs_=now+3600000UL;
  if(checkGithubUpdate())downloadGithubUpdate();
}
void CentralApp::beginWeb(){
#if defined(HC_PROFILE_CENTRAL)
  if(!HC_WEB_USER[0]||strlen(HC_WEB_PASSWORD)<12)return;
  auto authenticated=[this](){if(web_.authenticate(HC_WEB_USER,HC_WEB_PASSWORD))return true;web_.requestAuthentication();return false;};
  web_.on("/",HTTP_GET,[this,authenticated](){
    if(!authenticated())return;
    String html="<html><head><meta name='viewport' content='width=device-width,initial-scale=1'><title>CentralUnit</title><style>body{font:16px system-ui;background:#0b1220;color:#e5edf8;max-width:720px;margin:40px auto;padding:0 18px}section{background:#142033;border:1px solid #30425b;border-radius:12px;padding:18px}dt{color:#93a4ba}dd{margin:2px 0 12px;font-weight:600}.badge{color:#6ee7b7}a{color:#7dd3fc}</style></head><body><h1>CentralUnit</h1><section><dl>";
    html+="<dt>Firmware</dt><dd>"+String(HC_FIRMWARE_VERSION)+"</dd><dt>Wi-Fi</dt><dd>"+(WiFi.status()==WL_CONNECTED?String(WiFi.SSID())+" · "+WiFi.localIP().toString():"Disconnected")+"</dd><dt>Direct Internet policy</dt><dd>"+String(config_.internetAccessEnabled?"Allowed":"Disabled")+"</dd><dt>Relay</dt><dd class='badge'>"+String(relay_.isOn()?"ON":"OFF")+"</dd><dt>Local temperature</dt><dd>"+(local_.valid?String(local_.temperatureC,1)+" &deg;C":"Unavailable")+"</dd><dt>Humidity</dt><dd>"+(local_.valid?String(local_.humidityPct,0)+"%":"Unavailable")+"</dd><dt>Uptime</dt><dd>"+String(millis()/1000UL)+" s</dd></dl></section><p>API: <a href='/api/status'>/api/status</a></p></body></html>";
    web_.send(200,"text/html; charset=utf-8",html);
  });
  web_.on("/api/status",HTTP_GET,[this,authenticated](){if(!authenticated())return;String json="{\"device\":\"CentralUnit\",\"firmwareVersion\":\""+String(HC_FIRMWARE_VERSION)+"\",\"relayOn\":"+String(relay_.isOn()?"true":"false")+",\"temperature\":"+(local_.valid?String(local_.temperatureC,1):String("null"))+",\"humidity\":"+(local_.valid?String(local_.humidityPct,0):String("null"))+",\"wifiConnected\":"+String(WiFi.status()==WL_CONNECTED?"true":"false")+",\"ssid\":\""+WiFi.SSID()+"\",\"ip\":\""+WiFi.localIP().toString()+"\",\"rssi\":"+String(WiFi.RSSI())+",\"internetAccessEnabled\":"+String(config_.internetAccessEnabled?"true":"false")+",\"uptime\":"+String(millis()/1000UL)+"}";web_.send(200,"application/json; charset=utf-8",json);});
  web_.begin();webReady_=true;Serial.println("[WEB] CentralUnit status page started");
#endif
}
void CentralApp::cycleRoom(int direction){
  uint8_t ids[HC_MAX_ROOMS];uint8_t n=0;ids[n++]=0;for(uint8_t i=0;i<devices_.count();++i){const RegisteredDevice*d=devices_.byIndex(i);if(d&&rooms_.find(d->id))ids[n++]=d->id;}
  uint8_t pos=0;for(uint8_t i=0;i<n;++i)if(ids[i]==menu_.selectedDeviceId())pos=i;
  pos=(uint8_t)((pos+n+(direction>0?1:n-1))%n);menu_.setSelectedDeviceId(ids[pos]);
}
void CentralApp::handleButton(ButtonManager::Button b){
  switch(menu_.page()){
    case MenuController::HOME:
      if(b==ButtonManager::LEFT)cycleRoom(-1);else if(b==ButtonManager::RIGHT)cycleRoom(1);
      else if(b==ButtonManager::OK)menu_.details();else if(b==ButtonManager::UP)menu_.settings();
      break;
    case MenuController::DEVICE_DETAILS:
      if(b==ButtonManager::OK)menu_.editor();else if(b==ButtonManager::LEFT)cycleRoom(-1);else if(b==ButtonManager::RIGHT)cycleRoom(1);else if(b==ButtonManager::BACK)menu_.home();
      break;
    case MenuController::ROOM_EDITOR:{
      const uint8_t id=menu_.selectedDeviceId();const HCRoomConfig*r=rooms_.find(id);if(!r)break;
      float target=r->targetC,offset=r->temperatureOffsetC;
      if(b==ButtonManager::UP)menu_.setEditItem(MenuController::EDIT_TARGET);
      else if(b==ButtonManager::DOWN)menu_.setEditItem(MenuController::EDIT_OFFSET);
      else if(b==ButtonManager::LEFT||b==ButtonManager::RIGHT){const float step=menu_.editItem()==MenuController::EDIT_TARGET?0.5f:0.1f;const float dir=b==ButtonManager::RIGHT?1.0f:-1.0f;if(menu_.editItem()==MenuController::EDIT_TARGET)target+=dir*step;else offset+=dir*step;if(rooms_.set(id,target,offset))saveRoom(id);}
      else if(b==ButtonManager::BACK){menu_.details();}
      break;}
    case MenuController::SETTINGS:{
      auto item=menu_.settingItem();
      if(b==ButtonManager::UP)menu_.setSettingItem((MenuController::SettingItem)((item+MenuController::SET_COUNT-1)%MenuController::SET_COUNT));
      else if(b==ButtonManager::DOWN)menu_.setSettingItem((MenuController::SettingItem)((item+1)%MenuController::SET_COUNT));
      else if(b==ButtonManager::BACK||(item==MenuController::SET_EXIT&&b==ButtonManager::OK))menu_.home();
      else if(item==MenuController::SET_MODE&&(b==ButtonManager::LEFT||b==ButtonManager::RIGHT||b==ButtonManager::OK)){uint8_t m=(config_.heatingMode+(b==ButtonManager::LEFT?2:1))%3;config_.heatingMode=m;heatingMode_.setMode((HeatingModeManager::Mode)m);saveConfig();}
      else if(item==MenuController::SET_CONTROL_ROOM&&b==ButtonManager::OK){config_.selectedRoomId=menu_.selectedDeviceId();saveConfig();log("Controlling room changed");}
      else if((item==MenuController::SET_START_DIFF||item==MenuController::SET_STOP_DIFF)&&(b==ButtonManager::LEFT||b==ButtonManager::RIGHT)){float&v=item==MenuController::SET_START_DIFF?config_.startDifferentialC:config_.stopDifferentialC;v=constrain(v+(b==ButtonManager::RIGHT?0.5f:-0.5f),0.5f,5.0f);saveConfig();}
      else if(item==MenuController::SET_OPEN_WINDOW&&(b==ButtonManager::LEFT||b==ButtonManager::RIGHT||b==ButtonManager::OK)){config_.openWindowDetection=!config_.openWindowDetection;saveConfig();if(!config_.openWindowDetection)windowDetector_.reset();}
      else if(item==MenuController::SET_PAIR&&b==ButtonManager::OK)startPairing();
      else if(item==MenuController::SET_LOGS&&b==ButtonManager::OK)menu_.logs();
      break;}
    case MenuController::LOG_VIEW:
      if(b==ButtonManager::BACK)menu_.settings();else if(b==ButtonManager::DOWN){uint8_t n=menu_.logIndex()+1;if(n>9)n=9;menu_.setLogIndex(n);}else if(b==ButtonManager::UP)menu_.setLogIndex(menu_.logIndex()?menu_.logIndex()-1:0);
      break;
  }
}
void CentralApp::draw(){
  if(!bootReady_)return;
  switch(menu_.page()){
    case MenuController::HOME:{uint8_t selected=menu_.selectedDeviceId();float raw=NAN,hum=NAN;bool online=false;uint8_t old=controlRoomId_;controlRoomId_=selected;selectedReading(raw,hum,online);controlRoomId_=old;float corrected=rooms_.correctedTemperature(selected,raw);const HCRoomConfig*r=rooms_.find(selected);const float shownTarget=(selected==controlRoomId_)?activeTarget_:(r?r->targetC:21.0f);ui_.drawHome(rooms_,devices_,selected,local_,corrected,shownTarget,fallbackActive_,relay_,heatingMode_.mode(),clock_,heatingMode_.seasonalHeatingEnabled(),windowDetector_.active());break;}
    case MenuController::DEVICE_DETAILS:ui_.drawDetails(rooms_,devices_,menu_.selectedDeviceId());break;
    case MenuController::ROOM_EDITOR:ui_.drawEditor(rooms_,menu_.selectedDeviceId(),menu_.editItem());break;
    case MenuController::SETTINGS:ui_.drawSettings(config_,menu_.settingItem(),pairing_);break;
    case MenuController::LOG_VIEW:ui_.drawLogs(logs_,menu_.logIndex());break;
  }
}
