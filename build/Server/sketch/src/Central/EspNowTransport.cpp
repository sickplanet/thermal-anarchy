#line 1 "D:\\repos\\HeaterControl\\firmware\\HeatingControl\\src\\Central\\EspNowTransport.cpp"
#include "EspNowTransport.h"
#include "BoardPins.h"
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_mac.h>
#include "HeaterSecurity.h"
#include <string.h>
#include <HeatingSecrets.h>
#include <HeatingCore.h>
#include "../FirmwareVersion.h"
#include <esp_system.h>

EspNowTransport* EspNowTransport::instance_=nullptr;
static const char* psk(){return HC_INSTALLATION_PSK;}
static bool secretReady(){const char*s=psk();return s&&strlen(s)>=32&&strncmp(s,"REPLACE_",8)!=0;}
bool EspNowTransport::begin(){
  if(!secretReady()){Serial.println("[ERROR] HeatingSecrets::INSTALLATION_PSK must be at least 32 chars");return false;}
  instance_=this;rxQueue_=xQueueCreate(8,sizeof(EspNowRxFrame));if(!rxQueue_)return false;
  WiFi.mode(WIFI_STA);WiFi.disconnect(false,false);
  esp_wifi_set_channel(HC_ESPNOW_CHANNEL,WIFI_SECOND_CHAN_NONE);
  uint8_t pmk[16];if(!hcDeriveEspNowPmk(psk(),pmk))return false;
  if(esp_now_init()!=ESP_OK)return false;
  if(esp_now_set_pmk(pmk)!=ESP_OK)return false;memset(pmk,0,sizeof(pmk));
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_now_register_recv_cb(onReceiveV3);
#else
  esp_now_register_recv_cb(onReceiveCompat);
#endif
  uint8_t broadcast[6]={0xff,0xff,0xff,0xff,0xff,0xff};addPeer(broadcast,false);
  ready_=true;return true;
}
void EspNowTransport::enqueue(const uint8_t*mac,const uint8_t*data,int len,int16_t rssi){
  if(!rxQueue_||!mac||!data||len<=0||len>HC_MAX_PACKET_SIZE)return;
  EspNowRxFrame f{};memcpy(f.mac,mac,6);f.length=(uint16_t)len;f.rssi=rssi;memcpy(f.data,data,len);xQueueSend(rxQueue_,&f,0);
}
void EspNowTransport::onReceiveCompat(const uint8_t*mac,const uint8_t*data,int len){if(instance_)instance_->enqueue(mac,data,len,-127);}
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
void EspNowTransport::onReceiveV3(const esp_now_recv_info_t*info,const uint8_t*data,int len){if(instance_&&info)instance_->enqueue(info->src_addr,data,len,info->rx_ctrl?info->rx_ctrl->rssi:-127);}
#endif
bool EspNowTransport::pop(EspNowRxFrame&out){return rxQueue_&&xQueueReceive(rxQueue_,&out,0)==pdTRUE;}
bool EspNowTransport::verify(const EspNowRxFrame&f)const{
  if(f.length<sizeof(HCPacketHeader)+HC_AUTH_TAG_LEN)return false;
  const HCPacketHeader*h=(const HCPacketHeader*)f.data;
  if(h->magic!=HC_PACKET_MAGIC||h->version!=HC_PROTOCOL_VERSION||h->length!=f.length)return false;
  const size_t tagOffset=f.length-HC_AUTH_TAG_LEN;return hcVerifyAuthTag(psk(),f.data,f.length,tagOffset,f.mac);
}
bool EspNowTransport::addPeer(const uint8_t mac[6],bool encrypt){
  if(esp_now_is_peer_exist(mac))return true;
  esp_now_peer_info_t p{};memcpy(p.peer_addr,mac,6);p.channel=0;p.ifidx=WIFI_IF_STA;p.encrypt=encrypt;
  if(encrypt){uint8_t own[6];if(esp_read_mac(own,ESP_MAC_WIFI_STA)!=ESP_OK)return false;if(!hcDeriveEspNowLmk(psk(),own,mac,p.lmk))return false;}
  return esp_now_add_peer(&p)==ESP_OK;
}
bool EspNowTransport::addEncryptedPeer(const uint8_t mac[6]){return addPeer(mac,true);}
bool EspNowTransport::sendAuthenticated(const uint8_t mac[6],void*packet,size_t length,size_t tagOffset){
  if(!ready_||!packet||length>HC_MAX_PACKET_SIZE||tagOffset+HC_AUTH_TAG_LEN!=length)return false;
  uint8_t ownMac[6];if(esp_read_mac(ownMac,ESP_MAC_WIFI_STA)!=ESP_OK)return false;
  HCPacketHeader*h=(HCPacketHeader*)packet;h->magic=HC_PACKET_MAGIC;h->version=HC_PROTOCOL_VERSION;h->length=(uint16_t)length;h->sequence=txSequence_++;
  if(!hcMakeAuthTag(psk(),(const uint8_t*)packet,tagOffset,ownMac,(uint8_t*)packet+tagOffset))return false;
  if(esp_now_send(mac,(const uint8_t*)packet,length)!=ESP_OK)return false;
  sent_=true;lastSendMs_=millis();return true;
}
bool EspNowTransport::sendPairAccept(const uint8_t mac[6],uint8_t id,uint32_t rev){HCPairAcceptPacket p{};p.header.type=HC_PAIR_ACCEPT;p.deviceId=id;p.accepted=1;p.configRevision=rev;return sendAuthenticated(mac,&p,sizeof(p),offsetof(HCPairAcceptPacket,authTag));}
bool EspNowTransport::sendAck(const uint8_t mac[6],uint8_t type,uint8_t status,uint32_t rev,uint32_t requestSequence){HCAckPacket p{};p.header.type=HC_ACK;p.acknowledgedType=type;p.status=status;p.configRevision=rev;p.acknowledgedSequence=requestSequence;return sendAuthenticated(mac,&p,sizeof(p),offsetof(HCAckPacket,authTag));}
bool EspNowTransport::sendCentralState(const uint8_t mac[6],uint8_t gatewayId,const HCThermostatSettings &settings){HCCentralStatePacket p{};p.header.type=HC_CENTRAL_STATE;p.gatewayDeviceId=gatewayId;p.settings=settings;return sendAuthenticated(mac,&p,sizeof(p),offsetof(HCCentralStatePacket,authTag));}
bool EspNowTransport::sendCentralTelemetry(const uint8_t mac[6],bool relayOn,bool outputEnabled){HCCentralTelemetryPacket p{};p.header.type=HC_CENTRAL_TELEMETRY;p.gatewayDeviceId=1;p.relayOn=relayOn;p.relayOutputEnabled=outputEnabled;p.uptimeSeconds=millis()/1000UL;p.freeHeap=ESP.getFreeHeap();p.freePsram=ESP.getFreePsram();p.psramSize=ESP.getPsramSize();p.resetReason=(uint32_t)esp_reset_reason();snprintf(p.firmwareVersion,sizeof(p.firmwareVersion),"%s",HC_FIRMWARE_VERSION);return sendAuthenticated(mac,&p,sizeof(p),offsetof(HCCentralTelemetryPacket,authTag));}
bool EspNowTransport::sendRoomInfo(const uint8_t mac[6],const RegisteredDevice&d){HCRoomInfoPacket p{};p.header.type=HC_ROOM_INFO;p.gatewayDeviceId=1;p.deviceId=d.id;memcpy(p.mac,d.mac,6);p.hasReading=d.lastSeenMs!=0;p.uptimeSeconds=d.uptimeSeconds;p.lastSeenSeconds=p.hasReading?(uint32_t)(millis()-d.lastSeenMs)/1000UL:0;p.rssi=d.rssi;p.hasMemoryInfo=d.hasMemoryInfo&&(uint32_t)(millis()-d.infoReceivedAtMs)<90000UL;p.freeHeap=d.freeHeap;p.freePsram=d.freePsram;return sendAuthenticated(mac,&p,sizeof(p),offsetof(HCRoomInfoPacket,authTag));}
bool EspNowTransport::sendRoomState(const uint8_t mac[6],uint8_t gatewayId,const HCRoomSnapshot &s){
  HCRoomStatePacket p{};p.header.type=HC_ROOM_STATE;p.gatewayDeviceId=gatewayId;
  p.snapshot.deviceId=s.room.deviceId;memcpy(p.snapshot.name,s.room.name,sizeof(p.snapshot.name));
  p.snapshot.targetC=s.room.targetC;p.snapshot.temperatureOffsetC=s.room.temperatureOffsetC;p.snapshot.enabled=s.room.enabled?1:0;
  p.snapshot.scheduleEnabled=s.schedule.enabled?1:0;p.snapshot.nightStartMinute=s.schedule.nightStartMinute;p.snapshot.dayStartMinute=s.schedule.dayStartMinute;
  p.snapshot.nightTargetC=s.schedule.nightTargetC;p.snapshot.dayTargetC=s.schedule.dayTargetC;
  p.snapshot.rawTemperatureC=s.rawTemperatureC;p.snapshot.humidityPct=s.humidityPct;p.snapshot.rssi=s.rssi;p.snapshot.online=s.online;p.snapshot.exists=s.exists;
  return sendAuthenticated(mac,&p,sizeof(p),offsetof(HCRoomStatePacket,authTag));
}
bool EspNowTransport::sendTime(const uint8_t mac[6],uint8_t gatewayId,uint32_t epoch,uint32_t seq){HCTimePacket p{};p.header.type=HC_TIME_SYNC;p.gatewayDeviceId=gatewayId;p.time.magic=0x4843544D;p.time.unixEpoch=epoch;p.time.sequence=seq;p.time.ntpValid=1;return sendAuthenticated(mac,&p,sizeof(p),offsetof(HCTimePacket,authTag));}
