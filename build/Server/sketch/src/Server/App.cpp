#line 1 "D:\\repos\\HeaterControl\\firmware\\HeatingControl\\src\\Server\\App.cpp"
#include "App.h"
#include <WiFi.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "RoomBoardConfig.h"
#include <HeatingSecrets.h>
#include <HeatingCore.h>
#include "../FirmwareVersion.h"
#include <esp_chip_info.h>
#include <esp_flash.h>
#include <esp_partition.h>
#include <esp_system.h>

bool RoomUnitServerApp::parseMac(const char*t,uint8_t out[6]){if(!t||strlen(t)!=17)return false;unsigned v[6];if(sscanf(t,"%2x:%2x:%2x:%2x:%2x:%2x",&v[0],&v[1],&v[2],&v[3],&v[4],&v[5])!=6)return false;for(int i=0;i<6;++i)out[i]=(uint8_t)v[i];uint8_t z[6]={0},b[6]={255,255,255,255,255,255};return memcmp(out,z,6)&&memcmp(out,b,6);}
static String macString(const uint8_t mac[6]){char out[18];snprintf(out,sizeof(out),"%02X:%02X:%02X:%02X:%02X:%02X",mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);return String(out);}
String RoomUnitServerApp::jsonEscape(const String&s){String o;o.reserve(s.length()+8);for(size_t i=0;i<s.length();++i){char c=s[i];if(c=='"'||c=='\\'){o+='\\';o+=c;}else if(c=='\n')o+="\\n";else if(c=='\r')o+="\\r";else if((uint8_t)c>=0x20)o+=c;}return o;}
static const char* resetReasonName(esp_reset_reason_t r){switch(r){case ESP_RST_POWERON:return "POWERON";case ESP_RST_EXT:return "EXT_RESET";case ESP_RST_SW:return "SOFTWARE";case ESP_RST_PANIC:return "PANIC";case ESP_RST_INT_WDT:return "INT_WDT";case ESP_RST_TASK_WDT:return "TASK_WDT";case ESP_RST_WDT:return "OTHER_WDT";case ESP_RST_BROWNOUT:return "BROWNOUT";case ESP_RST_DEEPSLEEP:return "DEEP_SLEEP";default:return "UNKNOWN";}}
void RoomUnitServerApp::begin(){
 Serial.begin(115200);delay(120);Serial.println("\nRoomUnitServer / protocol v4");
 if(!store_.begin())Serial.println("[NVS] Failed to open room server preferences");
 networkConfig_=store_.loadNetwork(HC_WIFI_SSID,HC_WIFI_PASSWORD,HC_AP_SSID,HC_AP_PASSWORD);
 sensor_.begin(HC_DHT_PIN);display_.begin();wifiReady_=wifi_.begin(networkConfig_,HC_ESPNOW_CHANNEL);
 uint8_t mac[6]={0};bool macOK=parseMac(HC_CENTRAL_MAC,mac);
 if(!macOK){lastMessage_="Set CENTRAL_MAC in HeatingSecrets.h";Serial.println("[ERROR] Invalid HC_CENTRAL_MAC");}
 if(wifiReady_&&macOK){sequenceStart_=store_.reserveSequenceStart();radioReady_=radio_.begin(mac,HC_ESPNOW_CHANNEL,HC_INSTALLATION_PSK,sequenceStart_,store_);}
 if(radioReady_)lastMessage_=radio_.paired()?"Paired; synchronizing CentralUnit":"Waiting for CentralUnit pairing";
 else if(!macOK)lastMessage_="Set CENTRAL_MAC in HeatingSecrets.h";
 else if(!wifiReady_)lastMessage_="Wi-Fi unavailable; check router/AP credentials";
 else lastMessage_="Radio unavailable; check PSK and channel";
 timeSync_.begin(wifi_.isStaConnected());web_.begin(*this);
 Serial.printf("[MAC] RoomUnitServer STA MAC: %s\n",WiFi.macAddress().c_str());
 Serial.printf("[WEB] %s at %s\n",wifi_.isApMode()?"Fallback AP":"STA",wifi_.activeIp().c_str());
 if(radio_.paired())radio_.requestState();
}
void RoomUnitServerApp::loop(){
 wifi_.tick();web_.handleClient();if(radioReady_)radio_.poll();
 if(sensor_.update(reading_)&&reading_.valid&&radioReady_&&radio_.paired()&&!radio_.sendSensor(reading_.temperatureC,reading_.humidityPct,millis()/1000UL))Serial.println("[RADIO] Sensor send could not be queued");
 uint32_t now=millis();if(radioReady_&&!radio_.paired()&&!radio_.recentlySent(150)&&(uint32_t)(now-lastPairMs_)>=HC_PAIR_RETRY_MS){lastPairMs_=now;radio_.sendPairRequest();}
 if(radioReady_&&radio_.paired()&&!radio_.commandPending()&&!radio_.recentlySent(150)&&(uint32_t)(now-lastStateMs_)>=HC_STATE_REFRESH_MS){lastStateMs_=now;if(!radio_.requestState())Serial.println("[RADIO] State request could not be queued");}
 timeSync_.setStaConnected(wifi_.isStaConnected());if(!radio_.recentlySent(150))timeSync_.tick(radio_);
 if((uint32_t)(now-lastDisplayMs_)>=1000){lastDisplayMs_=now;const char*link=!radioReady_?"RADIO ERR":(radio_.connected()?"LINK OK":(radio_.paired()?"LINK LOST":"PAIR"));String net=wifi_.isStaConnected()?String("STA ")+wifi_.staIp():(wifi_.isApMode()?String("AP ")+wifi_.apIp():String("OFFLINE"));display_.update(HC_DEVICE_NAME,HC_DEVICE_ID,reading_.valid?reading_.temperatureC:NAN,reading_.valid?reading_.humidityPct:NAN,link,net.c_str());}
 if(restartRequested_&&(int32_t)(now-restartAtMs_)>=0)ESP.restart();delay(2);
}
HCThermostatSettings RoomUnitServerApp::thermostatSettings(){HCThermostatSettings s{};store_.loadThermostat(s);return s;}
String RoomUnitServerApp::statusJson(){HCThermostatSettings c=thermostatSettings();String j="{";
 j+="\"device\":\"RoomUnitServer\",\"id\":1,";
 j+="\"temperature\":"+(reading_.valid?String(reading_.temperatureC,1):String("null"))+",\"humidity\":"+(reading_.valid?String(reading_.humidityPct,0):String("null"))+",";
 j+="\"paired\":"+String(radio_.paired()?"true":"false")+",\"radio\":"+String(radioReady_?"true":"false")+",\"centralConnected\":"+String(radio_.connected()?"true":"false")+",\"lastCentralRx\":"+(radio_.hasReceived()?String(radio_.lastRxAgeSeconds()):String("null"))+",";
 j+="\"wifi\":\""+String(wifi_.isStaConnected()?"STA":(wifi_.isApMode()?"AP":"OFFLINE"))+"\",\"staConnected\":"+String(wifi_.isStaConnected()?"true":"false")+",\"apActive\":"+String(wifi_.isApMode()?"true":"false")+",\"wifiConnecting\":"+String(wifi_.isConnecting()?"true":"false")+",\"ip\":\""+wifi_.staIp()+"\",\"apIp\":\""+wifi_.apIp()+"\",\"ssid\":\""+jsonEscape(wifi_.ssid())+"\",\"rssi\":"+String(wifi_.rssi())+",";
 j+="\"channel\":"+String(wifi_.channel())+",\"ntp\":"+String(timeSync_.valid()?"true":"false")+",\"ntpEpoch\":"+String(timeSync_.epoch())+",";
 bool fresh=radio_.connected()&&radio_.telemetryFresh();const auto&telemetry=radio_.telemetry();
 j+="\"relayOn\":"+(fresh?String(telemetry.relayOn?"true":"false"):String("null"))+",\"relayOutputEnabled\":"+(fresh?String(telemetry.relayOutputEnabled?"true":"false"):String("null"))+",";
 j+="\"centralUptime\":"+(fresh?String(telemetry.uptimeSeconds):String("null"))+",\"centralFreeHeap\":"+(fresh?String(telemetry.freeHeap):String("null"))+",\"centralFreePsram\":"+(fresh?String(telemetry.freePsram):String("null"))+",\"gatewayFreePsram\":"+String(ESP.getFreePsram())+",\"centralMac\":\""+macString(radio_.centralMac())+"\",\"gatewayMac\":\""+WiFi.macAddress()+"\",";
 j+="\"displayEnabled\":"+String(HC_DISPLAY_ENABLED?"true":"false")+",\"pending\":"+String(radio_.commandPending()?"true":"false")+",\"commandDone\":"+String(radio_.commandDone()?"true":"false")+",\"commandOk\":"+String(radio_.commandOk()?"true":"false")+",";
 j+="\"revision\":"+String(radio_.configRevision())+",\"freeHeap\":"+String(ESP.getFreeHeap())+",\"uptime\":"+String(millis()/1000UL);
 j+=",\"firmwareVersion\":\""+String(HC_FIRMWARE_VERSION)+"\",\"chipModel\":\"ESP32\",\"chipRevision\":\""+String(ESP.getChipRevision())+"\",\"cpuFreqMHz\":"+String(ESP.getCpuFreqMHz())+",\"flashSize\":"+String(ESP.getFlashChipSize())+",\"sketchSize\":"+String(ESP.getSketchSize())+",\"freeSketchSpace\":"+String(ESP.getFreeSketchSpace())+",\"flashSpeedMHz\":"+String(ESP.getFlashChipSpeed()/1000000UL);
 j+=",\"sdkVersion\":\""+jsonEscape(String(ESP.getSdkVersion()))+"\",\"psramSize\":"+String(ESP.getPsramSize())+",\"freePsramBytes\":"+String(ESP.getFreePsram())+",\"resetReason\":\""+String(resetReasonName(esp_reset_reason()))+"\"";
 j+=",\"partitions\":[";
 esp_partition_iterator_t it=esp_partition_find(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_ANY,nullptr);bool firstPartition=true;
 while(it){const esp_partition_t*p=esp_partition_get(it);if(p){if(!firstPartition)j+=',';firstPartition=false;j+="{\"name\":\""+jsonEscape(String(p->label))+"\",\"type\":\"app\",\"offset\":"+String((uint32_t)p->address)+",\"size\":"+String((uint32_t)p->size)+"}";}it=esp_partition_next(it);}esp_partition_iterator_release(it);
 it=esp_partition_find(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_ANY,nullptr);
 while(it){const esp_partition_t*p=esp_partition_get(it);if(p){if(!firstPartition)j+=',';firstPartition=false;j+="{\"name\":\""+jsonEscape(String(p->label))+"\",\"type\":\"data\",\"offset\":"+String((uint32_t)p->address)+",\"size\":"+String((uint32_t)p->size)+"}";}it=esp_partition_next(it);}esp_partition_iterator_release(it);
 j+="],\"message\":\""+jsonEscape(radioReady_?radio_.message():lastMessage_)+"\"}";return j;
}
String RoomUnitServerApp::configJson(){HCThermostatSettings c=thermostatSettings();String j="{";j+="\"synced\":"+String(store_.hasThermostat()&&radio_.hasCentralState()?"true":"false")+",\"selectedRoomId\":"+String(c.selectedRoomId)+",\"mode\":"+String(c.heatingMode)+",\"startDiff\":"+String(c.startDifferentialC,1)+",\"stopDiff\":"+String(c.stopDifferentialC,1)+",\"openWindow\":"+String(c.openWindowDetection?"true":"false")+",\"seasonalAllowed\":"+String(c.seasonalHeatingEnabled?"true":"false")+",\"revision\":"+String(c.revision)+"}";return j;}
String RoomUnitServerApp::roomsJson(){String j="[";bool first=true;for(uint8_t id=0;id<HC_MAX_ROOMS;++id){HCRoomSnapshot s{};if(!store_.loadRoom(id,s))continue;s.online=s.online&&radio_.roomSnapshotFresh(id);if(!first)j+=',';first=false;const HCGatewayRoomInfo&i=radio_.roomInfo(id);bool infoFresh=radio_.connected()&&i.available&&(uint32_t)(millis()-i.receivedAtMs)<30000UL;j+="{\"id\":"+String(id)+",\"name\":\""+jsonEscape(String(s.room.name))+"\",\"target\":"+String(s.room.targetC,1)+",\"offset\":"+String(s.room.temperatureOffsetC,1)+",\"rawTemperature\":"+(isfinite(s.rawTemperatureC)?String(s.rawTemperatureC,1):String("null"))+",\"humidity\":"+(isfinite(s.humidityPct)?String(s.humidityPct,0):String("null"))+",\"online\":"+String(s.online?"true":"false")+",\"rssi\":"+String(s.rssi)+",\"mac\":"+(infoFresh?String("\"")+macString(i.mac)+"\"":String("null"))+",\"nodeUptime\":"+(infoFresh&&i.hasReading?String(i.uptimeSeconds):String("null"))+",\"lastSeen\":"+(infoFresh&&i.hasReading?String(i.lastSeenSeconds+(uint32_t)(millis()-i.receivedAtMs)/1000UL):String("null"))+",\"freeHeap\":"+(infoFresh&&i.hasMemoryInfo?String(i.freeHeap):String("null"))+",\"freePsram\":"+(infoFresh&&i.hasMemoryInfo?String(i.freePsram):String("null"))+",\"scheduleEnabled\":"+String(s.schedule.enabled?"true":"false")+",\"nightStart\":"+String(s.schedule.nightStartMinute)+",\"dayStart\":"+String(s.schedule.dayStartMinute)+",\"nightTarget\":"+String(s.schedule.nightTargetC,1)+",\"dayTarget\":"+String(s.schedule.dayTargetC,1)+"}";}j+=']';return j;}
String RoomUnitServerApp::networkJson(){return String("{\"ssid\":\"")+jsonEscape(String(networkConfig_.ssid))+"\",\"apSsid\":\""+jsonEscape(String(networkConfig_.apSsid))+"\",\"minSecurity\":"+String(networkConfig_.minSecurity)+",\"channel\":"+String(wifi_.channel())+",\"internetAccessEnabled\":"+String(networkConfig_.internetAccessEnabled?"true":"false")+",\"updateSource\":\""+String(networkConfig_.updateSource?"server_relay":"github_direct")+"\",\"githubUpdateUrl\":\""+jsonEscape(String(networkConfig_.githubUpdateUrl))+"\",\"apPasswordSet\":"+(strlen(networkConfig_.apPassword)>=8?"true":"false")+"}";}
String RoomUnitServerApp::commandJson(){return String("{\"pending\":")+(radio_.commandPending()?"true":"false")+",\"done\":"+(radio_.commandDone()?"true":"false")+",\"ok\":"+(radio_.commandOk()?"true":"false")+",\"type\":"+String(radio_.commandType())+",\"sequence\":"+String(radio_.commandSequence())+",\"revision\":"+String(radio_.configRevision())+",\"message\":\""+jsonEscape(radio_.message())+"\"}";}
bool RoomUnitServerApp::submitRoom(uint8_t id,float t,float o,const String&n){if(!radio_.connected()||!radio_.hasCentralState()||!store_.hasThermostat()||id>=HC_MAX_ROOMS||!isfinite(t)||t<5||t>35||!isfinite(o)||o< -5||o>5||!n.length()||n.length()>=HC_NAME_LEN)return false;return radio_.updateRoom(id,t,o,n.c_str());}
bool RoomUnitServerApp::submitThermostat(uint8_t id,uint8_t mode,float a,float b,bool w,bool seasonal){if(!radio_.connected()||!radio_.hasCentralState()||!store_.hasThermostat()||id>=HC_MAX_ROOMS||mode>2||!isfinite(a)||!isfinite(b)||a<.5f||a>5||b<.5f||b>5)return false;HCThermostatSettings s=thermostatSettings();s.selectedRoomId=id;s.heatingMode=mode;s.startDifferentialC=a;s.stopDifferentialC=b;s.openWindowDetection=w?1:0;s.seasonalHeatingEnabled=seasonal?1:0;return radio_.updateThermostat(s);}
bool RoomUnitServerApp::submitSchedule(uint8_t id,const HCRoomScheduleConfig&s){if(!radio_.connected()||!radio_.hasCentralState()||!store_.hasThermostat()||id>=HC_MAX_ROOMS||s.nightStartMinute>=1440||s.dayStartMinute>=1440||!isfinite(s.nightTargetC)||!isfinite(s.dayTargetC)||s.nightTargetC<5||s.nightTargetC>35||s.dayTargetC<5||s.dayTargetC>35)return false;return radio_.updateSchedule(id,s);}
bool RoomUnitServerApp::openPairingWindow(){return radio_.openPairingWindow(60);}bool RoomUnitServerApp::refreshCentralState(){lastStateMs_=millis();return radio_.requestState();}
bool RoomUnitServerApp::submitNetwork(const HCNetworkConfig&c){if(!store_.saveNetwork(c))return false;networkConfig_=c;restartRequested_=true;restartAtMs_=millis()+1500;return true;}
