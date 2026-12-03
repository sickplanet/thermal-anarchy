#pragma once
#include <Arduino.h>
#include "HeaterRoomRadio.h"
#include "HeaterProtocol.h"
#include "ServerConfigStore.h"
struct HCGatewayRoomInfo {
  bool available=false,hasReading=false,hasMemoryInfo=false;
  uint8_t mac[6]{};
  uint32_t uptimeSeconds=0,lastSeenSeconds=0,receivedAtMs=0,freeHeap=0,freePsram=0;
  uint32_t psramSize=0,flashSize=0,sketchSize=0,resetReason=0;
  char firmwareVersion[16]{},chipModel[16]{},boardModel[24]{},sdkVersion[16]{};
  uint8_t chipRevision=0,cpuFreqMHz=0,cpuCores=0,otaSupported=0,partitionCount=0;
  char wifiSsid[33]{},ipAddress[16]{};
  int16_t wifiRssi=-127;
  uint8_t wifiConnected=0,wifiChannel=0;
  HCPartitionWire partitions[6]{};
  int16_t rssi=-127;
};
class HCEspNowGateway {
 public:
  bool begin(const uint8_t mac[6],uint8_t channel,const char*psk,uint32_t initialSequence,HCServerConfigStore&store);
  void poll();bool ready()const{return radio_.ready();}bool paired()const{return paired_;}
  bool connected()const{return paired_&&received_&&(uint32_t)(millis()-lastRxMs_)<90000UL;}
  uint32_t lastRxAgeSeconds()const{return received_?(uint32_t)(millis()-lastRxMs_)/1000UL:0;}
  bool hasReceived()const{return received_;}
  bool recentlySent(uint32_t intervalMs)const{return radio_.recentlySent(intervalMs);}
  bool hasCentralState()const{return centralStateReceived_&&(uint32_t)(millis()-centralStateAtMs_)<90000UL;}
  bool roomSnapshotFresh(uint8_t id)const{return id<HC_MAX_ROOMS&&roomSnapshotReceived_[id]&&(uint32_t)(millis()-roomSnapshotAtMs_[id])<60000UL;}
  bool telemetryFresh()const{return telemetryReceived_&&(uint32_t)(millis()-telemetryAtMs_)<15000UL;}
  const HCCentralTelemetryPacket& telemetry()const{return telemetry_;}
  const HCPartitionWire* centralPartitions()const{return centralPartitions_;}
  uint8_t centralPartitionCount()const{return centralPartitionCount_;}
  const HCGatewayRoomInfo& roomInfo(uint8_t id)const{return roomInfo_[id];}
  const uint8_t* centralMac()const{return radio_.centralMac();}
  bool sendSensor(float t,float h,uint32_t uptime);bool sendPairRequest();bool sendTime(uint32_t epoch);bool requestState();
  bool updateRoom(uint8_t id,float target,float offset,const char*name);bool updateThermostat(const HCThermostatSettings&);bool updateSchedule(uint8_t id,const HCRoomScheduleConfig&);bool openPairingWindow(uint8_t sec=60);
  bool requestOta(uint8_t targetDeviceId,const char*assetUrl,const char*littleFsUrl);
  bool updateNetworkPolicy(uint8_t targetDeviceId,bool enabled,const char*githubUpdateUrl,const char*releaseChannel);
  bool commandPending()const{return commandPending_;}bool commandDone()const{return commandDone_;}bool commandOk()const{return commandOk_;}uint8_t commandType()const{return commandType_;}uint32_t commandSequence()const{return commandSequence_;}uint32_t configRevision()const{return configRevision_;}const String&message()const{return message_;}
 private:HCRoomRadio radio_;HCServerConfigStore*store_=nullptr;bool paired_=false,received_=false,commandPending_=false,commandDone_=false,commandOk_=false,telemetryReceived_=false,centralStateReceived_=false;uint8_t commandType_=0;uint32_t commandSequence_=0,commandStartedMs_=0,configRevision_=0,lastRxSequence_=0,lastRxMs_=0,telemetryAtMs_=0,centralStateAtMs_=0;bool roomSnapshotReceived_[HC_MAX_ROOMS]{};uint32_t roomSnapshotAtMs_[HC_MAX_ROOMS]{};HCCentralTelemetryPacket telemetry_{};HCPartitionWire centralPartitions_[6]{};uint8_t centralPartitionCount_=0;HCGatewayRoomInfo roomInfo_[HC_MAX_ROOMS]{};String message_="Booting";bool beginCommand(uint8_t,bool);
};
