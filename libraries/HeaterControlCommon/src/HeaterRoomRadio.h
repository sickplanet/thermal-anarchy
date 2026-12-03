#pragma once
#include <Arduino.h>
#if __has_include(<esp_arduino_version.h>)
#include <esp_arduino_version.h>
#endif
#include <esp_now.h>
#include "HeaterProtocol.h"
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

struct HCRoomRxFrame { uint8_t mac[6]; uint16_t length; int16_t rssi; uint8_t data[HC_MAX_PACKET_SIZE]; };

class HCRoomRadio {
 public:
  bool begin(const uint8_t centralMac[6], uint8_t channel, const char *installationPsk, uint32_t initialSequence=1);
  bool ready() const { return ready_; }
  bool pop(HCRoomRxFrame &out);
  bool verify(const HCRoomRxFrame &frame) const;
  bool sendPairRequest(uint8_t deviceId, const char *name);
  bool sendSensor(uint8_t deviceId, float rawTemperatureC, float humidityPct, uint32_t uptimeSeconds);
  bool sendNodeInfo(uint8_t deviceId,const char*firmwareVersion);
  bool sendTime(uint8_t gatewayId, uint32_t unixEpoch);
  bool sendRoomSettings(uint8_t gatewayId, uint8_t roomId, float targetC, float offsetC,
                        uint32_t revision=0, const char *roomName=nullptr);
  bool sendThermostatSettings(uint8_t gatewayId, const HCThermostatSettings &settings);
  bool sendScheduleSettings(uint8_t gatewayId, uint8_t roomId, const HCRoomScheduleConfig &schedule);
  bool requestState(uint8_t gatewayId);
  bool sendPairWindow(uint8_t gatewayId, uint8_t seconds=60);
  bool sendOtaAck(uint8_t status,uint32_t requestSequence);
  bool sendOtaRequest(uint8_t targetDeviceId,const char*assetUrl,const char*littleFsUrl);
  bool sendNetworkPolicy(uint8_t targetDeviceId,bool internetAccessEnabled,const char*githubUpdateUrl,const char*releaseChannel);
  bool sendPartitionInfo(uint8_t deviceId);
  uint32_t lastSentSequence() const { return lastSentSequence_; }
  bool recentlySent(uint32_t intervalMs) const { return sent_ && (uint32_t)(millis()-lastSendMs_)<intervalMs; }
  const uint8_t *centralMac() const { return centralMac_; }
 private:
  static HCRoomRadio *instance_;
  static void onReceiveCompat(const uint8_t *mac,const uint8_t *data,int len);
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  static void onReceiveV3(const esp_now_recv_info_t *info,const uint8_t *data,int len);
#endif
  void enqueue(const uint8_t *mac,const uint8_t *data,int len,int16_t rssi);
  bool addPeer(const uint8_t mac[6],bool encrypt);
  bool sendPacket(const uint8_t mac[6],void *packet,size_t length,size_t tagOffset);
  uint8_t centralMac_[6]{};
  QueueHandle_t rxQueue_=nullptr;
  bool ready_=false, sent_=false;
  uint32_t lastSendMs_=0;
  uint32_t txSequence_=1;
  uint32_t lastSentSequence_=0;
  const char *psk_=nullptr;
};
