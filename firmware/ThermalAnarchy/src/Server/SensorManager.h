#pragma once
#include <Arduino.h>
#include <DHT.h>
struct HCRoomSensorReading { float temperatureC=NAN; float humidityPct=NAN; bool valid=false; uint32_t sampledAtMs=0; };
class HCRoomSensorManager {
 public: void begin(uint8_t pin); bool update(HCRoomSensorReading &out);
 private: DHT *dht_=nullptr; uint32_t lastReadMs_=0;
};
