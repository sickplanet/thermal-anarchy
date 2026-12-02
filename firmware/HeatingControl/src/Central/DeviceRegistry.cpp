#include "DeviceRegistry.h"
#include <math.h>

static bool sameMac(const uint8_t*a,const uint8_t*b){return memcmp(a,b,6)==0;}
bool DeviceRegistry::begin(){
  ready_=prefs_.begin("hc-devices",false);
  if(!ready_) return false;
  for(uint8_t id=1;id<HC_MAX_ROOMS;++id){
    char key[8]; snprintf(key,sizeof(key),"mac%u",id);
    uint8_t mac[6]{};
    if(prefs_.getBytesLength(key)==6 && prefs_.getBytes(key,mac,6)==6){
      char name[HC_NAME_LEN]; snprintf(name,sizeof(name),"Room %u",id);
      addPaired(id,mac,name);
    }
  }
  return true;
}
bool DeviceRegistry::addPaired(uint8_t id,const uint8_t mac[6],const char*name){
  if(id==0||id>=HC_MAX_ROOMS||!mac||sameMac(mac,(const uint8_t*)"\0\0\0\0\0\0")) return false;
  RegisteredDevice* d=byId(id);
  if(!d){for(auto &x:devices_)if(!x.used){d=&x;break;}}
  if(!d) return false;
  for(auto &x:devices_)if(x.used&&x.id!=id&&sameMac(x.mac,mac))return false;
  memset(d,0,sizeof(*d));d->used=true;d->id=id;memcpy(d->mac,mac,6);
  snprintf(d->name,sizeof(d->name),"%s",(name&&name[0])?name:"Room");
  d->reading.deviceId=id;d->reading.rawTemperatureC=NAN;d->reading.humidityPct=NAN;d->reading.rssi=-127;
  if(ready_){char key[8];snprintf(key,sizeof(key),"mac%u",id);prefs_.putBytes(key,mac,6);}
  return true;
}
RegisteredDevice* DeviceRegistry::byId(uint8_t id){for(auto &d:devices_)if(d.used&&d.id==id)return &d;return nullptr;}
const RegisteredDevice* DeviceRegistry::byId(uint8_t id)const{for(const auto &d:devices_)if(d.used&&d.id==id)return &d;return nullptr;}
RegisteredDevice* DeviceRegistry::byMac(const uint8_t mac[6]){for(auto &d:devices_)if(d.used&&sameMac(d.mac,mac))return &d;return nullptr;}
const RegisteredDevice* DeviceRegistry::byIndex(uint8_t i)const{uint8_t n=0;for(const auto &d:devices_)if(d.used){if(n++==i)return &d;}return nullptr;}
uint8_t DeviceRegistry::count()const{uint8_t n=0;for(const auto &d:devices_)if(d.used)++n;return n;}
bool DeviceRegistry::acceptSequence(uint8_t id,const uint8_t mac[6],uint32_t seq){RegisteredDevice*d=byId(id);if(!d||!sameMac(d->mac,mac))return false;if(d->lastSequence&&(int32_t)(seq-d->lastSequence)<=0)return false;d->lastSequence=seq;return true;}
bool DeviceRegistry::acceptSensor(uint8_t id,const uint8_t mac[6],uint32_t seq,float rawC,float humidity,uint32_t uptime,int16_t rssi){
  RegisteredDevice*d=byId(id);if(!d||!sameMac(d->mac,mac)||d->lastSequence!=seq)return false;
  if(!isfinite(rawC)||rawC< -20.0f||rawC>80.0f||!isfinite(humidity)||humidity<0.0f||humidity>100.0f)return false;
  d->lastSeenMs=millis();d->uptimeSeconds=uptime;d->rssi=rssi;
  d->reading.deviceId=id;d->reading.rawTemperatureC=rawC;d->reading.humidityPct=humidity;d->reading.receivedAtMs=d->lastSeenMs;d->reading.rssi=rssi;d->reading.online=true;
  return true;
}
void DeviceRegistry::refreshOnlineStates(uint32_t now,uint32_t timeout){for(auto &d:devices_)if(d.used)d.reading.online=(d.lastSeenMs!=0&&(uint32_t)(now-d.lastSeenMs)<=timeout);}
bool DeviceRegistry::remove(uint8_t id){RegisteredDevice*d=byId(id);if(!d)return false;memset(d,0,sizeof(*d));if(ready_){char key[8];snprintf(key,sizeof(key),"mac%u",id);prefs_.remove(key);}return true;}
