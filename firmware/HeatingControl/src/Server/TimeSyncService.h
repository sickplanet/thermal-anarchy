#pragma once
#include <Arduino.h>
class HCEspNowGateway;
class HCTimeSyncService {public:void begin(bool sta);void setStaConnected(bool sta);void tick(HCEspNowGateway&);bool valid()const{return ntpValid_;}uint32_t epoch()const{return ntpEpoch_;}private:bool enabled_=false,ntpValid_=false;uint32_t ntpEpoch_=0,lastSendMs_=0;};
