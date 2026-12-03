#pragma once
#include <Arduino.h>
#include "HeaterConfig.h"

static constexpr uint32_t HC_PACKET_MAGIC = 0x48454154;
static constexpr uint8_t HC_PROTOCOL_VERSION = 8;
static constexpr uint8_t HC_AUTH_TAG_LEN = 16;
static constexpr size_t HC_MAX_PACKET_SIZE = 250;

enum HCPacketType : uint8_t {
  HC_HEARTBEAT=1, HC_SENSOR=2, HC_PAIR_REQUEST=3, HC_PAIR_ACCEPT=4,
  HC_ROOM_SETTINGS=5, HC_TIME_SYNC=6, HC_ACK=7, HC_LOG_EVENT=8,
  HC_THERMOSTAT_SETTINGS=9, HC_SCHEDULE_SETTINGS=10,
  HC_STATE_REQUEST=11, HC_CENTRAL_STATE=12, HC_ROOM_STATE=13,
  HC_PAIR_WINDOW=14, HC_CENTRAL_TELEMETRY=15, HC_ROOM_INFO=16, HC_NODE_INFO=17,
  HC_PARTITION_INFO=18, HC_OTA_REQUEST=19, HC_NETWORK_POLICY=20
};

struct __attribute__((packed)) HCPacketHeader {
  uint32_t magic;
  uint8_t version;
  uint8_t type;
  uint16_t length;
  uint32_t sequence;
};

