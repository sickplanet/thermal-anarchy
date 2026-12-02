#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_AHTX0.h>

struct LocalSensorData {
  float temperatureC=NAN;
  float humidityPct=NAN;
  uint16_t aqi=0;
  uint16_t tvocPpb=0;
  uint16_t eco2Ppm=0;
  bool ahtReady=false;
  bool ensReady=false;
  bool valid=false;
};

class SensorManager {
 public:
  bool begin(TwoWire& wire);
  bool update(LocalSensorData& out);
 private:
  TwoWire* wire_=nullptr;
  Adafruit_AHTX0 aht_;
  bool ahtReady_=false,ensReady_=false;
  bool readEns160(LocalSensorData& out);
  bool readReg(uint8_t reg,uint8_t*dst,size_t n);
  bool writeReg(uint8_t reg,uint8_t value);
  bool writeReg16(uint8_t reg,uint16_t value);
};
