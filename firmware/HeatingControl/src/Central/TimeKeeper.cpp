#include "TimeKeeper.h"
#include "BoardPins.h"
bool TimeKeeper::begin(){
  rtcDetected_=rtc_.begin();
  rtcTimeValid_=rtcDetected_&&!rtc_.lostPower();
  return rtcDetected_;
}
void TimeKeeper::acceptNtp(const HCTimeSyncPacket&p){
  if(p.magic!=0x4843544D||!p.ntpValid||p.unixEpoch<1700000000UL||p.unixEpoch>4102444800UL)return;
  if(ntpValid_&&(int32_t)(p.sequence-ntpSequence_)<=0)return;
  ntpSequence_=p.sequence;ntpEpoch_=p.unixEpoch;ntpReceivedMs_=millis();ntpValid_=true;
  if(rtcDetected_&&!rtcTimeValid_){rtc_.adjust(DateTime(ntpEpoch_));rtcTimeValid_=true;}
}
TimeKeeper::Source TimeKeeper::source(){
  if(rtcDetected_&&rtcTimeValid_&&!rtc_.lostPower())return TIME_DS3231;
  if(ntpValid_&&(uint32_t)(millis()-ntpReceivedMs_)<=HC_NTP_FRESH_MS)return TIME_NTP_SERVER;
  return TIME_NONE;
}
bool TimeKeeper::valid(){return source()!=TIME_NONE;}
uint32_t TimeKeeper::epoch(){Source s=source();if(s==TIME_DS3231)return rtc_.now().unixtime();if(s==TIME_NTP_SERVER)return ntpEpoch_+(millis()-ntpReceivedMs_)/1000UL;return 0;}
bool TimeKeeper::scheduleAllowed(){return valid();}
const char* TimeKeeper::status(){switch(source()){case TIME_DS3231:return "DS3231";case TIME_NTP_SERVER:return "NTP SERVER";default:return rtcDetected_?"RTC LOST POWER / NO NTP":"NO CLOCK";}}
