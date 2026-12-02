#include "SensorManager.h"
#include <math.h>

static constexpr uint8_t ENS160_ADDR=0x52;
bool SensorManager::begin(TwoWire& wire){
  wire_=&wire;
  ahtReady_=aht_.begin(&wire);
  uint8_t id[2]{};
  if(readReg(0x00,id,2)){
    const uint16_t part=(uint16_t)id[0]|((uint16_t)id[1]<<8);
    if(part==0x0160){ensReady_=writeReg(0x10,0x02);}
  }
  return ahtReady_;
}
bool SensorManager::readReg(uint8_t reg,uint8_t*dst,size_t n){
  if(!wire_||!dst||!n)return false;
  wire_->beginTransmission(ENS160_ADDR);wire_->write(reg);
  if(wire_->endTransmission(false)!=0)return false;
  size_t got=wire_->requestFrom((int)ENS160_ADDR,(int)n);
  if(got!=n)return false;
  for(size_t i=0;i<n;++i)dst[i]=(uint8_t)wire_->read();
  return true;
}
bool SensorManager::writeReg(uint8_t reg,uint8_t value){
  if(!wire_)return false;wire_->beginTransmission(ENS160_ADDR);wire_->write(reg);wire_->write(value);return wire_->endTransmission()==0;
}
bool SensorManager::writeReg16(uint8_t reg,uint16_t value){
  if(!wire_)return false;wire_->beginTransmission(ENS160_ADDR);wire_->write(reg);wire_->write((uint8_t)(value&0xff));wire_->write((uint8_t)(value>>8));return wire_->endTransmission()==0;
}
bool SensorManager::readEns160(LocalSensorData& out){
  if(!ensReady_)return false;
  uint8_t status=0,aqi=0,tvoc[2]{},eco2[2]{};
  // Feed the latest AHT21 ambient values into the ENS160 compensation registers.
  if(isfinite(out.temperatureC)&&isfinite(out.humidityPct)){
    const uint16_t tempIn=(uint16_t)constrain((int)lroundf((out.temperatureC+273.15f)*64.0f),0,65535);
    const uint16_t rhIn=(uint16_t)constrain((int)lroundf(out.humidityPct*512.0f),0,65535);
    writeReg16(0x13,tempIn);writeReg16(0x15,rhIn);
  }
  if(!readReg(0x20,&status,1)||!readReg(0x21,&aqi,1)||!readReg(0x22,tvoc,2)||!readReg(0x24,eco2,2))return false;
  if((status&0x0C)!=0)return false; // data-validity field must indicate normal data
  out.aqi=aqi&0x07;out.tvocPpb=(uint16_t)tvoc[0]|((uint16_t)tvoc[1]<<8);out.eco2Ppm=(uint16_t)eco2[0]|((uint16_t)eco2[1]<<8);
  return true;
}
bool SensorManager::update(LocalSensorData& out){
  out.ahtReady=ahtReady_;out.ensReady=ensReady_;
  if(ahtReady_){sensors_event_t humidity,temp;aht_.getEvent(&humidity,&temp);out.temperatureC=temp.temperature;out.humidityPct=humidity.relative_humidity;}
  out.valid=ahtReady_&&isfinite(out.temperatureC)&&out.temperatureC> -20.0f&&out.temperatureC<80.0f&&isfinite(out.humidityPct)&&out.humidityPct>=0.0f&&out.humidityPct<=100.0f;
  readEns160(out);
  return out.valid;
}
