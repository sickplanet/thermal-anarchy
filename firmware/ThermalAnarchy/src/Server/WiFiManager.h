#pragma once
#include <Arduino.h>
#include <DNSServer.h>
#include "ServerConfigStore.h"

class HCRoomWiFiManager {
 public:
  bool begin(const HCNetworkConfig&, uint8_t);
  void tick();
  bool isStaConnected() const;
  bool isApMode() const { return apMode_; }
  bool isConnecting() const { return connecting_; }
  String activeIp() const;
  String staIp() const;
  String apIp() const;
  String ssid() const;
  int32_t rssi() const;
  uint8_t channel() const;

 private:
  bool restoreChannel();
  void startAp();
  uint32_t nextReconnectDelay();
  HCNetworkConfig config_{};
  DNSServer dns_;
  bool apMode_=false, connecting_=false, wasConnected_=false;
  uint8_t channel_=1, reconnectFailures_=0;
  uint32_t disconnectedAt_=0, attemptAt_=0, retryAt_=0, connectedAt_=0, apRetryAt_=0;
};
