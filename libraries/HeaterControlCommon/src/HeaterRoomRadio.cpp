#include "HeaterRoomRadio.h"
#include "HeaterSecurity.h"
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_mac.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <esp_chip_info.h>
#include <esp_partition.h>
#if __has_include(<esp_arduino_version.h>)
#include <esp_arduino_version.h>
#endif

HCRoomRadio *HCRoomRadio::instance_=nullptr;
static bool hcSecretReady(const char *s){ return s && strlen(s)>=32 && strncmp(s,"REPLACE_",8)!=0; }

bool HCRoomRadio::begin(const uint8_t centralMac[6],uint8_t channel,const char *installationPsk,uint32_t initialSequence){
  if(!centralMac || !hcSecretReady(installationPsk)) return false;
  psk_=installationPsk; txSequence_=initialSequence?initialSequence:1;
  memcpy(centralMac_,centralMac,6);
  instance_=this;
  if(!rxQueue_) rxQueue_=xQueueCreate(HC_MAX_ROOMS+4,sizeof(HCRoomRxFrame));
  if(!rxQueue_) return false;
  uint8_t actualChannel=0; wifi_second_chan_t second=WIFI_SECOND_CHAN_NONE;
  if(esp_wifi_get_channel(&actualChannel,&second)==ESP_OK) {
    Serial.printf("[RADIO] using current Wi-Fi/ESP-NOW channel %u\n",actualChannel);
  }
  uint8_t pmk[16]; if(!hcDeriveEspNowPmk(psk_,pmk)) return false;
  if(esp_now_init()!=ESP_OK) return false;
  if(esp_now_set_pmk(pmk)!=ESP_OK){ memset(pmk,0,sizeof(pmk)); return false; }
  memset(pmk,0,sizeof(pmk));
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_now_register_recv_cb(onReceiveV3);
#else
  esp_now_register_recv_cb(onReceiveCompat);
#endif
  const uint8_t broadcast[6]={0xff,0xff,0xff,0xff,0xff,0xff};
  if(!addPeer(broadcast,false) || !addPeer(centralMac_,true)) return false;
  ready_=true;
  return true;
}
bool HCRoomRadio::addPeer(const uint8_t mac[6],bool encrypt){
  if(esp_now_is_peer_exist(mac)) return true;
  esp_now_peer_info_t p{}; memcpy(p.peer_addr,mac,6); p.channel=0; p.ifidx=WIFI_IF_STA; p.encrypt=encrypt;
  if(encrypt){ uint8_t own[6]; if(esp_read_mac(own,ESP_MAC_WIFI_STA)!=ESP_OK) return false; if(!hcDeriveEspNowLmk(psk_,own,mac,p.lmk)) return false; }
  return esp_now_add_peer(&p)==ESP_OK;
}
void HCRoomRadio::enqueue(const uint8_t *mac,const uint8_t *data,int len,int16_t rssi){
  if(!rxQueue_||!mac||!data||len<=0||len>HC_MAX_PACKET_SIZE) return;
  HCRoomRxFrame f{}; memcpy(f.mac,mac,6); f.length=(uint16_t)len; f.rssi=rssi; memcpy(f.data,data,len); xQueueSend(rxQueue_,&f,0);
}
void HCRoomRadio::onReceiveCompat(const uint8_t *mac,const uint8_t *data,int len){ if(instance_) instance_->enqueue(mac,data,len,-127); }
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
void HCRoomRadio::onReceiveV3(const esp_now_recv_info_t *info,const uint8_t *data,int len){ if(instance_&&info) instance_->enqueue(info->src_addr,data,len,info->rx_ctrl?info->rx_ctrl->rssi:-127); }
#endif
bool HCRoomRadio::pop(HCRoomRxFrame &out){ return rxQueue_ && xQueueReceive(rxQueue_,&out,0)==pdTRUE; }
bool HCRoomRadio::verify(const HCRoomRxFrame &f) const{
  if(f.length<sizeof(HCPacketHeader)+HC_AUTH_TAG_LEN) return false;
  const auto *h=(const HCPacketHeader*)f.data;
  if(h->magic!=HC_PACKET_MAGIC||h->version!=HC_PROTOCOL_VERSION||h->length!=f.length) return false;
  if(!hcVerifyAuthTag(psk_,f.data,f.length,f.length-HC_AUTH_TAG_LEN,f.mac)) return false;
  return memcmp(f.mac,centralMac_,6)==0;
}
bool HCRoomRadio::sendPacket(const uint8_t mac[6],void *packet,size_t length,size_t tagOffset){
  if(!ready_||!mac||!packet||length>HC_MAX_PACKET_SIZE||tagOffset+HC_AUTH_TAG_LEN!=length) return false;
  uint8_t own[6]; if(esp_read_mac(own,ESP_MAC_WIFI_STA)!=ESP_OK) return false;
  auto *h=(HCPacketHeader*)packet; h->magic=HC_PACKET_MAGIC; h->version=HC_PROTOCOL_VERSION; h->length=(uint16_t)length; h->sequence=txSequence_++; lastSentSequence_=h->sequence;
  if(!hcMakeAuthTag(psk_,(const uint8_t*)packet,tagOffset,own,(uint8_t*)packet+tagOffset)) return false;
  if(esp_now_send(mac,(const uint8_t*)packet,length)!=ESP_OK) return false;
  sent_=true;lastSendMs_=millis();return true;
}
bool HCRoomRadio::sendPairRequest(uint8_t id,const char *name){
  if(!ready_||id==0||id>=HC_MAX_ROOMS) return false;
  HCPairRequestPacket p{}; p.header.type=HC_PAIR_REQUEST; p.deviceId=id;
  snprintf(p.deviceName,sizeof(p.deviceName),"%s",(name&&name[0])?name:"Room");
  const uint8_t broadcast[6]={0xff,0xff,0xff,0xff,0xff,0xff};
  return sendPacket(broadcast,&p,sizeof(p),offsetof(HCPairRequestPacket,authTag));
}
bool HCRoomRadio::sendSensor(uint8_t id,float t,float h,uint32_t uptime){
  if(!isfinite(t)||!isfinite(h)||t< -20.0f||t>80.0f||h<0.0f||h>100.0f) return false;
  HCSensorPacket p{}; p.header.type=HC_SENSOR; p.deviceId=id; p.rawTemperatureC=t; p.humidityPct=h; p.uptimeSeconds=uptime;
  return sendPacket(centralMac_,&p,sizeof(p),offsetof(HCSensorPacket,authTag));
}
bool HCRoomRadio::sendNodeInfo(uint8_t id,const char*firmwareVersion){
  if(id==0||id>=HC_MAX_ROOMS)return false;
  HCNodeInfoPacket p{};p.header.type=HC_NODE_INFO;p.deviceId=id;p.freeHeap=ESP.getFreeHeap();p.freePsram=ESP.getFreePsram();p.psramSize=ESP.getPsramSize();
  p.flashSize=ESP.getFlashChipSize();p.sketchSize=ESP.getSketchSize();p.resetReason=(uint32_t)esp_reset_reason();snprintf(p.firmwareVersion,sizeof(p.firmwareVersion),"%s",firmwareVersion?firmwareVersion:"unknown");
  snprintf(p.chipModel,sizeof(p.chipModel),"%s","ESP32");snprintf(p.boardModel,sizeof(p.boardModel),"%s","DOIT ESP32 DevKit V1");snprintf(p.sdkVersion,sizeof(p.sdkVersion),"%s",ESP.getSdkVersion());
  p.chipRevision=ESP.getChipRevision();p.cpuFreqMHz=ESP.getCpuFreqMHz();esp_chip_info_t info{};esp_chip_info(&info);p.cpuCores=info.cores;p.otaSupported=1;
  snprintf(p.wifiSsid,sizeof(p.wifiSsid),"%s",WiFi.SSID().c_str());snprintf(p.ipAddress,sizeof(p.ipAddress),"%s",WiFi.localIP().toString().c_str());p.wifiRssi=WiFi.RSSI();p.wifiConnected=WiFi.status()==WL_CONNECTED;p.wifiChannel=WiFi.channel();
  return sendPacket(centralMac_,&p,sizeof(p),offsetof(HCNodeInfoPacket,authTag));
}
bool HCRoomRadio::sendTime(uint8_t id,uint32_t epoch){
  HCTimePacket p{}; p.header.type=HC_TIME_SYNC; p.gatewayDeviceId=id; p.time.magic=0x4843544D; p.time.unixEpoch=epoch; p.time.sequence=txSequence_; p.time.ntpValid=1;
  return sendPacket(centralMac_,&p,sizeof(p),offsetof(HCTimePacket,authTag));
}
bool HCRoomRadio::sendRoomSettings(uint8_t gateway,uint8_t room,float target,float offset,uint32_t revision,const char *roomName){
  if(room>=HC_MAX_ROOMS||!isfinite(target)||!isfinite(offset)||target<5||target>35||offset< -5||offset>5)return false;
  HCRoomSettingsPacket p{};p.header.type=HC_ROOM_SETTINGS;p.gatewayDeviceId=gateway;
  p.settings.deviceId=room;p.settings.targetC=target;p.settings.temperatureOffsetC=offset;p.settings.configRevision=revision;
  if(roomName&&roomName[0])snprintf(p.settings.roomName,sizeof(p.settings.roomName),"%s",roomName);
  return sendPacket(centralMac_,&p,sizeof(p),offsetof(HCRoomSettingsPacket,authTag));
}
bool HCRoomRadio::sendThermostatSettings(uint8_t gateway,const HCThermostatSettings &settings){
  if(settings.selectedRoomId>=HC_MAX_ROOMS||settings.heatingMode>2||!isfinite(settings.startDifferentialC)||!isfinite(settings.stopDifferentialC)||settings.startDifferentialC<.5f||settings.startDifferentialC>5||settings.stopDifferentialC<.5f||settings.stopDifferentialC>5)return false;
  HCThermostatSettingsPacket p{};p.header.type=HC_THERMOSTAT_SETTINGS;p.gatewayDeviceId=gateway;p.settings=settings;
  return sendPacket(centralMac_,&p,sizeof(p),offsetof(HCThermostatSettingsPacket,authTag));
}
bool HCRoomRadio::sendScheduleSettings(uint8_t gateway,uint8_t room,const HCRoomScheduleConfig &s){
  if(room>=HC_MAX_ROOMS||s.nightStartMinute>=1440||s.dayStartMinute>=1440||!isfinite(s.nightTargetC)||!isfinite(s.dayTargetC)||s.nightTargetC<5||s.nightTargetC>35||s.dayTargetC<5||s.dayTargetC>35)return false;
  HCScheduleSettingsPacket p{};p.header.type=HC_SCHEDULE_SETTINGS;p.gatewayDeviceId=gateway;p.roomId=room;
  p.enabled=s.enabled?1:0;p.nightStartMinute=s.nightStartMinute;p.dayStartMinute=s.dayStartMinute;p.nightTargetC=s.nightTargetC;p.dayTargetC=s.dayTargetC;
  return sendPacket(centralMac_,&p,sizeof(p),offsetof(HCScheduleSettingsPacket,authTag));
}
bool HCRoomRadio::requestState(uint8_t gateway){HCStateRequestPacket p{};p.header.type=HC_STATE_REQUEST;p.gatewayDeviceId=gateway;return sendPacket(centralMac_,&p,sizeof(p),offsetof(HCStateRequestPacket,authTag));}
bool HCRoomRadio::sendPairWindow(uint8_t gateway,uint8_t seconds){if(seconds<1||seconds>60)return false;HCPairWindowPacket p{};p.header.type=HC_PAIR_WINDOW;p.gatewayDeviceId=gateway;p.seconds=seconds;return sendPacket(centralMac_,&p,sizeof(p),offsetof(HCPairWindowPacket,authTag));}
bool HCRoomRadio::sendOtaAck(uint8_t status,uint32_t requestSequence){HCAckPacket p{};p.header.type=HC_ACK;p.acknowledgedType=HC_OTA_REQUEST;p.status=status;p.acknowledgedSequence=requestSequence;return sendPacket(centralMac_,&p,sizeof(p),offsetof(HCAckPacket,authTag));}
bool HCRoomRadio::sendOtaRequest(uint8_t targetDeviceId,const char*assetUrl,const char*littleFsUrl){if(!assetUrl||!assetUrl[0]||strlen(assetUrl)>=sizeof(HCOtaRequestPacket::assetUrl)||(littleFsUrl&&strlen(littleFsUrl)>=sizeof(HCOtaRequestPacket::littleFsUrl)))return false;HCOtaRequestPacket p{};p.header.type=HC_OTA_REQUEST;p.targetDeviceId=targetDeviceId;snprintf(p.assetUrl,sizeof(p.assetUrl),"%s",assetUrl);if(littleFsUrl)snprintf(p.littleFsUrl,sizeof(p.littleFsUrl),"%s",littleFsUrl);return sendPacket(centralMac_,&p,sizeof(p),offsetof(HCOtaRequestPacket,authTag));}
bool HCRoomRadio::sendNetworkPolicy(uint8_t targetDeviceId,bool enabled,const char*url,const char*channel){if(!url||!url[0]||strlen(url)>=sizeof(HCNetworkPolicyPacket::githubUpdateUrl)||!channel||(strcmp(channel,"dev")&&strcmp(channel,"main"))||strlen(channel)>=sizeof(HCNetworkPolicyPacket::releaseChannel))return false;HCNetworkPolicyPacket p{};p.header.type=HC_NETWORK_POLICY;p.targetDeviceId=targetDeviceId;p.internetAccessEnabled=enabled?1:0;snprintf(p.githubUpdateUrl,sizeof(p.githubUpdateUrl),"%s",url);snprintf(p.releaseChannel,sizeof(p.releaseChannel),"%s",channel);return sendPacket(centralMac_,&p,sizeof(p),offsetof(HCNetworkPolicyPacket,authTag));}
bool HCRoomRadio::sendPartitionInfo(uint8_t deviceId){
  HCPartitionInfoPacket p{};p.header.type=HC_PARTITION_INFO;p.deviceId=deviceId;
  for(esp_partition_type_t type:{ESP_PARTITION_TYPE_APP,ESP_PARTITION_TYPE_DATA}){
    esp_partition_iterator_t it=esp_partition_find(type,ESP_PARTITION_SUBTYPE_ANY,nullptr);
    while(it&&p.count<6){const esp_partition_t*part=esp_partition_get(it);if(part){HCPartitionWire&w=p.partitions[p.count++];snprintf(w.name,sizeof(w.name),"%s",part->label);w.type=part->type;w.subtype=part->subtype;w.offset=part->address;w.size=part->size;}it=esp_partition_next(it);}
    esp_partition_iterator_release(it);
  }
  return sendPacket(centralMac_,&p,sizeof(p),offsetof(HCPartitionInfoPacket,authTag));
}
