#include "DisplayManager.h"
#include <math.h>

namespace {
// Muted dark navy palette: high contrast without the harsh all-black terminal look.
constexpr uint16_t C_BG       = 0x0862;
constexpr uint16_t C_HEADER   = 0x10A5;
constexpr uint16_t C_CARD     = 0x1128;
constexpr uint16_t C_CARD_ALT = 0x194A;
constexpr uint16_t C_BORDER   = 0x326C;
constexpr uint16_t C_CYAN     = 0x05F5;
constexpr uint16_t C_WHITE    = 0xEF7D;
constexpr uint16_t C_MUTED    = 0x9D3C;
constexpr uint16_t C_GREEN    = 0x3E87;
constexpr uint16_t C_AMBER    = 0xFD20;
constexpr uint16_t C_RED      = 0xF986;

struct TextBoxSlot {
  bool used = false;
  int16_t x = 0;
  int16_t y = 0;
  int16_t w = 0;
  int16_t h = 0;
  String text;
  uint16_t color = 0;
  uint8_t size = 1;
  uint16_t background = 0;
  bool rounded = false;
};

constexpr uint8_t kMaxTextBoxSlots = 12;
TextBoxSlot sTextBoxes[kMaxTextBoxSlots];

// Cached dynamic state per page to avoid redrawing unchanged regions.
bool sHomeStaticDrawn = false;
String sHomeTemp;
uint16_t sHomeTempColor = 0;
String sHomeHumidity;
String sHomeTarget;
String sHomeMode;

bool sEditorStaticDrawn = false;
bool sEditorTargetSelected = false;
String sEditorTarget;
String sEditorOffset;

bool sSettingsStaticDrawn = false;
bool sSettingsSelected[MenuController::SET_COUNT];
String sSettingsValue[MenuController::SET_COUNT];

void resetRenderCache() {
  for (uint8_t i = 0; i < kMaxTextBoxSlots; ++i) {
    sTextBoxes[i].used = false;
    sTextBoxes[i].text = "";
  }
  sHomeStaticDrawn = false;
  sHomeTemp = "";
  sHomeTempColor = 0;
  sHomeHumidity = "";
  sHomeTarget = "";
  sHomeMode = "";

  sEditorStaticDrawn = false;
  sEditorTargetSelected = false;
  sEditorTarget = "";
  sEditorOffset = "";

  sSettingsStaticDrawn = false;
  for (uint8_t i = 0; i < MenuController::SET_COUNT; ++i) {
    sSettingsSelected[i] = false;
    sSettingsValue[i] = "";
  }
}

void drawTextWithBg(Adafruit_ST7789* d, int16_t x, int16_t y, int16_t maxRightX,
                    const String& text, uint16_t fg, uint16_t bg, uint8_t size) {
  d->setTextWrap(false);
  d->setTextSize(size);
  d->setTextColor(fg, bg);
  d->setCursor(x, y);
  d->print(text);
  const int16_t textEndX = x + static_cast<int16_t>(text.length()) * 6 * size;
  if (textEndX < maxRightX) {
    d->fillRect(textEndX, y, maxRightX - textEndX, 8 * size, bg);
  }
  d->setTextSize(1);
}

String tempText(float value) {
  return isfinite(value) ? String(value, 1) + " C" : String("--.- C");
}
}

void DisplayManager::begin(Adafruit_ST7789& display) {
  d_ = &display;
  activePage_ = 0xFF;
  resetRenderCache();
  uint8_t madctl = ST77XX_MADCTL_MV | ST77XX_MADCTL_RGB;
  d_->sendCommand(ST77XX_MADCTL, &madctl, 1);
}

