#include "SensorManager.h"
#include "RoomBoardConfig.h"
#include <math.h>
void HCRoomSensorManager::begin(uint8_t pin){static DHT sensor(pin,DHT11);dht_=&sensor;dht_->begin();}
bool HCRoomSensorManager::update(HCRoomSensorReading &out){
  if(!dht_||(uint32_t)(millis()-lastReadMs_)<HC_SENSOR_INTERVAL_MS)return false;
  lastReadMs_=millis();const float t=dht_->readTemperature(),h=dht_->readHumidity();
  if(!isfinite(t)||!isfinite(h)||t< -20||t>80||h<0||h>100){out.valid=false;return false;}
  out.temperatureC=t;out.humidityPct=h;out.valid=true;out.sampledAtMs=millis();return true;
}
