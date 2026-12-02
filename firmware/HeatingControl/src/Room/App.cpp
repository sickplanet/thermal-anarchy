#include "App.h"
#include <WiFi.h>
#include <esp_wifi.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "HeaterProtocol.h"
#include <HeatingSecrets.h>
#if HC_DEVICE_ID < 2 || HC_DEVICE_ID > 11
#error "HC_DEVICE_ID for a RoomNode must be 2..11"
#endif
bool RoomNodeApp::parseMac(const char*t,uint8_t out[6]){if(!t||strlen(t)!=17)return false;unsigned v[6];if(sscanf(t,"%2x:%2x:%2x:%2x:%2x:%2x",&v[0],&v[1],&v[2],&v[3],&v[4],&v[5])!=6)return false;for(int i=0;i<6;++i)out[i]=(uint8_t)v[i];uint8_t z[6]={0},b[6]={255,255,255,255,255,255};return memcmp(out,z,6)&&memcmp(out,b,6);}
void RoomNodeApp::begin(){Serial.begin(115200);delay(120);Serial.printf("\nRoomNode id=%u name=%s protocol v4\n",HC_DEVICE_ID,HC_DEVICE_NAME);dht_=new DHT(HC_DHT_PIN,DHT11);dht_->begin();prefs_.begin("hc-room-node",false);paired_=prefs_.getBool("paired",false);macOK_=parseMac(HC_CENTRAL_MAC,centralMac_);WiFi.persistent(false);WiFi.setSleep(false);WiFi.mode(WIFI_STA);WiFi.disconnect(false,false);delay(100);esp_err_t ch=esp_wifi_set_channel(HC_ESPNOW_CHANNEL,WIFI_SECOND_CHAN_NONE);Serial.printf("[MAC] RoomNode STA MAC: %s\n",WiFi.macAddress().c_str());if(macOK_&&ch==ESP_OK){uint32_t seq=prefs_.getUInt("seqHi",0)+0x01000000UL;if(seq<0x01000000UL)seq=0x01000000UL;prefs_.putUInt("seqHi",seq);radioOK_=radio_.begin(centralMac_,0,HC_INSTALLATION_PSK,seq);}state_=!radioOK_?"RADIO ERR":(paired_?"PAIRED":"PAIRING");display_.begin();}
void RoomNodeApp::handleRadio(){HCRoomRxFrame f;while(radio_.pop(f)){if(!radio_.verify(f)||f.length<sizeof(HCPacketHeader))continue;const auto*h=(const HCPacketHeader*)f.data;if(lastRxSeq_&&(int32_t)(h->sequence-lastRxSeq_)<=0){if((uint32_t)(millis()-lastRxMs_)<10000)continue;lastRxSeq_=0;}lastRxSeq_=h->sequence;lastRxMs_=millis();if(h->type==HC_PAIR_ACCEPT&&f.length==sizeof(HCPairAcceptPacket)){const auto*p=(const HCPairAcceptPacket*)f.data;if(p->deviceId==HC_DEVICE_ID&&p->accepted){paired_=true;prefs_.putBool("paired",true);state_="PAIRED";Serial.printf("[RADIO] Paired; revision %lu\n",(unsigned long)p->configRevision);}}}}
void RoomNodeApp::loop(){uint32_t now=millis();if(radioOK_)handleRadio();if((uint32_t)(now-lastSensor_)>=HC_SENSOR_INTERVAL_MS){lastSensor_=now;float t=dht_?dht_->readTemperature():NAN,h=dht_?dht_->readHumidity():NAN;if(isfinite(t)&&isfinite(h)&&t>=-20&&t<=80&&h>=0&&h<=100){temperature_=t;humidity_=h;if(radioOK_&&paired_)radio_.sendSensor(HC_DEVICE_ID,t,h,now/1000UL);}else{temperature_=humidity_=NAN;Serial.println("[DHT11] invalid reading; packet not sent");}}
 if(radioOK_&&paired_&&(uint32_t)(now-lastInfo_)>=30000UL&&(uint32_t)(now-lastSensor_)>=1000UL){lastInfo_=now;if(!radio_.sendNodeInfo(HC_DEVICE_ID))Serial.println("[RADIO] Device information send could not be queued");}
 if(radioOK_&&!paired_&&(uint32_t)(now-lastPair_)>=HC_PAIR_RETRY_MS){lastPair_=now;radio_.sendPairRequest(HC_DEVICE_ID,HC_DEVICE_NAME);}if((uint32_t)(now-lastUi_)>=1000){lastUi_=now;display_.update(HC_DEVICE_NAME,HC_DEVICE_ID,temperature_,humidity_,radioOK_?(paired_?"LINK OK":"PAIR"):"RADIO ERR",paired_?"ESP-NOW to CentralUnit":"Open pairing window");}delay(2);}
