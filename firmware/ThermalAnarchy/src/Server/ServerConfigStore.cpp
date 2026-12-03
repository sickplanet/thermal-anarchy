#include "ServerConfigStore.h"
#include "RoomBoardConfig.h"
#include <HeatingSecrets.h>
#include <stdio.h>
#include <string.h>
static void cp(char*d,size_t n,const String&s){if(n)snprintf(d,n,"%s",s.c_str());}
static bool sameRoom(const HCRoomConfig&a,const HCRoomConfig&b){return a.deviceId==b.deviceId&&memcmp(a.name,b.name,sizeof(a.name))==0&&a.targetC==b.targetC&&a.temperatureOffsetC==b.temperatureOffsetC&&a.enabled==b.enabled;}
static bool sameSchedule(const HCRoomScheduleConfig&a,const HCRoomScheduleConfig&b){return a.enabled==b.enabled&&a.nightStartMinute==b.nightStartMinute&&a.dayStartMinute==b.dayStartMinute&&a.nightTargetC==b.nightTargetC&&a.dayTargetC==b.dayTargetC;}
bool HCServerConfigStore::begin(){ready_=prefs_.begin("hc-room-srv",false);if(!ready_)return false;for(uint8_t id=0;id<HC_MAX_ROOMS;++id){char k[8];snprintf(k,sizeof(k),"room%u",id);if(prefs_.getBytesLength(k)==sizeof(HCRoomSnapshot)&&prefs_.getBytes(k,&roomCache_[id],sizeof(HCRoomSnapshot))==sizeof(HCRoomSnapshot)&&roomCache_[id].exists){roomCacheValid_[id]=true;roomCache_[id].online=0;}}return true;}
bool HCServerConfigStore::paired(){return ready_&&prefs_.getBool("paired",false);}void HCServerConfigStore::setPaired(bool v){if(ready_)prefs_.putBool("paired",v);}
uint32_t HCServerConfigStore::reserveSequenceStart(){if(!ready_)return 1;uint32_t h=prefs_.getUInt("seqHi",0)+0x01000000UL;if(h<0x01000000UL)h=0x01000000UL;prefs_.putUInt("seqHi",h);return h;}
HCNetworkConfig HCServerConfigStore::loadNetwork(const char*ssid,const char*pass,const char*ap,const char*apPass){
  HCNetworkConfig c{};snprintf(c.ssid,sizeof(c.ssid),"%s",ssid?ssid:"");snprintf(c.password,sizeof(c.password),"%s",pass?pass:"");snprintf(c.apSsid,sizeof(c.apSsid),"%s",ap?ap:"FallbackHeatControl");snprintf(c.apPassword,sizeof(c.apPassword),"%s",apPass?apPass:"");
  snprintf(c.githubUpdateUrl,sizeof(c.githubUpdateUrl),"%s",HeatingSecrets::GITHUB_UPDATE_URL);snprintf(c.releaseChannel,sizeof(c.releaseChannel),"%s",HeatingSecrets::RELEASE_CHANNEL);c.minSecurity=HC_WIFI_MIN_AUTH_MODE_DEFAULT;
  if(!ready_)return c;cp(c.ssid,sizeof(c.ssid),prefs_.getString("staSsid",c.ssid));cp(c.password,sizeof(c.password),prefs_.getString("staPass",c.password));cp(c.apSsid,sizeof(c.apSsid),prefs_.getString("apSsid",c.apSsid));cp(c.apPassword,sizeof(c.apPassword),prefs_.getString("apPass",c.apPassword));
  c.minSecurity=prefs_.getUChar("minAuth",c.minSecurity);c.internetAccessEnabled=prefs_.getBool("internet",true);c.updateSource=prefs_.getUChar("updateSrc",0);
  String url=prefs_.getString("githubUrl","");if(url.length())cp(c.githubUpdateUrl,sizeof(c.githubUpdateUrl),url);String channel=prefs_.getString("relChannel","");if(channel.length())cp(c.releaseChannel,sizeof(c.releaseChannel),channel);
  if(c.updateSource>1)c.updateSource=0;if(c.minSecurity>7||c.minSecurity==5)c.minSecurity=3;if(strcmp(c.releaseChannel,"main")&&strcmp(c.releaseChannel,"dev"))snprintf(c.releaseChannel,sizeof(c.releaseChannel),"dev");return c;
}
bool HCServerConfigStore::saveNetwork(const HCNetworkConfig&c){
  if(!ready_||!c.apSsid[0]||strlen(c.apPassword)<8||strncmp(c.apPassword,"REPLACE_",8)==0||strlen(c.ssid)>32||strlen(c.password)>64||strlen(c.apSsid)>32||strlen(c.apPassword)>63||strlen(c.githubUpdateUrl)>128||c.minSecurity>7||c.minSecurity==5||c.updateSource>1||(strcmp(c.releaseChannel,"main")&&strcmp(c.releaseChannel,"dev")))return false;
  bool a=prefs_.putString("staSsid",c.ssid)>0,b=prefs_.putString("staPass",c.password)>0,d=prefs_.putString("apSsid",c.apSsid)>0,e=prefs_.putString("apPass",c.apPassword)>0,f=prefs_.putUChar("minAuth",c.minSecurity)>0,g=prefs_.putBool("internet",c.internetAccessEnabled),h=prefs_.putUChar("updateSrc",c.updateSource)>0,i=prefs_.putString("githubUrl",c.githubUpdateUrl)>0,j=prefs_.putString("relChannel",c.releaseChannel)>0;return a&&b&&d&&e&&f&&g&&h&&i&&j;
}
HCDeviceUpdateConfig HCServerConfigStore::loadDeviceUpdateConfig(uint8_t id){HCDeviceUpdateConfig c{};if(id>=HC_MAX_ROOMS)return c;char key[12];snprintf(key,sizeof(key),"upProfile%u",id);String profile=prefs_.getString(key,id==0?"Central":id==1?"Server":"Room");snprintf(c.profile,sizeof(c.profile),"%s",profile.c_str());snprintf(key,sizeof(key),"upInet%u",id);c.internetAccessEnabled=prefs_.getBool(key,true);return c;}
bool HCServerConfigStore::saveDeviceUpdateConfig(uint8_t id,const HCDeviceUpdateConfig&c){if(!ready_||id>=HC_MAX_ROOMS||(strcmp(c.profile,"Central")&&strcmp(c.profile,"Room")&&strcmp(c.profile,"Server")&&strcmp(c.profile,"CentralServer")))return false;char key[12];snprintf(key,sizeof(key),"upProfile%u",id);bool a=prefs_.putString(key,c.profile)>0;snprintf(key,sizeof(key),"upInet%u",id);bool b=prefs_.putBool(key,c.internetAccessEnabled)>0;return a&&b;}
bool HCServerConfigStore::hasThermostat(){return ready_&&prefs_.getBytesLength("thermostat")==sizeof(HCThermostatSettings);}
bool HCServerConfigStore::loadThermostat(HCThermostatSettings&out){return hasThermostat()&&prefs_.getBytes("thermostat",&out,sizeof(out))==sizeof(out);}
bool HCServerConfigStore::saveThermostat(const HCThermostatSettings&v){if(!ready_)return false;HCThermostatSettings old{};if(loadThermostat(old)&&memcmp(&old,&v,sizeof(v))==0)return true;return prefs_.putBytes("thermostat",&v,sizeof(v))==sizeof(v);}
bool HCServerConfigStore::loadRoom(uint8_t id,HCRoomSnapshot&out)const{if(!ready_||id>=HC_MAX_ROOMS||!roomCacheValid_[id])return false;out=roomCache_[id];return out.exists;}
bool HCServerConfigStore::saveRoom(uint8_t id,const HCRoomSnapshot&v){if(!ready_||id>=HC_MAX_ROOMS||!v.exists)return false;bool changed=!roomCacheValid_[id]||!sameRoom(roomCache_[id].room,v.room)||!sameSchedule(roomCache_[id].schedule,v.schedule);if(changed){char k[8];snprintf(k,sizeof(k),"room%u",id);if(prefs_.putBytes(k,&v,sizeof(v))!=sizeof(v))return false;}roomCache_[id]=v;roomCacheValid_[id]=true;return true;}