// The screen is cleared ONLY on a page transition. The previous implementation
// called fillScreen() on every 300 ms refresh, which caused the visible flashing.
void DisplayManager::startPage(uint8_t page, const char* title) {
  if (!d_) return;
  if (activePage_ == page) return;
  activePage_ = page;
  resetRenderCache();
  d_->fillScreen(C_BG);
  d_->fillRect(0, 0, 320, 38, C_HEADER);
  d_->setTextWrap(false);
  d_->setTextSize(2);
  d_->setTextColor(C_CYAN);
  d_->setCursor(12, 10);
  d_->print(title);
  d_->drawFastHLine(10, 38, 300, C_BORDER);
  d_->setTextSize(1);
}

void DisplayManager::textBox(int16_t x,int16_t y,int16_t w,int16_t h,
                             const String& text,uint16_t color,uint8_t size,
                             uint16_t background,bool rounded) {
  if (!d_) return;

  TextBoxSlot* slot = nullptr;
  for (uint8_t i = 0; i < kMaxTextBoxSlots; ++i) {
    if (sTextBoxes[i].used && sTextBoxes[i].x == x && sTextBoxes[i].y == y) {
      slot = &sTextBoxes[i];
      break;
    }
  }
  if (!slot) {
    for (uint8_t i = 0; i < kMaxTextBoxSlots; ++i) {
      if (!sTextBoxes[i].used) {
        slot = &sTextBoxes[i];
        break;
      }
    }
  }

  if (slot && slot->used &&
      slot->w == w && slot->h == h &&
      slot->text == text && slot->color == color &&
      slot->size == size && slot->background == background &&
      slot->rounded == rounded) {
    return;
  }

  const int16_t textY = y + (h - (8 * size)) / 2;
  const bool sameBoxShape = slot && slot->used &&
                            slot->w == w && slot->h == h &&
                            slot->background == background &&
                            slot->rounded == rounded;

  if (sameBoxShape) {
    const int16_t padX = rounded ? 6 : 0;
    const int16_t innerLeft = x + padX;
    const int16_t innerRight = x + w - padX;
    if (textY > y) {
      d_->fillRect(innerLeft, y, innerRight - innerLeft, textY - y, background);
    }
    const int16_t textBottom = textY + (8 * size);
    if (textBottom < y + h) {
      d_->fillRect(innerLeft, textBottom, innerRight - innerLeft, (y + h) - textBottom, background);
    }
    if (!rounded) {
      d_->fillRect(x, textY, 6, 8 * size, background);
    }
    drawTextWithBg(d_, x + 6, textY, innerRight, text, color, background, size);
  } else {
    if (rounded) d_->fillRoundRect(x,y,w,h,6,background);
    else d_->fillRect(x,y,w,h,background);
    d_->setTextWrap(false);
    d_->setTextSize(size);
    d_->setTextColor(color);
    d_->setCursor(x+6,textY);
    d_->print(text);
    d_->setTextSize(1);
  }

  if (slot) {
    slot->used = true;
    slot->x = x;
    slot->y = y;
    slot->w = w;
    slot->h = h;
    slot->text = text;
    slot->color = color;
    slot->size = size;
    slot->background = background;
    slot->rounded = rounded;
  }
}

