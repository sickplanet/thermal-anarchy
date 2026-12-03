#pragma once
#include <Arduino.h>
#if __has_include(<esp_arduino_version.h>)
#include <esp_arduino_version.h>
#endif
#include <esp_now.h>
#include "HeaterProtocol.h"
#include "DeviceRegistry.h"
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

struct EspNowRxFrame { uint8_t mac[6]; uint16_t length; int16_t rssi; uint8_t data[HC_MAX_PACKET_SIZE]; };

class EspNowTransport {
 public:
  bool begin();
  bool pop(EspNowRxFrame& out);
  bool verify(const EspNowRxFrame& frame)const;
  bool addEncryptedPeer(const uint8_t mac[6]);
  bool sendAuthenticated(const uint8_t mac[6],void* packet,size_t length,size_t tagOffset);
  bool sendPairAccept(const uint8_t mac[6],uint8_t id,uint32_t revision);
  bool sendAck(const uint8_t mac[6],uint8_t acknowledgedType,uint8_t status,uint32_t revision,uint32_t requestSequence=0);
  bool sendCentralState(const uint8_t mac[6],uint8_t gatewayId,const HCThermostatSettings &settings);
  bool sendCentralTelemetry(const uint8_t mac[6],bool relayOn,bool outputEnabled);
  bool sendRoomInfo(const uint8_t mac[6],const RegisteredDevice &device);
  bool sendPartitionInfo(const uint8_t mac[6],uint8_t deviceId);
  bool sendPartitionInfo(const uint8_t mac[6],const RegisteredDevice&device);
  bool sendRoomState(const uint8_t mac[6],uint8_t gatewayId,const HCRoomSnapshot &snapshot);
  bool sendOtaRequest(const uint8_t mac[6],uint8_t targetDeviceId,const char*assetUrl,const char*littleFsUrl);
  bool sendNetworkPolicy(const uint8_t mac[6],uint8_t targetDeviceId,const HCNetworkPolicyPacket&policy);
  bool sendTime(const uint8_t mac[6],uint8_t gatewayId,uint32_t epoch,uint32_t sequence);
  bool ready()const{return ready_;}
  bool recentlySent(uint32_t intervalMs)const{return sent_&&(uint32_t)(millis()-lastSendMs_)<intervalMs;}
 private:
  static void onReceiveCompat(const uint8_t*mac,const uint8_t*data,int len);
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  static void onReceiveV3(const esp_now_recv_info_t*info,const uint8_t*data,int len);
#endif
  static EspNowTransport* instance_;
  QueueHandle_t rxQueue_=nullptr;
  bool ready_=false;
  bool sent_=false;
  uint32_t lastSendMs_=0;
  uint32_t txSequence_=1;
  void enqueue(const uint8_t*mac,const uint8_t*data,int len,int16_t rssi=-127);
  bool addPeer(const uint8_t mac[6],bool encrypt);
};
