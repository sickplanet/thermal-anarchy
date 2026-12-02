#pragma once
#include <Arduino.h>
class MenuController {
 public:
  enum Page:uint8_t{HOME,DEVICE_DETAILS,ROOM_EDITOR,SETTINGS,LOG_VIEW};
  enum EditItem:uint8_t{EDIT_TARGET,EDIT_OFFSET};
  enum SettingItem:uint8_t{SET_MODE,SET_CONTROL_ROOM,SET_START_DIFF,SET_STOP_DIFF,SET_OPEN_WINDOW,SET_PAIR,SET_LOGS,SET_EXIT,SET_COUNT};
  Page page()const{return page_;}
  uint8_t selectedDeviceId()const{return selectedDeviceId_;}
  void setSelectedDeviceId(uint8_t id){selectedDeviceId_=id;}
  EditItem editItem()const{return editItem_;}
  SettingItem settingItem()const{return settingItem_;}
  uint8_t logIndex()const{return logIndex_;}
  void home(){page_=HOME;}
  void details(){page_=DEVICE_DETAILS;}
  void editor(){page_=ROOM_EDITOR;editItem_=EDIT_TARGET;}
  void settings(){page_=SETTINGS;settingItem_=SET_MODE;}
  void logs(){page_=LOG_VIEW;logIndex_=0;}
  void setEditItem(EditItem i){editItem_=i;}
  void setSettingItem(SettingItem i){settingItem_=i;}
  void setLogIndex(uint8_t i){logIndex_=i;}
 private:
  Page page_=HOME;uint8_t selectedDeviceId_=0,logIndex_=0;
  EditItem editItem_=EDIT_TARGET;SettingItem settingItem_=SET_MODE;
};