void DisplayManager::drawHome(const RoomSettings& rs,const DeviceRegistry& dr,uint8_t id,
                              const LocalSensorData& local,float temp,float target,bool fallback,
                              const RelayController& relay,HeatingModeManager::Mode mode,
                              TimeKeeper& clock,bool seasonalAllowed,bool window) {
  startPage(MenuController::HOME,"HEAT CONTROL");
  const HCRoomConfig* room=rs.find(id);
  const bool isLocal=(id==0);
  const RegisteredDevice* dev=dr.byId(id);
  const bool sensorOnline=isLocal?local.valid:(dev&&dev->reading.online);
  const float humidity=isLocal?local.humidityPct:(sensorOnline?dev->reading.humidityPct:NAN);
  const String roomName=room?String(room->name):String("Unknown room");

  textBox(10,42,300,18,roomName+"  /  ROOM "+String(id),C_WHITE,1,C_BG);

  if (!sHomeStaticDrawn) {
    // Main temperature card static frame & labels.
    d_->fillRoundRect(10,64,190,108,7,C_CARD);
    d_->drawRoundRect(10,64,190,108,7,C_BORDER);
    d_->setTextColor(C_MUTED); d_->setTextSize(1); d_->setCursor(19,72); d_->print("CURRENT TEMPERATURE");
    d_->setTextSize(1); d_->setTextColor(C_CYAN); d_->setCursor(20,143); d_->print("HUMIDITY  ");

    // Target card static frame & label.
    d_->fillRoundRect(207,64,103,108,7,C_CARD_ALT);
    d_->drawRoundRect(207,64,103,108,7,C_BORDER);
    d_->setTextColor(C_MUTED); d_->setTextSize(1); d_->setCursor(216,73); d_->print("TARGET  C");
  }

  const String tempStr = isfinite(temp)?String(temp,1):String("--.-");
  const uint16_t tempColor = sensorOnline?C_WHITE:C_RED;
  if (!sHomeStaticDrawn || tempStr != sHomeTemp || tempColor != sHomeTempColor) {
    drawTextWithBg(d_, 18, 91, 194, tempStr, tempColor, C_CARD, 4);
    sHomeTemp = tempStr;
    sHomeTempColor = tempColor;
  }

  const String humStr = isfinite(humidity)?String(humidity,0)+" %":String("-- %");
  if (!sHomeStaticDrawn || humStr != sHomeHumidity) {
    drawTextWithBg(d_, 80, 143, 194, humStr, C_WHITE, C_CARD, 1);
    sHomeHumidity = humStr;
  }

  const String targetStr = String(target,1);
  if (!sHomeStaticDrawn || targetStr != sHomeTarget) {
    drawTextWithBg(d_, 215, 99, 305, targetStr, C_CYAN, C_CARD_ALT, 3);
    sHomeTarget = targetStr;
  }

  const String modeStr = mode==HeatingModeManager::MODE_OFF?"MODE  OFF":mode==HeatingModeManager::MODE_ON?"MODE  ON":"MODE  AUTO";
  if (!sHomeStaticDrawn || modeStr != sHomeMode) {
    drawTextWithBg(d_, 218, 143, 305, modeStr, C_WHITE, C_CARD_ALT, 1);
    sHomeMode = modeStr;
  }

  sHomeStaticDrawn = true;

  // A single status banner replaces the old collection of dense text rows.
  String state;
  uint16_t stateColor=C_GREEN;
  if (fallback) { state="REMOTE OFFLINE - LOCAL SENSOR CONTROL"; stateColor=C_AMBER; }
  else if (window) { state="OPEN WINDOW DETECTED - HEATING PAUSED"; stateColor=C_AMBER; }
  else if (!sensorOnline) { state="SENSOR ERROR - OUTPUT DISABLED"; stateColor=C_RED; }
  else if (relay.isOn()) { state="HEATING ACTIVE  |  RELAY ON"; stateColor=C_GREEN; }
  else { state="STANDBY  |  RELAY OFF"; stateColor=C_MUTED; }
  textBox(10,178,300,25,state,stateColor,1,C_CARD,true);

  String air="AIR  ";
  air += local.ensReady ? "AQI "+String(local.aqi)+"   TVOC "+String(local.tvocPpb)+" ppb   eCO2 "+String(local.eco2Ppm)+" ppm" : "ENS160 NOT DETECTED";
  textBox(10,207,300,15,air,local.ensReady?C_MUTED:C_AMBER,1,C_BG);

  String footer=String("CLOCK ")+clock.status()+"   ";
  footer += clock.scheduleAllowed()?"SCHEDULE READY":"SCHEDULE PAUSED";
  footer += seasonalAllowed?"   WINTER":"   SUMMER";
  textBox(10,223,300,14,footer,C_CYAN,1,C_BG);
}

