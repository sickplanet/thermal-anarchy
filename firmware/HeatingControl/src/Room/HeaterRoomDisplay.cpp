#include "RoomBoardConfig.h"
#include "HeaterRoomDisplay.h"
#if HC_DISPLAY_ENABLED
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
namespace {
constexpr uint16_t BG=0x0862,HEADER=0x10A5,CARD=0x1128,BORDER=0x326C,CYAN=0x05F5,WHITE=0xEF7D,MUTED=0x9D3C,GREEN=0x3E87,AMBER=0xFD20;
Adafruit_ST7789 panel(HC_TFT_CS,HC_TFT_DC,HC_TFT_RST);bool ready=false;String oldName,oldTemp,oldHum,oldLink,oldDetail;
void textField(const String &value,int16_t x,int16_t y,uint8_t size,uint16_t fg,uint16_t bg,uint8_t cols){String s=value;while(s.length()<cols)s+=' ';if(s.length()>cols)s.remove(cols);panel.setTextWrap(false);panel.setTextSize(size);panel.setTextColor(fg,bg);panel.setCursor(x,y);panel.print(s);panel.setTextSize(1);}
}
#endif
void HCRoomDisplay::begin(){
#if HC_DISPLAY_ENABLED
 SPI.begin(HC_TFT_SCK,-1,HC_TFT_MOSI,HC_TFT_CS);panel.init(240,280);panel.setRotation(HC_TFT_ROTATION);panel.invertDisplay(false);panel.setTextWrap(false);
 panel.fillScreen(BG); // one clear on startup only
 panel.fillRect(0,0,280,34,HEADER);panel.setTextSize(2);panel.setTextColor(CYAN);panel.setCursor(12,9);panel.print("HEATER ROOM");panel.setTextSize(1);
 panel.setTextColor(MUTED);panel.setCursor(12,43);panel.print("ROOM SENSOR / ESP-NOW NODE");
 panel.fillRoundRect(10,61,260,93,9,CARD);panel.drawRoundRect(10,61,260,93,9,BORDER);panel.setTextColor(MUTED);panel.setCursor(21,71);panel.print("TEMPERATURE");
 panel.fillRoundRect(10,164,126,58,8,CARD);panel.drawRoundRect(10,164,126,58,8,BORDER);panel.fillRoundRect(144,164,126,58,8,CARD);panel.drawRoundRect(144,164,126,58,8,BORDER);
 panel.setTextColor(MUTED);panel.setCursor(20,174);panel.print("HUMIDITY");panel.setCursor(154,174);panel.print("CENTRAL LINK");panel.setCursor(12,229);panel.print("GATEWAY");ready=true;
#endif
 started_=true;
}
void HCRoomDisplay::update(const char*name,uint8_t id,float temp,float humidity,const char*state,const char*detail){if(!started_||(uint32_t)(millis()-lastDrawMs_)<1000)return;lastDrawMs_=millis();
#if HC_DISPLAY_ENABLED
 if(!ready)return;char b[64];snprintf(b,sizeof(b),"%s  #%u",name?name:"Room",id);String n(b);if(n!=oldName){textField(n,12,43,1,CYAN,BG,36);oldName=n;}
 if(isfinite(temp))snprintf(b,sizeof(b),"%.1f C",temp);else snprintf(b,sizeof(b),"--.- C");String t(b);if(t!=oldTemp){textField(t,21,102,4,WHITE,CARD,10);oldTemp=t;}
 if(isfinite(humidity))snprintf(b,sizeof(b),"%.0f %%",humidity);else snprintf(b,sizeof(b),"-- %%");String h(b);if(h!=oldHum){textField(h,20,192,2,WHITE,CARD,8);oldHum=h;}
 String l=state?state:"--";if(l!=oldLink){textField(l,154,192,2,l=="LINK OK"?GREEN:AMBER,CARD,7);oldLink=l;}
 snprintf(b,sizeof(b),"%s  UP %lu s",detail?detail:"",(unsigned long)(millis()/1000UL));String d(b);if(d!=oldDetail){textField(d,69,229,1,WHITE,BG,34);oldDetail=d;}
#endif
}
