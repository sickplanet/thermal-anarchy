#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "HeaterConfig.h"
#include "HeaterProtocol.h"

struct RegisteredDevice {
  bool used = false;
  uint8_t id = 0;
  uint8_t mac[6]{};
  char name[HC_NAME_LEN] = "Room";
  uint32_t lastSeenMs = 0;
  uint32_t lastSequence = 0;
  uint32_t uptimeSeconds = 0;
  uint32_t infoReceivedAtMs = 0, freeHeap = 0, freePsram = 0;
  uint32_t psramSize = 0, flashSize = 0, sketchSize = 0, resetReason = 0;
  char firmwareVersion[16]{}, chipModel[16]{}, boardModel[24]{}, sdkVersion[16]{};
  uint8_t chipRevision = 0, cpuFreqMHz = 0, cpuCores = 0, otaSupported = 0;
  char wifiSsid[33]{}, ipAddress[16]{};
  int16_t wifiRssi = -127;
  uint8_t wifiConnected = 0, wifiChannel = 0;
  uint8_t partitionCount = 0;
  HCPartitionWire partitions[6]{};
  bool hasMemoryInfo = false;
  int16_t rssi = -127;
  HCRoomReading reading{};
};

class DeviceRegistry {
 public:
  bool begin();
  bool addPaired(uint8_t id, const uint8_t mac[6], const char* name);
  RegisteredDevice* byId(uint8_t id);
  const RegisteredDevice* byId(uint8_t id) const;
  RegisteredDevice* byMac(const uint8_t mac[6]);
  const RegisteredDevice* byIndex(uint8_t i) const;
  uint8_t count() const;
  bool acceptSequence(uint8_t id,const uint8_t mac[6],uint32_t sequence);
  bool acceptSensor(uint8_t id, const uint8_t mac[6], uint32_t sequence,
                    float rawC, float humidity, uint32_t uptime, int16_t rssi);
  void refreshOnlineStates(uint32_t nowMs, uint32_t timeoutMs);
  bool remove(uint8_t id);
 private:
  RegisteredDevice devices_[HC_MAX_ROOMS-1]{};
  Preferences prefs_;
  bool ready_=false;
};