void DisplayManager::drawDetails(const RoomSettings& rs,const DeviceRegistry& dr,uint8_t id) {
  startPage(MenuController::DEVICE_DETAILS,"ROOM OVERVIEW");
  const HCRoomConfig* r=rs.find(id);
  const RegisteredDevice* d=dr.byId(id);
  textBox(10,44,300,20,(r?String(r->name):String("Unknown room"))+"  /  ID "+String(id),C_WHITE,1,C_CARD,true);
  if(id==0) {
    textBox(10,70,300,19,"DEVICE  CENTRALUNIT",C_CYAN,1,C_BG);
    textBox(10,92,300,19,"SENSORS  AHT21 + ENS160",C_WHITE,1,C_CARD,true);
    textBox(10,114,300,19,"STATUS  LOCAL",C_GREEN,1,C_BG);
    textBox(10,136,300,19,"RADIO  NOT APPLICABLE",C_MUTED,1,C_BG);
    textBox(10,158,300,19,"SIGNAL  --",C_MUTED,1,C_CARD,true);
    textBox(10,180,300,19,"UPTIME  SHOWN ON DIAGNOSTIC PAGE",C_MUTED,1,C_BG);
  } else {
    textBox(10,70,300,19,String("DEVICE  ")+(d?"PAIRED ROOM NODE":"NOT PAIRED"),C_CYAN,1,C_BG);
    textBox(10,92,300,19,String("STATUS  ")+(d&&d->reading.online?"ONLINE":"OFFLINE"),d&&d->reading.online?C_GREEN:C_RED,1,C_CARD,true);
    textBox(10,114,300,19,String("RAW TEMP  ")+(d&&isfinite(d->reading.rawTemperatureC)?tempText(d->reading.rawTemperatureC):String("--.- C")),C_WHITE,1,C_BG);
    textBox(10,136,300,19,String("HUMIDITY  ")+(d&&d->reading.online?String(d->reading.humidityPct,0)+" %":String("-- %")),C_WHITE,1,C_BG);
    textBox(10,158,300,19,String("SIGNAL  ")+(d?String(d->rssi)+" dBm":String("--")),C_WHITE,1,C_CARD,true);
    textBox(10,180,300,19,String("UPTIME  ")+(d?String(d->uptimeSeconds/3600)+" hours":String("--")),C_WHITE,1,C_BG);
  }
  textBox(10,202,300,19,String("TARGET  ")+(r?String(r->targetC,1)+" C":String("--"))+"    OFFSET  "+(r?String(r->temperatureOffsetC,1)+" C":String("--")),C_CYAN,1,C_CARD,true);
  textBox(10,224,300,14,"OK  EDIT ROOM     BACK  RETURN",C_MUTED,1,C_BG);
}

void DisplayManager::drawEditor(const RoomSettings& rs,uint8_t id,MenuController::EditItem item) {
  startPage(MenuController::ROOM_EDITOR,"ROOM SETTINGS");
  const HCRoomConfig* r=rs.find(id);
  textBox(10,44,300,20,String(r?r->name:"Unknown room")+"  /  ID "+String(id),C_WHITE,1,C_CARD,true);
  const bool targetSelected=item==MenuController::EDIT_TARGET;
  const String targetVal = r?String(r->targetC,1)+" C":String("--.- C");
  const String offsetVal = r?String(r->temperatureOffsetC,1)+" C":String("--.- C");
  const bool selectionChanged = !sEditorStaticDrawn || (targetSelected != sEditorTargetSelected);

  if (selectionChanged) {
    d_->fillRoundRect(10,74,300,52,7,targetSelected?C_CARD_ALT:C_CARD);
    d_->drawRoundRect(10,74,300,52,7,targetSelected?C_CYAN:C_BORDER);
    d_->setTextSize(1);d_->setTextColor(C_MUTED);d_->setCursor(20,83);d_->print("TARGET TEMPERATURE");
  }
  if (selectionChanged || targetVal != sEditorTarget) {
    drawTextWithBg(d_, 20, 99, 304, targetVal, targetSelected?C_CYAN:C_WHITE, targetSelected?C_CARD_ALT:C_CARD, 2);
    sEditorTarget = targetVal;
  }

  if (selectionChanged) {
    d_->fillRoundRect(10,136,300,52,7,!targetSelected?C_CARD_ALT:C_CARD);
    d_->drawRoundRect(10,136,300,52,7,!targetSelected?C_CYAN:C_BORDER);
    d_->setTextSize(1);d_->setTextColor(C_MUTED);d_->setCursor(20,145);d_->print("SENSOR TEMPERATURE OFFSET");
  }
  if (selectionChanged || offsetVal != sEditorOffset) {
    drawTextWithBg(d_, 20, 161, 304, offsetVal, !targetSelected?C_CYAN:C_WHITE, !targetSelected?C_CARD_ALT:C_CARD, 2);
    sEditorOffset = offsetVal;
  }

  sEditorStaticDrawn = true;
  sEditorTargetSelected = targetSelected;

  textBox(10,200,300,16,"UP/DOWN  SELECT FIELD",C_MUTED,1,C_BG);
  textBox(10,218,300,16,"LEFT/RIGHT  ADJUST     BACK  DONE",C_CYAN,1,C_BG);
}

