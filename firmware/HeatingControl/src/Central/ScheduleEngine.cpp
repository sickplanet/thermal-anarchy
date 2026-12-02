#include "ScheduleEngine.h"
#include <time.h>
#include <math.h>
bool ScheduleEngine::set(uint8_t id,const DailyRoomSchedule&s){if(id>=HC_MAX_ROOMS||s.nightStartMinute>=1440||s.dayStartMinute>=1440||!isfinite(s.nightTargetC)||!isfinite(s.dayTargetC)||s.nightTargetC<5||s.nightTargetC>35||s.dayTargetC<5||s.dayTargetC>35)return false;schedules_[id]=s;return true;}
DailyRoomSchedule ScheduleEngine::get(uint8_t id)const{return id<HC_MAX_ROOMS?schedules_[id]:DailyRoomSchedule{};}
float ScheduleEngine::targetFor(uint8_t id,float base,uint32_t epoch,bool valid)const{
 if(id>=HC_MAX_ROOMS||!schedules_[id].enabled||!valid||epoch<1700000000UL)return base;
 time_t stamp=(time_t)epoch;struct tm local{};if(!localtime_r(&stamp,&local))return base;
 const uint16_t minute=(uint16_t)local.tm_hour*60U+(uint16_t)local.tm_min;const auto&s=schedules_[id];
 const bool night=s.nightStartMinute>s.dayStartMinute ? (minute>=s.nightStartMinute||minute<s.dayStartMinute) : (minute>=s.nightStartMinute&&minute<s.dayStartMinute);
 return night?s.nightTargetC:s.dayTargetC;
}
