#include "ConfigStore.h"
#include <math.h>

bool ConfigStore::begin() { ready_=prefs_.begin("hc-central",false); return ready_; }
bool ConfigStore::hasConfig() { return ready_ && prefs_.isKey("heatMode") && prefs_.isKey("revision"); }
void ConfigStore::load(RoomSettings& rooms, CentralConfig& c) {
  if (!ready_) return;
  c.selectedRoomId=prefs_.getUChar("selRoom",0);
  c.heatingMode=prefs_.getUChar("heatMode",2);
  c.startDifferentialC=prefs_.getFloat("startDiff",0.5f);
  c.stopDifferentialC=prefs_.getFloat("stopDiff",0.5f);
  c.openWindowDetection=prefs_.getBool("openWin",true);
  c.seasonalHeatingEnabled=prefs_.getBool("seasonHeat",true);
  c.internetAccessEnabled=prefs_.getBool("internet",true);
  snprintf(c.githubUpdateUrl,sizeof(c.githubUpdateUrl),"%s",prefs_.getString("githubUrl",HeatingSecrets::GITHUB_UPDATE_URL).c_str());
  snprintf(c.releaseChannel,sizeof(c.releaseChannel),"%s",prefs_.getString("relChannel",HeatingSecrets::RELEASE_CHANNEL).c_str());
  if(!c.githubUpdateUrl[0])snprintf(c.githubUpdateUrl,sizeof(c.githubUpdateUrl),"%s",HeatingSecrets::GITHUB_UPDATE_URL);
  if(strcmp(c.releaseChannel,"dev")&&strcmp(c.releaseChannel,"main"))snprintf(c.releaseChannel,sizeof(c.releaseChannel),"dev");
  c.revision=prefs_.getUInt("revision",1);
  if (c.heatingMode>2) c.heatingMode=2;
  if (!isfinite(c.startDifferentialC)||c.startDifferentialC<0.5f||c.startDifferentialC>5.0f) c.startDifferentialC=0.5f;
  if (!isfinite(c.stopDifferentialC)||c.stopDifferentialC<0.5f||c.stopDifferentialC>5.0f) c.stopDifferentialC=0.5f;
  for (uint8_t id=0; id<HC_MAX_ROOMS; ++id) {
    char tk[8],ok[8]; snprintf(tk,sizeof(tk),"t%u",id); snprintf(ok,sizeof(ok),"o%u",id);
    float target=prefs_.getFloat(tk,21.0f);
    float offset=prefs_.getFloat(ok,0.0f);
    if(!isfinite(target)||target<5.0f||target>35.0f)target=21.0f;
    if(!isfinite(offset)||offset< -5.0f||offset>5.0f)offset=0.0f;
    rooms.set(id,target,offset);
    char nk[8];snprintf(nk,sizeof(nk),"n%u",id);String savedName=prefs_.getString(nk,"");
    if(savedName.length()){if(HCRoomConfig*rc=rooms.find(id))snprintf(rc->name,sizeof(rc->name),"%s",savedName.c_str());}
  }
}
bool ConfigStore::saveRoom(const HCRoomConfig& r) {
  if (!ready_ || r.deviceId>=HC_MAX_ROOMS || !isfinite(r.targetC)||!isfinite(r.temperatureOffsetC)) return false;
  char tk[8],ok[8]; snprintf(tk,sizeof(tk),"t%u",r.deviceId); snprintf(ok,sizeof(ok),"o%u",r.deviceId);
  bool a=prefs_.putFloat(tk,r.targetC)>0; bool b=prefs_.putFloat(ok,r.temperatureOffsetC)>0;
  char nk[8];snprintf(nk,sizeof(nk),"n%u",r.deviceId);bool c=prefs_.putString(nk,r.name)>0;
  return a&&b&&c;
}
void ConfigStore::loadSchedules(ScheduleEngine& schedules){
  if(!ready_)return;
  for(uint8_t id=0;id<HC_MAX_ROOMS;++id){char key[8];snprintf(key,sizeof(key),"s%u",id);if(prefs_.getBytesLength(key)==sizeof(DailyRoomSchedule)){DailyRoomSchedule s{};if(prefs_.getBytes(key,&s,sizeof(s))==sizeof(s))schedules.set(id,s);}}
}
bool ConfigStore::saveSchedule(uint8_t id,const DailyRoomSchedule& s){
  if(!ready_||id>=HC_MAX_ROOMS)return false;char key[8];snprintf(key,sizeof(key),"s%u",id);return prefs_.putBytes(key,&s,sizeof(s))==sizeof(s);
}
bool ConfigStore::saveConfig(const CentralConfig& c) {
  if (!ready_) return false;
  bool ok=true;
  ok &= prefs_.putUChar("selRoom",c.selectedRoomId)>0;
  ok &= prefs_.putUChar("heatMode",c.heatingMode)>0;
  ok &= prefs_.putFloat("startDiff",c.startDifferentialC)>0;
  ok &= prefs_.putFloat("stopDiff",c.stopDifferentialC)>0;
  ok &= prefs_.putBool("openWin",c.openWindowDetection)>0;
  ok &= prefs_.putBool("seasonHeat",c.seasonalHeatingEnabled)>0;
  ok &= prefs_.putBool("internet",c.internetAccessEnabled)>0;
  ok &= prefs_.putString("githubUrl",c.githubUpdateUrl)>0;
  ok &= prefs_.putString("relChannel",c.releaseChannel)>0;
  ok &= prefs_.putUInt("revision",c.revision)>0;
  return ok;
}