void DisplayManager::drawSettings(const CentralConfig& c,MenuController::SettingItem item,bool pairing) {
  startPage(MenuController::SETTINGS,"SYSTEM SETTINGS");
  const char* names[]={"Heating mode","Control room","Start differential","Stop differential","Open-window detect","Pair remote device","Event log","Exit"};
  for(uint8_t i=0;i<MenuController::SET_COUNT;++i) {
    String value;
    if(i==0)value=c.heatingMode==0?"OFF":c.heatingMode==1?"ON":"AUTO";
    if(i==1)value=String(c.selectedRoomId);
    if(i==2)value=String(c.startDifferentialC,1)+" C";
    if(i==3)value=String(c.stopDifferentialC,1)+" C";
    if(i==4)value=c.openWindowDetection?"ON":"OFF";
    if(i==5)value=pairing?"PAIRING":"OPEN 60s";
    const int16_t y=44+i*21;
    const bool selected=i==(uint8_t)item;

    if (!sSettingsStaticDrawn || selected != sSettingsSelected[i]) {
      d_->fillRoundRect(10,y,300,18,4,selected?C_CARD_ALT:C_BG);
      if(selected)d_->drawRoundRect(10,y,300,18,4,C_CYAN);
      d_->setTextSize(1);d_->setTextColor(selected?C_CYAN:C_WHITE);d_->setCursor(18,y+5);
      d_->print(selected?"> ":"  ");d_->print(names[i]);
      if(value.length()){d_->setTextColor(selected?C_WHITE:C_MUTED);d_->setCursor(215,y+5);d_->print(value);}
      sSettingsSelected[i] = selected;
      sSettingsValue[i] = value;
    } else if (value != sSettingsValue[i]) {
      drawTextWithBg(d_, 215, y + 5, 305, value, selected?C_WHITE:C_MUTED, selected?C_CARD_ALT:C_BG, 1);
      sSettingsValue[i] = value;
    }
  }
  sSettingsStaticDrawn = true;
  textBox(10,216,300,18,"UP/DOWN SELECT   LEFT/RIGHT CHANGE   OK",C_CYAN,1,C_BG);
}

void DisplayManager::drawLogs(const LogBuffer& logs,uint8_t index) {
  startPage(MenuController::LOG_VIEW,"EVENT HISTORY");
  for(uint8_t i=0;i<5;++i) {
    const auto* e=logs.newestFirst(index+i);
    const int16_t y=45+i*32;
    if(!e) {
      textBox(10,y,300,26,"NO MORE EVENTS",C_MUTED,1,C_CARD,true);
      continue;
    }
    String msg=String(e->uptimeSeconds)+"s  "+e->text;
    if(msg.length()>47)msg.remove(47);
    textBox(10,y,300,26,msg,C_WHITE,1,(i&1)?C_BG:C_CARD,true);
  }
  textBox(10,216,300,18,"UP/DOWN  SCROLL     BACK  RETURN",C_CYAN,1,C_BG);
}