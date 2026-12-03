#pragma once
#include <Arduino.h>
#include <WebServer.h>
class RoomUnitServerApp;
class HCWebServerManager {
 public:bool begin(RoomUnitServerApp&);void handleClient();
 private:
  struct Session { char token[33]{}; uint32_t lastUsed=0; };
  WebServer server_{80};RoomUnitServerApp*app_=nullptr;bool started_=false,filesystemReady_=false,otaStarted_=false,otaFinished_=false;String otaError_;
  Session sessions_[4];uint8_t nextSession_=0,failedLogins_=0;bool loginLocked_=false;uint32_t loginLockStarted_=0;
  Session* currentSession();bool authenticate();bool isApRequest();void login();void serveAsset(const char*,const char*);void error(uint16_t,const char*);void acceptedCommand();static bool parseClock(const String&,uint16_t&);
  bool checkGithubUpdate(const char*profile=nullptr);
  bool verifyGithubUpdate();
  bool downloadGithubUpdate();
  bool downloadGithubAsset(const String&url,uint8_t imageType);
  bool otaAvailable_=false;
  String otaLatestTag_;
  String otaLatestAssetUrl_;
  String otaLatestLittleFsUrl_;
  String otaStatus_;
};
