#include "WebServerManager.h"
#include "App.h"
#include "RoomBoardConfig.h"
#include <LittleFS.h>
#include <WiFi.h>
#include <Update.h>
#include <esp_system.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <HeatingSecrets.h>
#include "../Profiles.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Update.h>
HCWebServerManager::Session* HCWebServerManager::currentSession(){
 String cookies=server_.header("Cookie");int start=0;
 while(start<(int)cookies.length()){
   int end=cookies.indexOf(';',start);if(end<0)end=cookies.length();
   String part=cookies.substring(start,end);part.trim();
   if(part.startsWith("hc_session=")){
     String token=part.substring(11);if(token.length()!=32)return nullptr;
     uint32_t now=millis();
     for(auto& session:sessions_){
       if(!session.token[0])continue;
       if((uint32_t)(now-session.lastUsed)>=8UL*60*60*1000){session.token[0]=0;continue;}
       unsigned char diff=0;for(int i=0;i<32;i++)diff|=token[i]^session.token[i];
       if(!diff){session.lastUsed=now;return &session;}
     }
     return nullptr;
   }
   start=end+1;
 }
 return nullptr;
}
bool HCWebServerManager::authenticate(){
 if(!currentSession()){error(401,"Session expired. Please sign in.");return false;}
 if(server_.method()==HTTP_POST&&server_.header("X-ThermalAnarchy-Request")!="1"){error(403,"Request header required");return false;}
 return true;
}
void HCWebServerManager::login(){
 if(server_.header("X-ThermalAnarchy-Request")!="1"){error(403,"Request header required");return;}
 if(loginLocked_){if((uint32_t)(millis()-loginLockStarted_)<30000){error(429,"Too many attempts. Try again in 30 seconds.");return;}loginLocked_=false;failedLogins_=0;}
 if(!server_.authenticate(HC_WEB_USER,HC_WEB_PASSWORD)){
   if(++failedLogins_>=5){loginLocked_=true;loginLockStarted_=millis();}
   error(401,"Incorrect username or password");return;
 }
 failedLogins_=0;
 Session& session=sessions_[nextSession_];nextSession_=(nextSession_+1)%4;
 uint8_t randomBytes[16];esp_fill_random(randomBytes,sizeof(randomBytes));
 for(int i=0;i<16;i++)snprintf(session.token+i*2,3,"%02x",randomBytes[i]);
 session.lastUsed=millis();
 server_.sendHeader("Cache-Control","no-store");
 server_.sendHeader("Set-Cookie",String("hc_session=")+session.token+"; Path=/; HttpOnly; SameSite=Strict");
 server_.send(200,"application/json; charset=utf-8","{\"ok\":true}");
}
bool HCWebServerManager::isApRequest(){return app_->apActive()&&server_.client().localIP()==WiFi.softAPIP();}
void HCWebServerManager::serveAsset(const char*path,const char*type){if(!filesystemReady_){server_.send(503,"text/plain; charset=utf-8","LittleFS unavailable. Upload the RoomUnitServer data folder to the filesystem partition.");return;}File file=LittleFS.open(path,"r");if(!file||file.isDirectory()){Serial.printf("[WEB] Missing asset: %s\n",path);server_.send(503,"text/plain; charset=utf-8","Web asset missing. Upload the complete RoomUnitServer data folder.");return;}server_.sendHeader("Cache-Control","no-store");server_.streamFile(file,type);file.close();}
void HCWebServerManager::error(uint16_t c,const char*m){server_.send(c,"application/json; charset=utf-8",String("{\"ok\":false,\"error\":\"")+m+"\"}");}
void HCWebServerManager::acceptedCommand(){server_.send(202,"application/json; charset=utf-8",String("{\"ok\":true,\"sequence\":")+String(app_->commandSequence())+"}");}
bool HCWebServerManager::parseClock(const String&s,uint16_t&out){if(s.length()!=5||s[2]!=':')return false;for(int i:{0,1,3,4})if(s[i]<'0'||s[i]>'9')return false;int h=s.substring(0,2).toInt(),m=s.substring(3,5).toInt();if(h>23||m>59)return false;out=(uint16_t)(h*60+m);return true;}
namespace {
static const char GITHUB_CA[] = R"EOF(
-----BEGIN CERTIFICATE-----
MIIDjjCCAnagAwIBAgIQAzrx5qcRqaC7KGSxHQn65TANBgkqhkiG9w0BAQsFADBh
MQswCQYDVQQGEwJVUzEVMBMGA1UEChMMRGlnaUNlcnQgSW5jMRkwFwYDVQQLExB3
d3cuZGlnaWNlcnQuY29tMSAwHgYDVQQDExdEaWdpQ2VydCBHbG9iYWwgUm9vdCBH
MjAeFw0xMzA4MDExMjAwMDBaFw0zODAxMTUxMjAwMDBaMGExCzAJBgNVBAYTAlVT
MRUwEwYDVQQKEwxEaWdpQ2VydCBJbmMxGTAXBgNVBAsTEHd3dy5kaWdpY2VydC5j
b20xIDAeBgNVBAMTF0RpZ2lDZXJ0IEdsb2JhbCBSb290IEcyMIIBIjANBgkqhkiG
9w0BAQEFAAOCAQ8AMIIBCgKCAQEAuzfNNNx7a8myaJCtSnX/RrohCgiN9RlUyfuI
2/Ou8jqJkTx65qsGGmvPrC3oXgkkRLpimn7Wo6h+4FR1IAWsULecYxpsMNzaHxmx
1x7e/dfgy5SDN67sH0NO3Xss0r0upS/kqbitOtSZpLYl6ZtrAGCSYP9PIUkY92eQ
q2EGnI/yuum06ZIya7XzV+hdG82MHauVBJVJ8zUtluNJbd134/tJS7SsVQepj5Wz
tCO7TG1F8PapspUwtP1MVYwnSlcUfIKdzXOS0xZKBgyMUNGPHgm+F6HmIcr9g+UQ
vIOlCsRnKPZzFBQ9RnbDhxSJITRNrw9FDKZJobq7nMWxM4MphQIDAQABo0IwQDAP
BgNVHRMBAf8EBTADAQH/MA4GA1UdDwEB/wQEAwIBhjAdBgNVHQ4EFgQUTiJUIBiV
5uNu5g/6+rkS7QYXjzkwDQYJKoZIhvcNAQELBQADggEBAGBnKJRvDkhj6zHd6mcY
1Yl9PMWLSn/pvtsrF9+wX3N3KjITOYFnQoQj8kVnNeyIv/iPsGEMNKSuIEyExtv4
NeF22d+mQrvHRAiGfzZ0JFrabA0UWTW98kndth/Jsw1HKj2ZL7tcu7XUIOGZX1NG
Fdtom/DzMNU+MeKNhJ7jitralj41E6Vf8PlwUHBHQRFXGU7Aj64GxJUTFy8bJZ91
8rGOmaFvE7FBcf6IKshPECBV1/MUReXgRPTqh5Uykw7+U0b6LJ3/iyK5S9kJRaTe
pLiaWN0bfVKfjllDiIGknibVb63dDcY3fe0Dkhvld1927jyNxF1WW6LZZm6zNTfl
MrY=
-----END CERTIFICATE-----
)EOF";
}

