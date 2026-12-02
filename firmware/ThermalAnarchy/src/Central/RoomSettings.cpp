#include "RoomSettings.h"
#include <math.h>
#include <stdio.h>

HCRoomConfig* RoomSettings::find(uint8_t id) {
  for (uint8_t i=0; i<count_; ++i) if (rooms_[i].deviceId==id) return &rooms_[i];
  return nullptr;
}
const HCRoomConfig* RoomSettings::find(uint8_t id) const {
  for (uint8_t i=0; i<count_; ++i) if (rooms_[i].deviceId==id) return &rooms_[i];
  return nullptr;
}
bool RoomSettings::set(uint8_t id, float target, float offset) {
  if (!isfinite(target) || !isfinite(offset) || target<5.0f || target>35.0f || offset< -5.0f || offset>5.0f) return false;
  HCRoomConfig* r=find(id);
  if (!r) {
    if (count_>=HC_MAX_ROOMS) return false;
    r=&rooms_[count_++];
    memset(r,0,sizeof(*r));
    r->deviceId=id; r->enabled=true; r->targetC=21.0f;
    if (id==0) snprintf(r->name,sizeof(r->name),"Central room");
    else snprintf(r->name,sizeof(r->name),"Room %u",id);
  }
  r->targetC=target; r->temperatureOffsetC=offset;
  return true;
}
float RoomSettings::correctedTemperature(uint8_t id, float raw) const {
  if (!isfinite(raw)) return NAN;
  const HCRoomConfig* r=find(id);
  return raw + (r ? r->temperatureOffsetC : 0.0f);
}
