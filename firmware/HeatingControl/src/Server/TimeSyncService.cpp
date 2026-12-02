#include "TimeSyncService.h"
#include "EspNowGateway.h"
#include "RoomBoardConfig.h"
#include <time.h>
void HCTimeSyncService::begin(bool sta){enabled_=sta;if(sta)configTime(0,0,"pool.ntp.org","time.google.com","time.cloudflare.com");}
void HCTimeSyncService::setStaConnected(bool sta){if(sta&&!enabled_){configTime(0,0,"pool.ntp.org","time.google.com","time.cloudflare.com");lastSendMs_=0;}if(!sta)ntpValid_=false;enabled_=sta;}
void HCTimeSyncService::tick(HCEspNowGateway&r){if(!enabled_||!r.paired()||!r.ready())return;if((uint32_t)(millis()-lastSendMs_)<HC_NTP_INTERVAL_MS)return;lastSendMs_=millis();time_t t=time(nullptr);if(t<1700000000){ntpValid_=false;return;}ntpValid_=true;ntpEpoch_=(uint32_t)t;r.sendTime(ntpEpoch_);}