struct __attribute__((packed)) HCSensorPacket {
  HCPacketHeader header;
  uint8_t deviceId;
  float rawTemperatureC;
  float humidityPct;
  uint32_t uptimeSeconds;
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

struct __attribute__((packed)) HCPairRequestPacket {
  HCPacketHeader header;
  uint8_t deviceId;
  char deviceName[HC_NAME_LEN];
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

struct __attribute__((packed)) HCPairAcceptPacket {
  HCPacketHeader header;
  uint8_t deviceId;
  uint8_t accepted;
  uint32_t configRevision;
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

struct __attribute__((packed)) HCRoomSettingsPacket {
  HCPacketHeader header;
  uint8_t gatewayDeviceId;
  HCRoomSettingsCommand settings;
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

struct __attribute__((packed)) HCTimePacket {
  HCPacketHeader header;
  uint8_t gatewayDeviceId;
  HCTimeSyncPacket time;
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

struct __attribute__((packed)) HCAckPacket {
  HCPacketHeader header;
  uint8_t acknowledgedType;
  uint8_t status;
  uint32_t configRevision;
  uint32_t acknowledgedSequence;
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

struct __attribute__((packed)) HCThermostatSettingsPacket {
  HCPacketHeader header;
  uint8_t gatewayDeviceId;
  HCThermostatSettings settings;
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

struct __attribute__((packed)) HCScheduleSettingsPacket {
  HCPacketHeader header;
  uint8_t gatewayDeviceId;
  uint8_t roomId;
  uint8_t enabled;
  uint16_t nightStartMinute;
  uint16_t dayStartMinute;
  float nightTargetC;
  float dayTargetC;
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

struct __attribute__((packed)) HCCentralStatePacket {
  HCPacketHeader header;
  uint8_t gatewayDeviceId;
  HCThermostatSettings settings;
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

struct __attribute__((packed)) HCRoomStateWire {
  uint8_t deviceId;
  char name[HC_NAME_LEN];
  float targetC;
  float temperatureOffsetC;
  uint8_t enabled;
  uint8_t scheduleEnabled;
  uint16_t nightStartMinute;
  uint16_t dayStartMinute;
  float nightTargetC;
  float dayTargetC;
  float rawTemperatureC;
  float humidityPct;
  int16_t rssi;
  uint8_t online;
  uint8_t exists;
};

struct __attribute__((packed)) HCRoomStatePacket {
  HCPacketHeader header;
  uint8_t gatewayDeviceId;
  HCRoomStateWire snapshot;
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

struct __attribute__((packed)) HCStateRequestPacket {
  HCPacketHeader header;
  uint8_t gatewayDeviceId;
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

struct __attribute__((packed)) HCPairWindowPacket {
  HCPacketHeader header;
  uint8_t gatewayDeviceId;
  uint8_t seconds;
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

struct __attribute__((packed)) HCCentralTelemetryPacket {
  HCPacketHeader header;
  uint8_t gatewayDeviceId;
  uint8_t relayOn;
  uint8_t relayOutputEnabled;
  uint32_t uptimeSeconds;
  uint32_t freeHeap;
  uint32_t freePsram;
  uint32_t psramSize;
  uint32_t resetReason;
  char firmwareVersion[16];
  char chipModel[16];
  char boardModel[24];
  char sdkVersion[16];
  uint32_t flashSize;
  uint32_t sketchSize;
  uint32_t freeSketchSpace;
  uint32_t flashSpeedHz;
  uint8_t chipRevision;
  uint8_t cpuFreqMHz;
  uint8_t cpuCores;
  uint8_t otaSupported;
  char wifiSsid[33];
  char ipAddress[16];
  int16_t wifiRssi;
  uint8_t wifiConnected;
  uint8_t wifiChannel;
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

struct __attribute__((packed)) HCRoomInfoPacket {
  HCPacketHeader header;
  uint8_t gatewayDeviceId;
  uint8_t deviceId;
  uint8_t mac[6];
  uint8_t hasReading;
  uint32_t uptimeSeconds;
  uint32_t lastSeenSeconds;
  int16_t rssi;
  uint8_t hasMemoryInfo;
  uint32_t freeHeap;
  uint32_t freePsram;
  uint32_t psramSize;
  uint32_t flashSize;
  uint32_t sketchSize;
  uint32_t resetReason;
  char firmwareVersion[16];
  char chipModel[16];
  char boardModel[24];
  char sdkVersion[16];
  uint8_t chipRevision;
  uint8_t cpuFreqMHz;
  uint8_t cpuCores;
  uint8_t otaSupported;
  char wifiSsid[33];
  char ipAddress[16];
  int16_t wifiRssi;
  uint8_t wifiConnected;
  uint8_t wifiChannel;
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

struct __attribute__((packed)) HCNodeInfoPacket {
  HCPacketHeader header;
  uint8_t deviceId;
  uint32_t freeHeap;
  uint32_t freePsram;
  uint32_t psramSize;
  uint32_t flashSize;
  uint32_t sketchSize;
  uint32_t resetReason;
  char firmwareVersion[16];
  char chipModel[16];
  char boardModel[24];
  char sdkVersion[16];
  uint8_t chipRevision;
  uint8_t cpuFreqMHz;
  uint8_t cpuCores;
  uint8_t otaSupported;
  char wifiSsid[33];
  char ipAddress[16];
  int16_t wifiRssi;
  uint8_t wifiConnected;
  uint8_t wifiChannel;
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

struct __attribute__((packed)) HCPartitionWire {
  char name[10];
  uint8_t type;
  uint8_t subtype;
  uint32_t offset;
  uint32_t size;
};

struct __attribute__((packed)) HCPartitionInfoPacket {
  HCPacketHeader header;
  uint8_t deviceId;
  uint8_t count;
  HCPartitionWire partitions[6];
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

struct __attribute__((packed)) HCOtaRequestPacket {
  HCPacketHeader header;
  uint8_t targetDeviceId;
  char assetUrl[96];
  char littleFsUrl[96];
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

struct __attribute__((packed)) HCNetworkPolicyPacket {
  HCPacketHeader header;
  uint8_t targetDeviceId;
  uint8_t internetAccessEnabled;
  char githubUpdateUrl[129];
  char releaseChannel[8];
  uint8_t authTag[HC_AUTH_TAG_LEN];
};

static_assert(sizeof(HCScheduleSettingsPacket) <= HC_MAX_PACKET_SIZE, "Schedule packet too large");
static_assert(sizeof(HCRoomStatePacket) <= HC_MAX_PACKET_SIZE, "Room state packet too large");
static_assert(sizeof(HCCentralTelemetryPacket) <= HC_MAX_PACKET_SIZE, "Central telemetry packet too large");
static_assert(sizeof(HCRoomInfoPacket) <= HC_MAX_PACKET_SIZE, "Room info packet too large");
static_assert(sizeof(HCNodeInfoPacket) <= HC_MAX_PACKET_SIZE, "Node info packet too large");
static_assert(sizeof(HCPartitionInfoPacket) <= HC_MAX_PACKET_SIZE, "Partition info packet too large");
static_assert(sizeof(HCOtaRequestPacket) <= HC_MAX_PACKET_SIZE, "OTA request packet too large");
static_assert(sizeof(HCNetworkPolicyPacket) <= HC_MAX_PACKET_SIZE, "Network policy packet too large");