bool HCWebServerManager::checkGithubUpdate(const char*profileOverride){
  otaStatus_="Checking GitHub...";
  otaAvailable_=false;
  otaLatestTag_.clear();
  otaLatestAssetUrl_.clear();
  if(WiFi.status()!=WL_CONNECTED){otaStatus_="Wi-Fi not connected";return false;}
  WiFiClientSecure secure;
  secure.setCACert(GITHUB_CA);
  HTTPClient http;
  http.setTimeout(15000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  String api="https://api.github.com/repos/";
  api+=HeatingSecrets::GITHUB_OWNER;api+="/";api+=HeatingSecrets::GITHUB_REPOSITORY;api+="/releases?per_page=20";
  if(!http.begin(secure,api)){otaStatus_="Unable to contact GitHub";return false;}
  http.addHeader("Accept","application/vnd.github+json");
  http.addHeader("User-Agent","ThermalAnarchy-ESP32");
  int code=http.GET();
  if(code!=200){otaStatus_="GitHub HTTP "+String(code);http.end();return false;}
  String body=http.getString();
  http.end();
  if(body.length()<16){otaStatus_="Empty GitHub response";return false;}
  const bool dev=strncmp(HeatingSecrets::RELEASE_CHANNEL,"dev",3)==0;
  int pos=0;
  while(pos<(int)body.length()){
    int tagPos=body.indexOf("\"tag_name\":\"",pos);
    if(tagPos<0)break;
    int tagStart=tagPos+12;
    int tagEnd=body.indexOf('"',tagStart);
    if(tagEnd<0)break;
    String tag=body.substring(tagStart,tagEnd);
    int nextRelease=body.indexOf("\"tag_name\":\"",tagEnd);
    if(nextRelease<0)nextRelease=body.length();
    bool channelOk=dev?tag.startsWith("dev-v"):tag.startsWith("v")&&!tag.startsWith("dev-v");
    if(channelOk){
      String segment=body.substring(tagEnd,nextRelease);
#if defined(HC_PROFILE_CENTRAL_SERVER)
      const char*profile=profileOverride?profileOverride:"CentralServer";
#else
      const char*profile=profileOverride?profileOverride:"Server";
#endif
      int namePos=segment.indexOf(String("\"name\":\"")+profile+"-");
      if(namePos>=0){
        int urlPos=segment.indexOf("\"browser_download_url\":\"",namePos);
        if(urlPos>=0){
          int urlStart=urlPos+26;
          int urlEnd=segment.indexOf('"',urlStart);
          otaLatestTag_=tag;
          otaLatestAssetUrl_=segment.substring(urlStart,urlEnd);
          otaAvailable_=otaLatestTag_.length()>0;
          otaStatus_=otaAvailable_?"Update available: "+otaLatestTag_: "No compatible release";
          return otaAvailable_;
        }
      }
    }
    pos=nextRelease;
  }
  otaStatus_="No compatible "+String(dev?"dev":"stable")+" release";
  return false;
}

bool HCWebServerManager::downloadGithubUpdate(){
  if(!otaAvailable_||!otaLatestAssetUrl_.length()){
    otaStatus_="Check for updates first";
    return false;
  }
  WiFiClientSecure secure;
  secure.setCACert(GITHUB_CA);
  HTTPClient http;
  http.setTimeout(30000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if(!http.begin(secure,otaLatestAssetUrl_)){otaStatus_="Unable to open firmware asset";return false;}
  http.addHeader("Accept","application/octet-stream");
  http.addHeader("User-Agent","ThermalAnarchy-ESP32");
  int code=http.GET();
  if(code!=200){otaStatus_="Firmware download HTTP "+String(code);http.end();return false;}
  int total=http.getSize();
  if(total<=0||total>1572864){otaStatus_="Firmware size outside OTA slot";http.end();return false;}
  otaStarted_=true;otaFinished_=false;otaError_.clear();
  if(!Update.begin(total)){otaStatus_="Unable to start OTA partition";Update.printError(Serial);http.end();otaStarted_=false;return false;}
  WiFiClient*stream=http.getStreamPtr();
  uint8_t buffer[1024];int remaining=total;
  while(remaining>0){
    int got=stream->readBytes(buffer,(remaining<1024)?remaining:1024);
    if(got<=0)break;
    if(Update.write(buffer,got)!=(size_t)got){otaStatus_="OTA write failed";Update.abort();http.end();otaStarted_=false;return false;}
    remaining-=got;
  }
  http.end();
  if(remaining!=0||!Update.end(true)){otaStatus_="OTA verification failed";Update.abort();otaStarted_=false;return false;}
  otaStarted_=false;otaFinished_=true;otaStatus_="Firmware accepted; restarting";
  app_->scheduleRestart();
  return true;
}
bool HCWebServerManager::begin(RoomUnitServerApp&a){app_=&a;if(!HC_WEB_USER[0]||strlen(HC_WEB_PASSWORD)<12||strncmp(HC_WEB_PASSWORD,"REPLACE_",8)==0){Serial.println("[WEB] Disabled: set a unique HC_WEB_PASSWORD (12+ chars)");return false;}
 filesystemReady_=LittleFS.begin(false);if(!filesystemReady_)Serial.println("[WEB] LittleFS mount failed; upload the data folder");
 const char* headers[]={"Cookie","X-ThermalAnarchy-Request","X-ThermalAnarchy-Upload"};server_.collectHeaders(headers,3);
 auto captiveProbe=[this](){if(isApRequest()){server_.sendHeader("Location",String("http://")+WiFi.softAPIP().toString()+"/");server_.send(302,"text/plain","Open ThermalAnarchy");}else server_.send(204,"text/plain","");};
 server_.on("/generate_204",HTTP_GET,captiveProbe);
 server_.on("/gen_204",HTTP_GET,captiveProbe);
 server_.on("/hotspot-detect.html",HTTP_GET,captiveProbe);
 server_.on("/connecttest.txt",HTTP_GET,captiveProbe);
 server_.on("/ncsi.txt",HTTP_GET,captiveProbe);
 server_.on("/",HTTP_GET,[this](){if(!filesystemReady_){serveAsset("/index.html","text/html; charset=utf-8");return;}if(!currentSession()){server_.sendHeader("Location","/login");server_.send(302,"text/plain","Sign in");return;}serveAsset("/index.html","text/html; charset=utf-8");});
 server_.on("/login",HTTP_GET,[this](){if(currentSession()){server_.sendHeader("Location","/");server_.send(302,"text/plain","Already signed in");return;}serveAsset("/login.html","text/html; charset=utf-8");});
 server_.on("/login.js",HTTP_GET,[this](){serveAsset("/login.js","application/javascript; charset=utf-8");});
 server_.on("/api/login",HTTP_POST,[this](){login();});
 server_.on("/api/logout",HTTP_POST,[this](){if(!authenticate())return;Session* session=currentSession();if(session)session->token[0]=0;server_.sendHeader("Set-Cookie","hc_session=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0");server_.send(200,"application/json; charset=utf-8","{\"ok\":true}");});
 server_.on("/style.css",HTTP_GET,[this](){serveAsset("/style.css","text/css; charset=utf-8");});
 server_.on("/app.js",HTTP_GET,[this](){serveAsset("/app.js","application/javascript; charset=utf-8");});
 server_.on("/api/dashboard",HTTP_GET,[this](){if(!authenticate())return;String json="{\"status\":"+app_->statusJson()+",\"config\":"+app_->configJson()+",\"rooms\":"+app_->roomsJson()+",\"network\":"+app_->networkJson()+"}";server_.send(200,"application/json; charset=utf-8",json);});
 server_.on("/api/status",HTTP_GET,[this](){if(!authenticate())return;server_.send(200,"application/json; charset=utf-8",app_->statusJson());});
 server_.on("/api/config",HTTP_GET,[this](){if(!authenticate())return;server_.send(200,"application/json; charset=utf-8",app_->configJson());});
 server_.on("/api/rooms",HTTP_GET,[this](){if(!authenticate())return;server_.send(200,"application/json; charset=utf-8",app_->roomsJson());});
 server_.on("/api/network",HTTP_GET,[this](){if(!authenticate())return;server_.send(200,"application/json; charset=utf-8",app_->networkJson());});
 server_.on("/api/devices",HTTP_GET,[this](){if(!authenticate())return;server_.send(200,"application/json; charset=utf-8",app_->devicesJson());});
 server_.on("/api/command",HTTP_GET,[this](){if(!authenticate())return;server_.send(200,"application/json; charset=utf-8",app_->commandJson());});
 server_.on("/api/update/check",HTTP_GET,[this](){if(!authenticate())return;bool available=checkGithubUpdate();String json="{\"ok\":true,\"available\":"+String(available?"true":"false")+",\"tag\":\""+otaLatestTag_+"\",\"status\":\""+otaStatus_+"\"}";server_.send(200,"application/json; charset=utf-8",json);});
 server_.on("/api/update/github",HTTP_POST,[this](){if(!authenticate())return;if(!checkGithubUpdate()){error(404,otaStatus_.c_str());return;}if(!downloadGithubUpdate()){error(503,otaStatus_.c_str());return;}server_.send(200,"application/json; charset=utf-8","{\"ok\":true}");});
 server_.on("/api/update/device",HTTP_POST,[this](){
   if(!authenticate())return;if(!server_.hasArg("id")){error(400,"id is required");return;}
   int id=server_.arg("id").toInt();if(id<0||id>=HC_MAX_ROOMS){error(400,"Invalid device ID");return;}
   if(id==1){if(!checkGithubUpdate()){error(404,otaStatus_.c_str());return;}if(!downloadGithubUpdate()){error(503,otaStatus_.c_str());return;}server_.send(200,"application/json; charset=utf-8","{\"ok\":true,\"tag\":\""+otaLatestTag_+"\"}");return;}
   const char*profile=id==0?"Central":"Room";
   if(!checkGithubUpdate(profile)){error(404,otaStatus_.c_str());return;}
   if(!app_->requestDeviceUpdate((uint8_t)id,otaLatestAssetUrl_.c_str())){error(503,"Device link unavailable or another CentralUnit command is pending");return;}
   acceptedCommand();
 });
 server_.on("/api/refresh",HTTP_POST,[this](){if(!authenticate())return;if(!app_->refreshCentralState()){error(503,"CentralUnit link unavailable");return;}server_.send(202,"application/json; charset=utf-8","{\"ok\":true}");});
 server_.on("/api/room",HTTP_POST,[this](){if(!authenticate())return;if(!server_.hasArg("id")||!server_.hasArg("target")||!server_.hasArg("offset")||!server_.hasArg("name")){error(400,"id, name, target and offset are required");return;}int id=server_.arg("id").toInt();float t=server_.arg("target").toFloat(),o=server_.arg("offset").toFloat();String n=server_.arg("name");if(id<0||id>=HC_MAX_ROOMS||!isfinite(t)||!isfinite(o)||t<5||t>35||o< -5||o>5||!n.length()||n.length()>=HC_NAME_LEN){error(400,"Invalid room setting values");return;}if(!app_->submitRoom(id,t,o,n)){error(503,"Not synchronized, radio unavailable or another command is pending");return;}acceptedCommand();});
 server_.on("/api/thermostat",HTTP_POST,[this](){if(!authenticate())return;int id=server_.arg("selectedRoom").toInt(),mode=server_.arg("mode").toInt();float a=server_.arg("startDiff").toFloat(),b=server_.arg("stopDiff").toFloat();bool w=server_.arg("openWindow")=="1",ss=server_.arg("seasonalAllowed")=="1";if(id<0||id>=HC_MAX_ROOMS||mode<0||mode>2||!app_->submitThermostat(id,mode,a,b,w,ss)){error(400,"Invalid thermostat setting or CentralUnit link unavailable");return;}acceptedCommand();});
 server_.on("/api/schedule",HTTP_POST,[this](){if(!authenticate())return;int id=server_.arg("id").toInt();HCRoomScheduleConfig s{};String en=server_.arg("enabled");s.enabled=(en=="1"||en=="on"||en=="true");if(id<0||id>=HC_MAX_ROOMS||!parseClock(server_.arg("nightStart"),s.nightStartMinute)||!parseClock(server_.arg("dayStart"),s.dayStartMinute)){error(400,"Invalid room ID or HH:MM schedule time");return;}s.nightTargetC=server_.arg("nightTarget").toFloat();s.dayTargetC=server_.arg("dayTarget").toFloat();if(!app_->submitSchedule(id,s)){error(400,"Invalid schedule, unsynchronized state or radio busy");return;}acceptedCommand();});
 server_.on("/api/pair",HTTP_POST,[this](){if(!authenticate())return;if(!app_->openPairingWindow()){error(503,"Unable to request CentralUnit pairing window");return;}acceptedCommand();});
 server_.on("/api/update",HTTP_POST,[this](){
   if(!authenticate())return;
   if(server_.header("X-ThermalAnarchy-Upload")!="1"){error(403,"Upload header required");return;}
   if(!otaFinished_){error(400,otaError_.length()?otaError_.c_str():"Firmware upload incomplete");return;}
   otaFinished_=false;
   server_.send(200,"application/json; charset=utf-8","{\"ok\":true}");
   app_->scheduleRestart();
 },[this](){
   HTTPUpload& upload=server_.upload();
   if(upload.status==UPLOAD_FILE_START){
     otaStarted_=false;otaFinished_=false;otaError_="";
     if(!currentSession()||server_.header("X-ThermalAnarchy-Request")!="1"||server_.header("X-ThermalAnarchy-Upload")!="1")return;
     if(app_->commandPending()){otaError_="Wait for the pending CentralUnit command";return;}
     if(!Update.begin(UPDATE_SIZE_UNKNOWN)){otaError_="Unable to start update; check OTA partition";Update.printError(Serial);return;}
     otaStarted_=true;
     Serial.println("[OTA] Firmware upload started");
   }else if(upload.status==UPLOAD_FILE_WRITE && otaStarted_){
     if(Update.write(upload.buf,upload.currentSize)!=upload.currentSize){otaError_="Firmware write failed";Update.printError(Serial);Update.abort();otaStarted_=false;}
   }else if(upload.status==UPLOAD_FILE_END && otaStarted_){
     if(Update.end(true)){otaFinished_=true;Serial.println("[OTA] Firmware image accepted; restarting");}
     else{otaError_="Firmware validation failed";Update.printError(Serial);}
     otaStarted_=false;
   }else if(upload.status==UPLOAD_FILE_ABORTED){
     if(otaStarted_)Update.abort();
     otaStarted_=false;otaFinished_=false;otaError_="Firmware upload aborted";
     Serial.println("[OTA] Firmware upload aborted");
   }
 });
 server_.on("/api/network",HTTP_POST,[this](){if(!authenticate())return;HCNetworkConfig c=app_->networkConfig();String ss=server_.arg("ssid"),ap=server_.arg("apSsid"),sec=server_.arg("minSecurity"),github=server_.arg("githubUpdateUrl");if(ss.length()>32||ap.length()==0||ap.length()>32||github.length()>128){error(400,"Network value length invalid");return;}snprintf(c.ssid,sizeof(c.ssid),"%s",ss.c_str());if(server_.hasArg("password")&&server_.arg("password").length())snprintf(c.password,sizeof(c.password),"%s",server_.arg("password").c_str());snprintf(c.apSsid,sizeof(c.apSsid),"%s",ap.c_str());if(server_.hasArg("apPassword")&&server_.arg("apPassword").length())snprintf(c.apPassword,sizeof(c.apPassword),"%s",server_.arg("apPassword").c_str());c.minSecurity=(uint8_t)sec.toInt();c.internetAccessEnabled=server_.arg("internetAccessEnabled")=="1";String updateSource=server_.arg("updateSource");c.updateSource=updateSource=="server_relay"?1:0;snprintf(c.githubUpdateUrl,sizeof(c.githubUpdateUrl),"%s",github.c_str());if(!app_->submitNetwork(c)){error(400,"Invalid network policy, security value or AP password (8-63 characters)");return;}server_.send(202,"application/json; charset=utf-8","{\"ok\":true}");});
 server_.onNotFound([this](){if(isApRequest()&&server_.method()==HTTP_GET){server_.sendHeader("Location",String("http://")+WiFi.softAPIP().toString()+"/");server_.send(302,"text/plain","Open ThermalAnarchy");return;}if(!authenticate())return;server_.send(404,"text/plain; charset=utf-8","Not found");});server_.begin();started_=true;Serial.println("[WEB] Authenticated HTTP server started");return true;}
void HCWebServerManager::handleClient(){if(started_)server_.handleClient();}
